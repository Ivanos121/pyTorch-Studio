#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
tools/nb_runner_smoke.py — автотест раннера `scripts/nb_runner.py`.

Зачем
-----
Раннер — это «ядро» блокнота. Он общается с IDE по NDJSON, и любая ошибка в
этом протоколе (не тот ключ, потерянный вывод, проглоченное исключение)
ломает сценарий пользователя молча, потому что Qt-сторона просто ничего не
покажет. Поэтому проверяем протокол отдельно, без GUI.

Запуск:
    /home/elf/venv/bin/python tools/nb_runner_smoke.py [-v]

Код возврата 0 — все проверки прошли.
"""

from __future__ import annotations

import json
import os
import subprocess
import sys
import time
import signal

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
RUNNER = os.path.join(ROOT, "scripts", "nb_runner.py")
sys.path.insert(0, os.path.join(ROOT, "scripts"))

# Свой интерпретатор — тот, которым планируется запускать ячейки проекта.
PYTHON = os.environ.get("PTS_PYTHON", sys.executable)

_failures: list[str] = []
_verbose = "-v" in sys.argv


# ---------------------------------------------------------------------------
# Каркас
# ---------------------------------------------------------------------------
class Kernel:
    """Один процесс раннера на набор проверок: общее пространство имён."""

    def __init__(self) -> None:
        self.proc = subprocess.Popen(
            [PYTHON, "-u", RUNNER],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            cwd=ROOT,
        )
        self._counter = 0

    def send(self, **cmd) -> None:
        self.proc.stdin.write(json.dumps(cmd, ensure_ascii=False) + "\n")
        self.proc.stdin.flush()

    def run(self, code: str, mode: str = "run") -> dict:
        """Выполняет ячейку и собирает все события до `done`."""
        self._counter += 1
        cell_id = "smoke-%d" % self._counter
        self.send(cmd="run", cell_id=cell_id, code=code, exec=mode)

        events: list[dict] = []
        stdout, stderr = [], []
        test_lines: list[dict] = []
        result = None
        error = None
        done = None
        while True:
            line = self.proc.stdout.readline()
            if not line:
                raise RuntimeError("раннер закрыл stdout посреди ячейки")
            ev = json.loads(line)
            events.append(ev)
            kind = ev.get("ev")
            if kind == "stream":
                (stdout if ev.get("name") == "stdout" else stderr).append(ev["text"])
            elif kind == "result":
                result = ev
            elif kind == "error":
                error = ev
            elif kind == "test_line":
                test_lines.append(ev)
            elif kind == "done":
                done = ev
                break
        if _verbose:
            print("   events:", [e.get("ev") for e in events])
        return {
            "stdout": "".join(stdout),
            "stderr": "".join(stderr),
            "result": result,
            "error": error,
            "done": done,
            "test_lines": test_lines,
        }

    def close(self) -> None:
        try:
            self.send(cmd="shutdown")
            self.proc.stdin.close()
            self.proc.wait(timeout=30)
        except Exception:  # noqa: BLE001 — закрытие не должно падать тестом
            self.proc.kill()


def check(name: str, condition: bool, detail: str = "") -> None:
    if condition:
        print("  ok   %s" % name)
        return
    print("  FAIL %s%s" % (name, (": " + detail) if detail else ""))
    _failures.append(name)


# ---------------------------------------------------------------------------
# Проверки
# ---------------------------------------------------------------------------
def main() -> int:
    if not os.path.exists(RUNNER):
        print("не найден %s" % RUNNER)
        return 2

    k = Kernel()
    try:
        print("[1] Формат событий")
        r = k.run("print('привет')")
        check("start -> done", r["done"] is not None)
        check("stdout доставлен", r["stdout"].strip() == "привет", repr(r["stdout"]))
        check("ok=true", r["done"]["ok"] is True)

        print("[2] Общее пространство имён")
        k.run("shared_value = 41")
        r = k.run("print(shared_value + 1)")
        check("видит предыдущую ячейку", r["stdout"].strip() == "42", repr(r["stdout"]))

        print("[3] Значение последнего выражения")
        r = k.run("2 + 3")
        check("result пришёл", r["result"] is not None)
        if r["result"]:
            check("text/plain == '5'", r["result"]["data"]["text/plain"] == "5",
                  r["result"]["data"]["text/plain"])
            check("execution_count растёт", r["result"]["execution_count"] >= 1)

        r = k.run("print('вызов не печатается дважды')")
        check("print() не считается эхом", r["result"] is None)
        check("print() выполнился", "вызов" in r["stdout"])

        print("[4] Ошибки")
        r = k.run("1/0")
        check("ZeroDivisionError поймана", (r["error"] or {}).get("ename") == "ZeroDivisionError")
        check("lineno == 1", (r["error"] or {}).get("lineno") == 1, str((r["error"] or {}).get("lineno")))
        check("ok=false", r["done"]["ok"] is False)

        r = k.run("print(undefined_name_xyz)")
        check("NameError поймана", (r["error"] or {}).get("ename") == "NameError")

        r = k.run("def broken(:")
        check("SyntaxError поймана", (r["error"] or {}).get("ename") == "SyntaxError")

        tb = "".join((r["error"] or {}).get("traceback", []))
        check("в трейсбеке нет кадров раннера", "nb_runner.py" not in tb, tb[:200])
        check("в трейсбеке виден код ячейки", "<cell " in tb, tb[:200])

        print("[5] stderr отдельно от stdout")
        r = k.run("import sys\nprint('o'); print('e', file=sys.stderr)")
        check("stdout чист", r["stdout"].strip() == "o", repr(r["stdout"]))
        check("stderr получен", r["stderr"].strip() == "e", repr(r["stderr"]))

        print("[6] Режим tests")
        r = k.run(
            "def test_ok():\n"
            "    assert True\n"
            "\n"
            "class TestBox:\n"
            "    def test_inner(self):\n"
            "        assert 1\n",
            mode="tests",
        )
        check("test_ok PASS", "test_ok: PASS" in r["stdout"], repr(r["stdout"]))
        check("TestBox::test_inner PASS", "TestBox::test_inner: PASS" in r["stdout"], repr(r["stdout"]))
        check("ok=true", r["done"]["ok"] is True)

        # Строчные вердикты нужны IDE, чтобы красить иконку в гуттере.
        lines = {(t.get("name"), t.get("line"), t.get("ok")) for t in r["test_lines"]}
        check("test_ok: строка 1, ok", ("test_ok", 1, True) in lines, str(sorted(lines)))
        check("TestBox::test_inner: строка 5, ok",
              ("TestBox::test_inner", 5, True) in lines, str(sorted(lines)))

        r = k.run("x = 1\ndef test_late():\n    assert True\n", mode="tests")
        late = [t for t in r["test_lines"] if t.get("name") == "test_late"]
        check("test_late: строка 2 (не 1)",
              bool(late) and late[0].get("line") == 2, str(late))

        r = k.run("def test_bad():\n    assert False, 'boom'\n", mode="tests")
        check("test_bad FAIL", "test_bad: FAIL" in r["stdout"])
        check("ok=false при падении теста", r["done"]["ok"] is False)
        bad = [t for t in r["test_lines"] if t.get("name") == "test_bad"]
        check("test_bad: строка 1, провал",
              bool(bad) and bad[0].get("line") == 1 and bad[0].get("ok") is False, str(bad))
        check("traceback теста без раннера", "nb_runner.py" not in r["stderr"], r["stderr"][:200])

        print("[7] Режим dry (без torch)")
        r = k.run("import torch\nm = torch.nn.Linear(2, 3)\nprint('после заглушки')", mode="dry")
        check("dry не падает на import torch", r["done"]["ok"] is True,
              (r["error"] or {}).get("evalue", ""))
        check("код после import выполнился", "после заглушки" in r["stdout"])
        check("input() не блокирует", k.run("x = input('?')", mode="dry")["done"]["ok"] is True)

        print("[8] Режим shape")
        r = k.run("import torch\nt = torch.zeros(2, 4)\nprint('готово')", mode="shape")
        check("shape-сводка содержит тензор",
              "[2, 4]" in r["stdout"] or "2, 4" in r["stdout"], repr(r["stdout"]))

        print("[9] reset")
        k.run("to_forget = 1")
        k.send(cmd="reset")
        r = k.run("print('to_forget' in globals())")
        check("пространство очищено", r["stdout"].strip() == "False", repr(r["stdout"]))
    finally:
        k.close()

    # Прерывание — отдельный процесс: после SIGINT ядро должно остаться живым.
    print("[10] Прерывание (кнопка «Стоп»)")
    k2 = Kernel()
    try:
        k2.send(cmd="run", cell_id="slow",
                code="import time\nprint('started')\ntime.sleep(30)", exec="run")
        for _ in range(6):
            line = k2.proc.stdout.readline()
            if not line or '"start"' in line:
                break
        time.sleep(0.4)
        os.kill(k2.proc.pid, signal.SIGINT)

        interrupted = False
        while True:
            line = k2.proc.stdout.readline()
            if not line:
                break
            ev = json.loads(line)
            if ev.get("ev") == "error" and ev.get("ename") == "KeyboardInterrupt":
                interrupted = True
            if ev.get("ev") == "done":
                check("KeyboardInterrupt пришёл", interrupted)
                check("ячейка помечена как упавшая", ev.get("ok") is False)
                break

        r = k2.run("print('жив')")
        check("ядро осталось живым после Стоп", r["stdout"].strip() == "жив", repr(r["stdout"]))
    finally:
        k2.close()

    print()
    if _failures:
        print("ПРОВАЛЕНО: %d — %s" % (len(_failures), ", ".join(_failures)))
        return 1
    print("ВСЕ ПРОВЕРКИ ПРОШЛИ")
    return 0


if __name__ == "__main__":
    sys.exit(main())
