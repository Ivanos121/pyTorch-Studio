#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
nb_runner.py — исполнитель ячеек Jupyter-блокнота для pyTorch Studio.

Зачем свой раннер, а не nbclient/ipykernel
------------------------------------------
nbclient запускает ВЕСЬ файл блокнота целиком и не умеет «выполни одну
ячейку и покажи результат сразу». Нам нужны:
  * поэтапный запуск (Run Cell / Run All / Run Up To) с интерактивным
    отображением вывода по мере поступления;
  * перехват modal-состояния (ввод, kernel restart) в одной точке;
  * привязка вывода к cell_id, а не к порядковому номеру.

Протокол (stdin/stdout, по одной JSON-строке на сообщение — NDJSON)
-------------------------------------------------------------------
Команды на stdin:
    {"cmd":"run",   "cell_id":"...", "code":"...", "exec":"run|dry|shape"}
    {"cmd":"reset"}
    {"cmd":"shutdown"}

События на stdout:
    {"ev":"start",  "cell_id":"..."}
    {"ev":"stream", "cell_id":"...", "name":"stdout|stderr", "text":"..."}
    {"ev":"result", "cell_id":"...", "data":{"text/plain":"...", "text/html":"..."},
                    "execution_count": N}
    {"ev":"error",  "cell_id":"...", "ename":"...", "evalue":"...",
                    "traceback":["..."], "lineno": L}   # lineno 1-based в ячейке
    {"ev":"done",   "cell_id":"...", "ok":true|false, "duration_ms": N}
    {"ev":"ready"}       # после успешной инициализации
    {"ev":"log",    "text":"..."}

Ключи стабильны: Qt-сторона (`NotebookExecutor`) разбирает их как есть.

Тихий режим
-----------
`exec == "dry"` — выполняется код БЕЗ тяжёлых шагов: перед запуском
пространство имён содержит заглушки `torch.*` (только имена) и
перехватывается `input()`; фактическая проверка формы работает через
`shape` — после ячейки печатается сводка по всем тензорам модулей.
"""

from __future__ import annotations

import ast
import builtins
import io
import json
import linecache
import os
import re
import signal
import sys
import time
import traceback

# ---------------------------------------------------------------------------
# Вывод
# ---------------------------------------------------------------------------
_REAL_STDOUT = sys.stdout
_REAL_STDERR = sys.stderr


def emit(obj: dict) -> None:
    """Отправляет событие в IDE. Никогда не падает из-за кодировки/EPIPE."""
    try:
        _REAL_STDOUT.write(json.dumps(obj, ensure_ascii=False) + "\n")
        _REAL_STDOUT.flush()
    except (BrokenPipeError, ValueError):
        os._exit(0)


class LineSplitter(io.TextIOBase):
    """Поток, который превращает `print` в события stream построчно."""

    def __init__(self, name: str, cell_id: str) -> None:
        self.name = name
        self.cell_id = cell_id
        self._buffer = ""

    def writable(self) -> bool:  # требуется io.TextIOBase
        return True

    def write(self, text) -> int:
        if not text:
            return 0
        self._buffer += text
        while "\n" in self._buffer:
            line, self._buffer = self._buffer.split("\n", 1)
            emit({"ev": "stream", "cell_id": self.cell_id,
                  "name": self.name, "text": line + "\n"})
        return len(text)

    def flush(self) -> None:
        pass

    def finish(self) -> None:
        if self._buffer:
            emit({"ev": "stream", "cell_id": self.cell_id,
                  "name": self.name, "text": self._buffer})
            self._buffer = ""


# ---------------------------------------------------------------------------
# Пространство имён и заглушки
# ---------------------------------------------------------------------------
_GLOBAL_NS: dict = {"__name__": "__main__", "__builtins__": builtins}


class _StubAny:
    """Принимает любые вызовы/атрибуты. Нужен для dry-run без torch."""

    def __init__(self, name: str = "stub") -> None:
        self._name = name

    def __call__(self, *a, **kw):
        return _StubAny(self._name + "()")

    def __getattr__(self, item: str):
        return _StubAny(self._name + "." + item)

    def __repr__(self) -> str:
        return "<stub %s>" % self._name

    # Арифметика: пусть лучше вернёт заглушку, чем упадёт
    def __add__(self, other): return self
    def __radd__(self, other): return self
    def __sub__(self, other): return self
    def __rsub__(self, other): return self
    def __mul__(self, other): return self
    def __rmul__(self, other): return self
    def __truediv__(self, other): return self
    def __rtruediv__(self, other): return self
    def __neg__(self): return self
    def __len__(self): return 0
    def __iter__(self): return iter(())
    def __bool__(self): return False
    def __float__(self): return 0.0
    def __int__(self): return 0


class _StubModule(_StubAny):
    pass


_DRY_MODULES = ("torch", "tensorflow", "transformers", "jax", "cupy")
# Что именно подменили: имя модуля -> прежнее содержимое sys.modules (или
# отсутствие). Нужно, чтобы dry-run не «отравил» последующий обычный запуск.
_dry_saved: dict[str, object] = {}
_dry_importer = None


class _StubLoader:
    def create_module(self, spec):
        from types import ModuleType

        mod = ModuleType(spec.name)
        mod.__getattr__ = lambda item: _StubAny(spec.name + "." + item)
        return mod

    def exec_module(self, module):
        pass


class _DryImporter:
    """Meta path hook: любые подмодули заглушённых пакетов (torch.nn, …)."""

    def find_spec(self, fullname, path=None, target=None):
        if fullname.split(".")[0] in _DRY_MODULES:
            from importlib.machinery import ModuleSpec

            return ModuleSpec(fullname, _StubLoader(), is_package=True)
        return None


def _install_dry_stubs() -> None:
    """dry-run: подменяем тяжёлые модули заглушками, чтобы код дошёл до
    проверки логики (assert), а не утонул в загрузке весов.

    Режим обратим: `_remove_dry_stubs()` возвращает настоящие модули, поэтому
    «Пробный прогон» не ломает следующий обычный запуск в том же ядре.
    """
    global _dry_importer
    for name in _DRY_MODULES:
        if name not in _dry_saved:
            _dry_saved[name] = sys.modules.get(name)   # может быть None
        sys.modules[name] = _StubModule(name)
    if _dry_importer is None:
        _dry_importer = _DryImporter()
        sys.meta_path.insert(0, _dry_importer)


def _remove_dry_stubs() -> None:
    global _dry_importer
    for name in _DRY_MODULES:
        if name not in _dry_saved:
            continue
        previous = _dry_saved.pop(name)
        if previous is None:
            sys.modules.pop(name, None)
        else:
            sys.modules[name] = previous
    if _dry_importer is not None:
        try:
            sys.meta_path.remove(_dry_importer)
        except ValueError:
            pass
        _dry_importer = None


# ---------------------------------------------------------------------------
# Запуск одной ячейки
# ---------------------------------------------------------------------------
def _compile_cell(code: str, cell_id: str):
    """Компилирует ячейку так, чтобы traceback показывал РЕАЛЬНЫЕ строки.

    linecache подкладывает исходник под синтетическое имя файла, поэтому
    `traceback` даёт и номер строки, и текст — как в Jupyter.
    """
    filename = f"<cell {cell_id}>"
    source = code if code.endswith("\n") else code + "\n"
    linecache.cache[filename] = (len(source), None, source.splitlines(True), filename)
    tree = ast.parse(source, filename=filename)
    last_expr = _split_last_expression(tree)
    compiled = compile(tree, filename, "exec", dont_inherit=True)
    return compiled, last_expr, filename


def _extract_lineno(tb_list: list[str], filename: str) -> int:
    """Первая строка трейсбека, относящаяся к самой ячейке."""
    for line in tb_list:
        if filename in line and "line" in line:
            try:
                return int(line.rsplit("line", 1)[1].split(",")[0].strip())
            except (IndexError, ValueError):
                continue
    return 0


def _format_value_html(value) -> dict:
    """Пытается получить богатое представление (Pandas/HTML). Безопасно."""
    data = {}
    try:
        text = repr(value)
    except Exception:  # noqa: BLE001 — repr может падать в пользовательском коде
        text = "<не удалось получить repr>"
    data["text/plain"] = text
    # Pandas DataFrame / Series
    try:
        html = value._repr_html_()  # noqa: SLF001
        if isinstance(html, str) and html:
            data["text/html"] = html
    except Exception:  # noqa: BLE001
        pass
    return data


def _describe_shape(name: str, obj) -> str | None:
    """Строка `name: [2, 3] torch.float32` для тензора/модуля. None — не тензор."""
    # В dry-run объекты — заглушки _StubAny; у них .shape тоже заглушка,
    # поэтому проверяем то, что описывает ТОЛЬКО настоящий тензор: shape
    # приводится к tuple из чисел, а dtype — строка.
    if isinstance(obj, _StubAny):
        return None
    try:
        shape = tuple(obj.shape)
    except Exception:  # noqa: BLE001 — обычные объекты без .shape
        pass
    else:
        dtype = str(getattr(obj, "dtype", "")).replace("torch.", "")
        return f"{name}: {list(shape)} {dtype}".strip()

    # nn.Module: у самого модуля .shape нет, но есть параметры.
    try:
        params = list(obj.parameters())  # noqa: SLF001
    except Exception:  # noqa: BLE001
        return None
    if not params:
        return None
    parts = []
    for index, param in enumerate(params[:6]):
        try:
            parts.append(f"p{index}{list(tuple(param.shape))}")
        except Exception:  # noqa: BLE001
            continue
    tail = ", …" if len(params) > 6 else ""
    return f"{name}: ({len(params)} параметров) " + " ".join(parts) + tail


def _shape_summary(namespace: dict) -> str:
    """Shape Check: сводка по тензорам и модулям текущего пространства имён.

    Печатается после ячейки в режимах shape/dry. В dry-режиме настоящих
    тензоров нет (torch подменён заглушкой), поэтому дополнительно сообщаем
    об этом честно, а не выводим пустоту.
    """
    lines = []
    for name, obj in namespace.items():
        if name.startswith("_"):
            continue
        row = _describe_shape(name, obj)
        if row:
            lines.append(row)

    if _GLOBAL_NS.get("__dry__") and not any(not l.startswith("dry-run:") for l in lines):
        lines.append("dry-run: значения подменены заглушками, "
                     "точные формы доступны в обычном запуске")
    if not lines:
        lines.append("Shape Check: в пространстве имён нет тензоров или моделей")
    return "\n".join(lines)


_QUIET_EXPR = (ast.Constant,)


def _should_echo(node: ast.expr) -> bool:
    """Не печатаем значения `None`, строковые литералы-«комментарии» и
    присваивания-просто-имена (как Jupyter)."""
    if isinstance(node, ast.Constant) and node.value is None:
        return False
    return True


_TEST_DEF_RX = re.compile(r"^(?:def\s+test_\w*\s*\(|class\s+Test\w*\b)", re.M)


def _defines_tests(code: str) -> bool:
    return bool(_TEST_DEF_RX.search(code))


def _install_test_runner(ns: dict) -> None:
    """Регистрирует в пространстве имён `__run_tests__()` и вызывает его в
    конце ячейки через `atexit`-подобный механизм: проще — оборачиваем сам
    `compile`-результат, но раннер выполняет ячейку сам, поэтому тесты
    собираем из ns ПОСЛЕ exec (см. run_cell)."""
    ns.setdefault("__requested_tests__", True)


def _run_collected_tests(ns: dict, cell_id: str, out: LineSplitter) -> bool:
    """Запускает все `test_*`-функции и `Test*`-классы, определённые ячейкой.

    Возвращает True, если все прошли. Строки ошибок выводятся в stdout в
    формате, понятном IDE: `NAME: PASS|FAIL`, плюс traceback в stderr.
    """
    cell_tag = f"<cell {cell_id}>"

    def _from_this_cell(obj) -> bool:
        """Определён ли объект кодом ЭТОЙ ячейки."""
        code = getattr(obj, "__code__", None)
        if code is None:
            return False
        return code.co_filename == cell_tag

    collected = []
    for name, obj in list(ns.items()):
        if name.startswith("_") or getattr(obj, "__module__", None) != "__main__":
            continue
        if name.startswith("test_") and callable(obj):
            # Чужой тест из прошлой ячейки живёт в ns и не должен попадать
            # в вердикты: у него другой filename.
            if _from_this_cell(obj):
                collected.append((name, obj))
        elif name.startswith("Test") and isinstance(obj, type):
            # У классов проверяем принадлежность методов, а не самой
            # объявленной в другой ячейке «обёртки».
            for meth, fn in list(vars(obj).items()):
                if meth.startswith("test_") and callable(fn) and _from_this_cell(fn):
                    collected.append((f"{name}::{meth}", fn.__get__(obj())))
    if not collected:
        return True

    all_ok = True
    for label, fn in collected:
        # Номер строки объявления (`def test_x` / `class TestX`) — по нему IDE
        # красит иконку в гуттере. У методов `TestX::test_m` — строка метода.
        line_no = _test_def_line(label, fn)
        try:
            fn()
            emit({"ev": "stream", "cell_id": cell_id, "name": "stdout",
                  "text": f"{label}: PASS\n"})
            emit({"ev": "test_line", "cell_id": cell_id,
                  "line": line_no, "ok": True, "name": label})
        except BaseException as exc:  # noqa: BLE001
            all_ok = False
            emit({"ev": "stream", "cell_id": cell_id, "name": "stdout",
                  "text": f"{label}: FAIL\n"})
            emit({"ev": "test_line", "cell_id": cell_id,
                  "line": line_no, "ok": False, "name": label})
            tb = traceback.format_exception(type(exc), exc, exc.__traceback__)
            emit({"ev": "stream", "cell_id": cell_id, "name": "stderr",
                  "text": "\n".join(_strip_runner_frames(tb)) + "\n"})
    return all_ok


def _test_def_line(label: str, fn) -> int:
    """Строка объявления теста ВНУТРИ ячейки (1-based), либо 0.

    Раннер компилирует ячейку с `filename="<cell {id}>"`, поэтому у кода
    объекта есть строки этого «файла» — они совпадают с номерами строк
    ячейки как её видит редактор.
    """
    for obj in (fn, getattr(fn, "__func__", None)):
        if obj is None:
            continue
        try:
            lineno = obj.__code__.co_firstlineno
        except AttributeError:
            continue
        if lineno > 0:
            return int(lineno)
    return 0


def _strip_runner_frames(tb_list: list[str]) -> list[str]:
    """Убирает из трейсбека кадры раннера (`scripts/nb_runner.py`).

    `traceback.format_exception` (Python 3.11+) пишет кадр так:
        File "<файл>", line N, in <функция>
            <строка исходника>
            ~~~^^^^^^^^^^^        <- маркер диапазона (только 3.11+)
    Кадр всегда начинается с `File ...`, и следующая ЗА ним строка (не
    считая пустых) — также часть кадра. Поэтому идём по списку и, увидев
    `File ...nb_runner.py`, выкидываем: заголовок + всё до следующего `File`
    (или до неотступной строки-заголовка исключения).
    """
    out: list[str] = []
    in_runner_frame = False
    for line in tb_list:
        stripped = line.strip()

        # Заголовок кадра другого файла завершает «карантин».
        if stripped.startswith('File ') and 'nb_runner.py' not in stripped:
            in_runner_frame = False

        if stripped.startswith('File ') and 'nb_runner.py' in stripped:
            in_runner_frame = True
            continue

        if in_runner_frame:
            # Строка `exec(...)` и маркер `~~~^^^` — часть кадра раннера.
            if not stripped:
                in_runner_frame = False
            continue

        out.append(line.rstrip('\n'))
    return out


def run_cell(msg: dict) -> None:
    cell_id = msg.get("cell_id", "")
    code = msg.get("code", "")
    mode = msg.get("exec", "run")

    emit({"ev": "start", "cell_id": cell_id})
    started = time.monotonic()

    if mode == "dry":
        _GLOBAL_NS["__dry__"] = True
        _install_dry_stubs()
    else:
        _GLOBAL_NS.pop("__dry__", None)
        # input() в dry-режиме не должен блокировать раннер.
        _GLOBAL_NS["input"] = lambda _prompt="": ""

    out = LineSplitter("stdout", cell_id)
    err = LineSplitter("stderr", cell_id)
    sys.stdout = out
    sys.stderr = err

    ok = True
    try:
        compiled, last_expr, filename = _compile_cell(code, cell_id)
    except SyntaxError as exc:
        tb = traceback.format_exception_only(type(exc), exc)
        sys.stdout, sys.stderr = _REAL_STDOUT, _REAL_STDERR
        emit({"ev": "error", "cell_id": cell_id,
              "ename": "SyntaxError",
              "evalue": str(exc.msg),
              "traceback": [t.rstrip("\n") for t in tb],
              "lineno": exc.lineno or 0})
        emit({"ev": "done", "cell_id": cell_id, "ok": False,
              "duration_ms": int((time.monotonic() - started) * 1000)})
        return

    # Хук для запуска pytest-подобных тестов: функции/классы `test_*` внутри
    # ячейки собираются и вызываются ПОСЛЕ её основного тела. Так «Запустить
    # тесты ячейки» работает без внешнего pytest и отдельного процесса.
    if mode in ("tests", "run") and _defines_tests(code):
        _install_test_runner(_GLOBAL_NS)

    try:
        exec(compiled, _GLOBAL_NS)  # noqa: S102 — это и есть назначение раннера

        # Jupyter: значение последнего выражения ячейки (если оно не «тихое»).
        if last_expr is not None and _should_echo(last_expr):
            # Ошибка в «эхо»-выражении — это ошибка ЯЧЕЙКИ (например, 1/0):
            # не глотаем её, пусть уходит в общий обработчик ниже.
            value = eval(  # noqa: S307 — вычисляем код пользователя, как Jupyter
                compile(ast.Expression(last_expr), filename, "eval"),
                _GLOBAL_NS)
            if value is not None:
                count = _GLOBAL_NS.get("__execution_count__", 0) + 1
                _GLOBAL_NS["__execution_count__"] = count
                out.finish()
                err.finish()
                emit({"ev": "result", "cell_id": cell_id,
                      "data": _format_value_html(value),
                      "execution_count": count})
    except BaseException as exc:  # noqa: BLE001 — ловим и SystemExit, и KeyboardInterrupt
        ok = False
        tb_list = traceback.format_exception(type(exc), exc, exc.__traceback__)
        out.finish()
        err.finish()
        emit({"ev": "error", "cell_id": cell_id,
              "ename": type(exc).__name__,
              "evalue": str(exc),
              "traceback": _strip_runner_frames(tb_list),
              "lineno": _extract_lineno(tb_list, f"<cell {cell_id}>")})
    finally:
        out.finish()
        err.finish()
        sys.stdout, sys.stderr = _REAL_STDOUT, _REAL_STDERR
        if mode == "dry":
            _remove_dry_stubs()

    if mode == "tests" and ok:
        if not _run_collected_tests(_GLOBAL_NS, cell_id, out):
            ok = False

    if mode in ("shape", "dry") and ok:
        summary = _shape_summary(_GLOBAL_NS)
        if summary:
            emit({"ev": "stream", "cell_id": cell_id,
                  "name": "stdout", "text": summary + "\n"})

    emit({"ev": "done", "cell_id": cell_id, "ok": ok,
          "duration_ms": int((time.monotonic() - started) * 1000)})


def _split_last_expression(tree: ast.Module) -> ast.expr | None:
    """Возвращает узел последнего выражения, если он стоит отдельной строкой.

    Jupyter печатает значение последнего выражения ячейки. Чтобы не выполнять
    код дважды, компилируем модуль БЕЗ последнего выражения, а его вычисляем
    отдельно через eval().
    """
    if not tree.body:
        return None
    last = tree.body[-1]
    if not isinstance(last, ast.Expr):
        return None
    # Не вырезаем ВЫЗОВЫ и присваивания: `print(...)`, `f()` и `x = 1`
    # обязаны выполниться. Вернуть показываемое значение может только
    # «чистое» выражение-значение (Jupyter так и делает).
    node = last.value
    if isinstance(node, (ast.Call, ast.Await, ast.Yield, ast.YieldFrom)):
        return None
    tree.body.pop()
    return node


# ---------------------------------------------------------------------------
# Основной цикл
# ---------------------------------------------------------------------------
def main() -> int:
    # SIGINT в IDE отправляется кнопкой «Стоп» — корректно прерываем ячейку.
    signal.signal(signal.SIGINT, signal.default_int_handler)

    emit({"ev": "ready"})
    for raw in sys.stdin:
        raw = raw.strip()
        if not raw:
            continue
        try:
            msg = json.loads(raw)
        except json.JSONDecodeError as exc:
            emit({"ev": "log", "text": "bad json: %s" % exc})
            continue

        cmd = msg.get("cmd")
        if cmd == "run":
            run_cell(msg)
        elif cmd == "reset":
            _GLOBAL_NS.clear()
            _GLOBAL_NS.update({"__name__": "__main__", "__builtins__": builtins})
            emit({"ev": "log", "text": "namespace reset"})
        elif cmd == "shutdown":
            break
        elif cmd == "ping":
            emit({"ev": "log", "text": "pong"})
        else:
            emit({"ev": "log", "text": "unknown cmd: %r" % cmd})
    return 0


if __name__ == "__main__":
    sys.exit(main())
