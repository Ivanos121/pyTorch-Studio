#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""fetch_docs.py — «fetch documentation» для PyTorch Studio.

Строит данные для карточки-подсказки (hover) по элементу под курсором.
Вызывается из C++ (CodeEditor) коротким однострочным запросом через stdin:

    {"path": "/abs/file.py", "line": 7, "character": 12}

Отвечает одной строкой JSON (всегда, даже при ошибке):

    {"ok": true,
     "kind": "builtin|module|function|class|instance|variable|keyword|none",
     "module": "builtins",            # откуда символ
     "qualname": "builtins.print",    # полное имя
     "display_name": "print",
     "signature": "print(*values: object, ...) -> None",
     "overloads": ["sig1", "sig2"],   # только если их реально несколько
     "docstring": "...",
     "docstyle": "sphinx|google|numpy|python",
     "sections": [                    # распарсенные секции докстринга
         {"title": "Параметры", "items": [
             {"name": "sep", "type": "str | None", "default": "\" \"", "text": "..."}
         ]}
     ],
     "source": {"kind": "file|stdlib|site-packages|project", "name": "...", "url": "..."},
     "callable": true,
     "definition": {"line": 1, "column": 0}}

Опираемся на jedi (уже есть в venv, его же использует pylsp), но в отличие
от pylsp НЕ берём «первое попавшееся определение»: `Script.help()` отдаёт
символ именно под позицией курсора (включая ключевые слова и операторы),
а не `len(definitions) == 1` из pylsp/plugins/hover.py.

Крипто/сетевых вызовов здесь нет: только чтение исходников из sys.modules.
"""

import ast
import json
import os
import re
import sys
import textwrap

# --------------------------------------------------------------------------
# Определение стиля докстринга
# --------------------------------------------------------------------------

_RE_GOOGLE = re.compile(r"^\s{0,8}(Args|Arguments|Parameters|Returns|Yields|"
                        r"Raises|Attributes|Note|Example)s?\s*:", re.M)
_RE_NUMPY = re.compile(r"^\s{0,8}(Parameters|Returns|Yields|Raises|Attributes|"
                       r"Notes|Examples)\s*\n\s*-{3,}\s*$", re.M)
_RE_SPHINX = re.compile(r"^\s*:(param|parameter|type|returns?|rtype|raises?|"
                        r"arg|keyword)\b", re.M)

# Локализация заголовков секций документирования (numpy/google-стиль).
# Единый словарь для всех парсеров: иначе у одной функции заголовок
# «Возвращает», а у другой «Returns» — карточки выглядели разнобойно.
_RU_SECTION_TITLES = {
    "Parameters": "Параметры",
    "Args": "Параметры",
    "Arguments": "Параметры",
    "Returns": "Возвращает",
    "Return": "Возвращает",
    "Yields": "Генерирует",
    "Raises": "Исключения",
    "Attributes": "Атрибуты",
    "Note": "Замечание",
    "Notes": "Замечания",
    "Example": "Пример",
    "Examples": "Примеры",
    "See Also": "См. также",
    "References": "Ссылки",
}


def detect_docstyle(doc):
    if not doc:
        return "python"
    if _RE_SPHINX.search(doc):
        return "sphinx"
    if _RE_NUMPY.search(doc):
        return "numpy"
    if _RE_GOOGLE.search(doc):
        return "google"
    return "python"


def _split_lines(doc):
    return doc.expandtabs(4).splitlines()


def _dedent(doc):
    return textwrap.dedent(doc).strip("\n")


# --------------------------------------------------------------------------
# Парсер секций (упрощённый, но покрывает google/numpy/sphinx)
# --------------------------------------------------------------------------

def _parse_google(doc):
    """Args:/Returns:/Raises: -> список секций."""
    sections = []
    lines = _dedent(doc).splitlines()
    cur = None
    cur_item = None

    head_re = re.compile(r"^(\s{0,8})([A-Z][A-Za-z]+)\s*:\s*$")
    item_re = re.compile(r"^(\s{0,12})(\*{0,2}[A-Za-z_][\w]*)\s*(?:\(([^)]*)\))?\s*:\s*(.*)$")

    # Имена, которые в докстрингах torch/PIL пишутся с двоеточием, но
    # параметрами не являются (это продолжение описания предыдущего).
    pseudo_names = {"default", "example", "examples", "note", "notes",
                    "keyword", "keyword args", "args", "returns", "raises"}

    for raw in lines:
        m = head_re.match(raw)
        if m:
            if cur is not None:
                sections.append(cur)
            title = m.group(2)
            # Единый словарь: Args/Arguments/Returns/... -> русские заголовки.
            title = _RU_SECTION_TITLES.get(title, title)
            cur = {"title": title, "items": []}
            cur_item = None
            continue
        if cur is None:
            continue
        im = item_re.match(raw)
        # Параметр должен быть на том же уровне отступа, что и секция
        # (в докстрингах torch — 8 пробелов) либо меньше. Более глубокий
        # отступ — продолжение описания, а не новый параметр.
        if im and im.group(1).__len__() > 8:
            im = None
        if im and im.group(2).lower() in pseudo_names:
            im = None
        if im:
            cur_item = {
                "name": im.group(2),
                "type": (im.group(3) or "").strip(),
                "default": "",
                "text": im.group(4).strip(),
            }
            cur["items"].append(cur_item)
        elif raw.strip() and cur_item is not None:
            cur_item["text"] = (cur_item["text"] + " " + raw.strip()).strip()
    if cur is not None:
        sections.append(cur)
    return sections


def _valid_numpy_name(name):
    """Имя параметра из numpy-стиля: одиночное или список через запятую.

    `x`, `x, y`, `*args`, `d0, d1, ..., dn`. Строки описания, которые случайно
    содержат двоеточие (`Default: "True"`, `Example:`), именами не считаются —
    иначе они попадали в таблицу параметров отдельными строками.
    """
    name = (name or "").strip()
    if not name or len(name) > 60:
        return False
    # «Default», «Example», «Keyword args» — не имена параметров.
    if name.lower().rstrip("s") in ("default", "example", "note", "keyword arg",
                                    "arg", "return"):
        return False
    if " " in name.replace(", ", ","):
        return False
    for part in name.split(","):
        part = part.strip()
        if not part:
            continue
        if part == "...":
            continue
        if not re.fullmatch(r"\*{0,2}[\w.]+", part):
            return False
    return True


def _parse_numpy(doc):
    sections = []
    lines = _dedent(doc).splitlines()
    head_re = re.compile(r"^([A-Z][A-Za-z]+)\s*$")
    underline = re.compile(r"^-{3,}\s*$")
    i = 0
    while i < len(lines):
        m = head_re.match(lines[i])
        if m and i + 1 < len(lines) and underline.match(lines[i + 1]):
            title = m.group(1)
            title = _RU_SECTION_TITLES.get(title, title)
            sec = {"title": title, "items": []}
            i += 2
            cur = None
            while i < len(lines):
                if head_re.match(lines[i]) and i + 1 < len(lines) and underline.match(lines[i + 1]):
                    break
                raw = lines[i]
                # Имена бывают списком: "d0, d1, ..., dn : int, optional".
                pm = re.match(r"^([\w.*][\w.*,\s]*?)\s*:\s*([A-Za-z_\[ \],|.]+)$", raw.strip())
                if pm and _valid_numpy_name(pm.group(1)):
                    cur = {"name": pm.group(1).strip(), "type": pm.group(2).strip(),
                           "default": "", "text": ""}
                    sec["items"].append(cur)
                elif cur is not None and raw.strip():
                    cur["text"] = (cur["text"] + " " + raw.strip()).strip()
                i += 1
            sections.append(sec)
            continue
        i += 1
    return sections


def _parse_sphinx(doc):
    """:param name: ... :type name: ... :rtype: ... -> секции."""
    params = {}
    order = []
    ret = {"type": "", "text": ""}
    raises = []
    cur = None
    for raw in _dedent(doc).splitlines():
        pm = re.match(r"^\s*:param\s+([\w*]+)\s*:\s*(.*)$", raw)
        tm = re.match(r"^\s*:type\s+([\w*]+)\s*:\s*(.*)$", raw)
        rt = re.match(r"^\s*:rtype\s*:\s*(.*)$", raw)
        rm = re.match(r"^\s*:returns?\s*:\s*(.*)$", raw)
        em = re.match(r"^\s*:raises?\s+([\w.]+)\s*:\s*(.*)$", raw)
        if pm:
            n = pm.group(1)
            if n not in params:
                params[n] = {"name": n, "type": "", "default": "", "text": ""}
                order.append(n)
            params[n]["text"] = pm.group(2).strip()
            cur = (_section_target_type(params[n], "text"))
            continue
        if tm:
            n = tm.group(1)
            if n not in params:
                params[n] = {"name": n, "type": "", "default": "", "text": ""}
                order.append(n)
            params[n]["type"] = tm.group(2).strip()
            cur = (_section_target_type(params[n], "type"))
            continue
        if rt:
            ret["type"] = rt.group(1).strip()
            cur = ("ret_type", ret)
            continue
        if rm:
            ret["text"] = rm.group(1).strip()
            cur = ("ret", ret)
            continue
        if em:
            raises.append({"name": em.group(1), "type": "", "default": "",
                           "text": em.group(2).strip()})
            cur = ("raise", raises[-1])
            continue
        if cur and raw.strip():
            tag, obj = cur
            if tag == "text":
                obj["text"] = (obj["text"] + " " + raw.strip()).strip()
            elif tag == "type":
                obj["type"] = (obj["type"] + " " + raw.strip()).strip()
            elif tag == "ret":
                ret["text"] = (ret["text"] + " " + raw.strip()).strip()
            elif tag == "ret_type":
                ret["type"] = (ret["type"] + " " + raw.strip()).strip()
            elif tag == "raise":
                obj["text"] = (obj["text"] + " " + raw.strip()).strip()

    out = []
    if order:
        out.append({"title": "Параметры", "items": [params[n] for n in order]})
    if ret["type"] or ret["text"]:
        item = ret
        item["name"] = "→"
        out.append({"title": "Возвращает", "items": [item]})
    if raises:
        out.append({"title": "Исключения", "items": raises})
    return out


def _section_target_type(item, field):
    # Возвращает тег для накопления продолжения строки (text/type).
    return ("text" if field == "text" else "type", item)


def parse_sections(doc, style):
    try:
        if style == "google":
            return _parse_google(doc)
        if style == "numpy":
            return _parse_numpy(doc)
        if style == "sphinx":
            return _parse_sphinx(doc)
    except Exception:
        pass
    return []


# --------------------------------------------------------------------------
# Достраивание параметров из сигнатуры (для докстрингов без секций)
# --------------------------------------------------------------------------

def params_from_signature(signatures):
    """Первая сигнатура -> [{name,type,default}].

    Берём ТОЛЬКО первую сигнатуру: при перегрузках наборы параметров
    отличаются, объединение давало бы дубли (как было видно на print).
    """
    out = []
    first = next((x for x in signatures if "(" in x), None)
    if not first:
        return out
    inside = first[first.index("(") + 1:]
    depth, chunk, parts = 1, "", []
    for ch in inside:
        if ch == "(":
            depth += 1
        elif ch == ")":
            depth -= 1
            if depth == 0:
                break
        if ch == "," and depth == 1:
            parts.append(chunk)
            chunk = ""
        else:
            chunk += ch
    if chunk.strip():
        parts.append(chunk)
    for p in parts:
        p = p.strip().replace("\n", " ")
        if not p:
            continue
        name = re.split(r"[:=]", p, maxsplit=1)[0].strip()
        if not name or name in ("/", "*"):
            continue
        typ, default = "", ""
        tm = re.search(r":\s*([^=]+)", p)
        if tm:
            typ = tm.group(1).strip()
        dm = re.search(r"=\s*(.+)$", p)
        if dm:
            default = dm.group(1).strip()
        out.append({"name": name, "type": typ, "default": default, "text": ""})
    return out


# --------------------------------------------------------------------------
# Источник символа (для «on docs.python.org» в подвале карточки)
# --------------------------------------------------------------------------

def attach_param_docs(params, docstring):
    """Привязывает описания из «плоского» докстринга (CPython-стиль).

    В докстринге print после основного текста идут пары:
        sep
          string inserted between values, default a space.
    Имя без отступа + строки с отступом сопоставляются параметру сигнатуры.
    """
    if not docstring or not params:
        return params
    names = {p["name"].lstrip("*") for p in params}
    lines = docstring.splitlines()
    i = 0
    while i < len(lines) - 1:
        head = lines[i].strip()
        nxt = lines[i + 1]
        if (head in names and lines[i] == head
                and nxt.startswith((" ", "\t")) and nxt.strip()):
            text = nxt.strip()
            i += 2
            while i < len(lines) and lines[i].strip() and lines[i][:1] in (" ", "\t"):
                text += " " + lines[i].strip()
                i += 1
            for p in params:
                if p["name"].lstrip("*") == head:
                    if not p["text"]:
                        p["text"] = text
                    break
            continue
        i += 1
    return params


def _in_typeshed(path_s):
    """Путь к .pyi-стабу из typeshed."""
    return path_s.endswith(".pyi") and "typeshed" in path_s.replace("\\", "/")


def _package_of(path_s):
    """(пакет, путь внутри пакета) для файла из site-packages.

    Например /venv/lib/python3.14/site-packages/numpy/random/mtrand.pyi ->
    ("numpy", "numpy/random/mtrand.pyi"). Для torch/_C/__init__.pyi ->
    ("torch", "torch/_C/__init__.pyi").
    """
    norm = path_s.replace("\\", "/")
    for marker in ("/site-packages/", "/dist-packages/"):
        idx = norm.find(marker)
        if idx >= 0:
            rel = norm[idx + len(marker):]
            parts = [p for p in rel.split("/") if p]
            pkg = parts[0] if parts else ""
            return pkg, rel
    return "", norm


def _docs_url(pkg, rel):
    """Ссылка на документацию стороннего пакета (если она предсказуема).

    Документации в исходниках пакета обычно нет, поэтому для известных
    библиотек подставляем официальный сайт; иначе url пустой и карточка
    показывает только источник.
    """
    if not pkg:
        return ""
    return _KNOWN_DOCS.get(pkg, "")


# Официальная документация популярных пакетов (для подвала карточки).
_KNOWN_DOCS = {
    "numpy": "https://numpy.org/doc/stable/reference/",
    "torch": "https://pytorch.org/docs/stable/",
    "torchvision": "https://pytorch.org/vision/stable/",
    "torchaudio": "https://pytorch.org/audio/stable/",
    "matplotlib": "https://matplotlib.org/stable/api/",
    "pandas": "https://pandas.pydata.org/docs/reference/",
    "scipy": "https://docs.scipy.org/doc/scipy/reference/",
    "sklearn": "https://scikit-learn.org/stable/modules/classes.html",
    "PIL": "https://pillow.readthedocs.io/en/stable/",
    "cv2": "https://docs.opencv.org/4.x/",
}


def _is_builtin_module(module_name):
    return module_name in ("", "builtins", "__builtin__")


def source_of(name_obj):
    """Откуда взят символ: stdlib / site-packages / файл проекта.

    Порядок проверок важен: встроенные символы (`print`, `len`, ...) и модули
    stdlib определяются ДО эвристики по «site-packages». Причина: jedi отдаёт
    для них module_path в собственный бандл typeshed, который лежит как раз
    внутри site-packages/jedi/third_party/typeshed — из-за этого `print`
    помечался как third-party и терял ссылку на docs.python.org.
    """
    full = name_obj.full_name or ""
    top = full.split(".")[0]
    try:
        path = name_obj.module_path
    except Exception:
        path = None
    try:
        module_name = name_obj.module_name or ""
    except Exception:
        module_name = ""
    try:
        builtin = bool(name_obj.in_builtin_module())
    except Exception:
        builtin = False

    path_s = str(path).replace("\\", "/") if path else ""
    # Стабы typeshed поставляются ВНУТРИ пакета jedi (site-packages/jedi/
    # third_party/typeshed), поэтому путь из site-packages ещё не означает
    # сторонний пакет: для встроенного print это как раз typeshed-стаб.
    is_jedi_bundle = "/jedi/third_party/typeshed/" in path_s
    third_party = (not is_jedi_bundle) and \
        ("/site-packages/" in path_s or "/dist-packages/" in path_s)

    # 1. Сторонние пакеты (наиболее частый случай для этой IDE: numpy, torch).
    #    Проверяется ДО in_builtin_module(): jedi для C-расширений из
    #    site-packages (numpy.random.mtrand, torch._C._VariableFunctions)
    #    возвращает in_builtin_module() == True, и такой символ уходил в
    #    stdlib со ссылкой на несуществующую страницу документации.
    if third_party:
        pkg, rel = _package_of(path_s)
        return {"kind": "site-packages", "name": pkg, "url": _docs_url(pkg, rel)}

    # 2. Встроенные объекты Python — ссылка на раздел функций/типов.
    #    in_builtin_module() учитываем только ВНЕ site-packages (см. п.1).
    if builtin or _is_builtin_module(module_name) or top in ("builtins", "__builtin__"):
        return {"kind": "stdlib", "name": "builtins",
                "url": "https://docs.python.org/3/library/functions.html"}

    # 3. Модули стандартной библиотеки (в т.ч. их .pyi-стабы из typeshed).
    stdlib_module = is_jedi_bundle or bool(path_s and _in_typeshed(path_s)) or \
        bool(path_s and "/lib/python" in path_s) or \
        module_name in sys.builtin_module_names
    if stdlib_module:
        mod = module_name or top
        # os.path — «замороженное» алиас-пространство: jedi может разрешить
        # конкретную реализацию платформы (posixpath/ntpath/macpath), у которой
        # нет своей страницы в документации Python. Ссылаемся на os.path.
        if mod in ("posixpath", "ntpath", "macpath", "os.path"):
            mod = "os.path"
        return {"kind": "stdlib", "name": mod,
                "url": "https://docs.python.org/3/library/%s.html" % mod}

    # 4. Живой исходник на диске (файл проекта или установленный модуль).
    if path_s:
        return {"kind": "file", "name": path_s, "url": ""}

    return {"kind": "unknown", "name": top, "url": ""}


# --------------------------------------------------------------------------
# Локальное определение по AST (для символов текущего файла)
# --------------------------------------------------------------------------

def local_ast_info(path, line, word, text):
    if not path or not os.path.isfile(path):
        if not text:
            return None
        src = text
    else:
        try:
            src = open(path, "r", encoding="utf-8", errors="replace").read()
        except Exception:
            src = text or ""

    try:
        tree = ast.parse(src)
    except SyntaxError:
        return None

    found = None
    # 1. def/class с этим именем
    for node in ast.walk(tree):
        if isinstance(node, (ast.FunctionDef, ast.AsyncFunctionDef, ast.ClassDef)):
            if node.name == word:
                found = node
                break
    if found is not None:
        return {"node": found, "kind": "class" if isinstance(found, ast.ClassDef) else "function",
                "lineno": found.lineno}

    # 2. имя где-то в тексте (переменная/параметр) — не показываем как def
    for node in ast.walk(tree):
        if isinstance(node, ast.Name) and node.id == word:
            return {"node": None, "kind": "variable", "lineno": getattr(node, "lineno", 0)}
    return None


# --------------------------------------------------------------------------
# Основное
# --------------------------------------------------------------------------

def _clean_sections(sections):
    """Убирает пустые секции и склеивает дубликаты по заголовку.

    Докстринги сторонних пакетов часто содержат НЕСКОЛЬКО копий описания
    (jedi отдаёт докстринг, повторяющий блоки для каждой перегрузки), из-за
    чего «Параметры/Возвращает/Notes/Examples» шли два раза. Пустые секции
    (title без items и без продолжения) в карточке не нужны.
    """
    merged = []
    index = {}
    for sec in sections or []:
        title = (sec.get("title") or "").strip()
        items = sec.get("items") or []
        if not items:
            continue                       # пустых секций в карточке не показываем
        if title in index:
            exist = index[title]
            seen = {(_item_key(it)) for it in exist["items"]}
            for it in items:
                if _item_key(it) not in seen:
                    exist["items"].append(it)
                    seen.add(_item_key(it))
            continue
        copied = {"title": title, "items": list(items)}
        index[title] = copied
        merged.append(copied)
    return merged


def _item_key(item):
    return (item.get("name") or "", item.get("type") or "", item.get("default") or "")


def _signature_rank(sig):
    """Оценка «информативности» сигнатуры для выбора главной.

    Больше параметров — полезнее. Безымянные заглушки вида `f() -> int`
    (у numpy C-функций) проигрывают. Классы (`Linear(in_features: int, ...)`)
    обычно и так на первом месте и ничего не теряют.
    """
    if not sig or "(" not in sig:
        return -1
    inner = ""
    depth = 0
    start = sig.index("(") + 1
    for i in range(start, len(sig)):
        ch = sig[i]
        if ch in "([{":
            depth += 1
            continue
        if ch in ")]}":
            if depth == 0:
                break
            depth -= 1
            continue
        if ch == "," and depth == 0:
            inner += ","
            continue
        inner += ch
    params = [p for p in inner.split(",") if p.strip() and p.strip() not in ("/", "*")]
    return len(params)


def _trim_docstring(doc, sigs):
    """Готовит докстринг для карточки.

    1. Убирает из начала повторённые строки-сигнатуры (jedi включает их в
       docstring, а мы показываем сигнатуры отдельным блоком).
    2. Отрезает секции примеров/замечаний, если текст очень длинный:
       у numpy/torch doctest-примеры занимают тысячи символов и делают
       карточку нечитаемой. Основное описание и параметры сохраняются.
    """
    if not doc:
        return ""
    lines = doc.splitlines()

    # 1. Ведущие строки, которые совпадают с известными сигнатурами.
    sig_set = {s.strip() for s in (sigs or [])}
    skip = 0
    while skip < len(lines):
        cur = lines[skip].strip()
        if cur and (cur in sig_set or _looks_like_signature(cur)):
            skip += 1
            continue
        break
    while skip < len(lines) and not lines[skip].strip():
        skip += 1
    lines = lines[skip:]

    # 2. Обрезка по блокам «Examples/Notes/See Also/References».
    if len("\n".join(lines)) > 1200:
        stop_markers = ("Examples", "Notes", "See Also", "References",
                        "Примеры", "Замечания", "См. также")
        out = []
        for i, raw in enumerate(lines):
            stripped = raw.strip()
            if stripped in stop_markers:
                nxt = lines[i + 1].strip() if i + 1 < len(lines) else ""
                if set(nxt) and set(nxt) <= set("-~="):   # заголовок numpy-стиля
                    break
            out.append(raw)
        lines = out

    # 3. Вырезаем из тела блоки секций (заголовок + подчёркивание + его
    #    содержимое до следующего заголовка): они уже разобраны в отдельные
    #    секции карточки, иначе текст дублируется — сырым и таблицей.
    out = []
    i = 0
    in_section = False
    while i < len(lines):
        stripped = lines[i].strip()
        is_heading = False
        if stripped in _RU_SECTION_TITLES:
            nxt = lines[i + 1].strip() if i + 1 < len(lines) else ""
            if nxt and set(nxt) <= set("-~="):
                is_heading = True
        if is_heading:
            in_section = True
            i += 2                        # заголовок + подчёркивание
            continue
        if in_section:
            # Секция продолжается до пустой строки перед новым заголовком.
            if stripped == "":
                in_section = False
                out.append("")
            i += 1
            continue
        out.append(lines[i])
        i += 1
    lines = out

    return "\n".join(lines).strip("\n")


def _looks_like_signature(text):
    """Строка похожа на сигнатуру функции: `name(...)` или `name(...) -> T`."""
    if "(" not in text or ")" not in text:
        return False
    head = text.split("(", 1)[0].strip()
    if not re.fullmatch(r"[\w.*]+", head or "-"):
        return False
    # Продолжения вроде "sep: str" — не сигнатура (нет скобок в начале).
    return text.index("(") <= len(head) + 1


def read_request():
    data = sys.stdin.read()
    if not data or not data.strip():
        return {}
    return json.loads(data)


def _sig_needs_enrich(sigs):
    """Нужно ли добирать сигнатуру через infer().

    Признаки «заглушки»: сигнатур нет вовсе, либо единственная сигнатура не
    содержит ни одного параметра (`randn() -> float`) — у настоящих функций
    сторонних пакетов параметры есть, и их знает infer().
    """
    if not sigs:
        return True
    if len(sigs) == 1:
        only = sigs[0]
        if "(" in only:
            inner = only[only.index("(") + 1:only.rfind(")")] if ")" in only else ""
            if not inner.strip():
                return True
    return False


def _signatures_at_position(script, line, column):
    """Сигнатуры символа под курсором через infer() (для членов пакетов).

    help() у C-расширений (numpy.random.mtrand, torch._C._*) часто отдаёт
    «statement» без параметров, тогда как infer() возвращает реальный
    Function/Class, у которого есть get_signatures().
    """
    out = []
    try:
        inferred = script.infer(line, column)
    except Exception:
        return out
    for obj in inferred:
        try:
            for sg in obj.get_signatures():
                try:
                    out.append(sg.to_string())
                except Exception:
                    pass
        except Exception:
            continue
    return out


def main():
    req = read_request()
    path = req.get("path") or ""
    line = int(req.get("line") or 0) + 1     # jedi: 1-based
    column = int(req.get("character") or 0) + 1

    resp = {
        "ok": False,
        "kind": "none",
        "module": "",
        "qualname": "",
        "display_name": "",
        "signature": "",
        "overloads": [],
        "docstring": "",
        "docstyle": "python",
        "sections": [],
        "source": {"kind": "unknown", "name": "", "url": ""},
        "callable": False,
        "definition": None,
    }

    # Текст документа: из файла (если есть) либо пусто.
    text = ""
    if path and os.path.isfile(path):
        try:
            text = open(path, "r", encoding="utf-8", errors="replace").read()
        except Exception:
            text = ""

    try:
        import jedi
    except Exception as exc:
        resp["error"] = "jedi недоступен: %s" % exc
        print(json.dumps(resp, ensure_ascii=False))
        return

    word = ""
    try:
        # ВАЖНО: line уже переведён в 1-based (для jedi). Для среза строк нужно
        # 0-based, то есть line - 1. Здесь был двойной учёт: слово искалось на
        # строку ВЫШЕ, из-за чего наведение на np.random.randn брало "numpy"
        # из import-строки и возвращало чужой/пустой символ.
        lines = text.splitlines()
        row = line - 1
        if 0 <= row < len(lines):
            src_line = lines[row]
            col = max(column - 1, 0)
            m = re.match(r"\w+", src_line[col:])
            if not m:
                m = re.search(r"\w+$", src_line[:max(column, 1)])
            if m:
                word = m.group(0)
    except Exception:
        pass

    definitions = []
    try:
        script = jedi.Script(code=text or None, path=path or None)
        definitions = script.help(line, column)
    except Exception as exc:
        resp["error"] = "jedi.help: %s" % exc

    # Оставляем только реально осмысленные определения.
    defs = [d for d in definitions if getattr(d, "full_name", None)]
    if not defs and word:
        try:
            defs = jedi.Script(code=text or None, path=path or None).goto(line, column, follow_imports=True)
        except Exception:
            defs = []

    # Выбор: точное совпадение по имени, иначе первый осмысленный.
    chosen = None
    if word:
        chosen = next((d for d in defs if d.name == word), None)
    if chosen is None and defs:
        chosen = defs[0]

    if chosen is not None:
        resp["ok"] = True
        resp["kind"] = chosen.type or "none"
        resp["display_name"] = chosen.name or word
        resp["qualname"] = chosen.full_name or chosen.name
        resp["module"] = chosen.module_name or ""
        resp["callable"] = chosen.type in ("function", "class", "builtin") or bool(chosen.get_signatures())

        # Сигнатуры (jedi может отдать несколько перегрузок)
        sigs = []
        try:
            for s in chosen.get_signatures():
                try:
                    sigs.append(s.to_string())
                except Exception:
                    pass
        except Exception:
            pass
        # дедуп, сохраняя порядок
        uniq_sigs = []
        for s in sigs:
            if s not in uniq_sigs:
                uniq_sigs.append(s)

        # Добор сигнатуры: у членов сторонних пакетов jedi иногда отдаёт
        # type='statement' и «заглушку» без параметров (numpy.random.randn ->
        # "randn() -> float"), хотя infer() знает настоящий callable.
        # Пробуем получить сигнатуру по позиции курсора.
        if _sig_needs_enrich(uniq_sigs):
            extra = _signatures_at_position(script, line, column)
            for s in extra:
                if s and s not in uniq_sigs:
                    uniq_sigs.append(s)

        # Основной сигнатурой делаем САМУЮ ИНФОРМАТИВНУЮ:
        # у numpy/torch первая перегрузка часто «randn() -> float» без
        # параметров, а полезная идёт следующей. Порядок: больше параметров
        # важнее; при равенстве сохраняем исходный (стабильная сортировка).
        if len(uniq_sigs) > 1:
            uniq_sigs.sort(key=_signature_rank, reverse=True)

        if uniq_sigs:
            resp["signature"] = uniq_sigs[0]
            if len(uniq_sigs) > 1:
                resp["overloads"] = uniq_sigs[1:]

        # Докстринг — без сигнатуры (jedi docstring(raw=True) при необходимости)
        try:
            doc = chosen.docstring()
            if not doc:
                doc = chosen.docstring(raw=True) or ""
        except Exception:
            doc = ""
        resp["docstring"] = _trim_docstring(doc or "", uniq_sigs)
        resp["docstyle"] = detect_docstyle(resp["docstring"])

        resp["sections"] = _clean_sections(
            parse_sections(resp["docstring"], resp["docstyle"]))
        if not resp["sections"] and resp["docstring"] and resp["callable"]:
            params = params_from_signature(uniq_sigs)
            if params:
                resp["sections"] = [{"title": "Параметры", "items": params}]
            # Описания параметров из плоского докстринга (CPython-стиль).
            attach_param_docs(params, resp["docstring"])

        resp["source"] = source_of(chosen)
        try:
            p = chosen.get_definition_start_position()
            if p:
                resp["definition"] = {"line": p[0], "column": p[1]}
        except Exception:
            pass
    elif word:
        # локальный AST: переменная в текущем файле или оператор
        info = local_ast_info(path, line - 1, word, text)
        if info and info["kind"] in ("function", "class"):
            resp["ok"] = True
            resp["kind"] = info["kind"]
            resp["display_name"] = word
            resp["qualname"] = word
            resp["module"] = os.path.splitext(os.path.basename(path or "file"))[0]
            resp["source"] = {"kind": "project", "name": os.path.basename(path or ""),
                              "url": ""}
            src = (text or "").splitlines()
            if 0 < info["lineno"] <= len(src):
                sig = src[info["lineno"] - 1].strip()
                # многострочная сигнатура
                j = info["lineno"]
                while not sig.rstrip().endswith(":") and j < len(src) and j - info["lineno"] < 15:
                    sig += "\n" + src[j].strip()
                    j += 1
                resp["signature"] = sig

    print(json.dumps(resp, ensure_ascii=False))
    try:
        sys.stdout.flush()
    except Exception:
        pass


if __name__ == "__main__":
    try:
        main()
    except Exception as exc:  # последняя линия защиты: всё равно отдаём JSON
        print(json.dumps({"ok": False, "error": "fatal: %s" % exc}, ensure_ascii=False))
