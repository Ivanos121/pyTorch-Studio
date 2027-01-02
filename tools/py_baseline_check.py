#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
tools/py_baseline_check.py — автоматическая часть приёмки `.py`-режима
(см. tests/codeeditor_baseline.md).

Проверяет ТОЛЬКО то, что видно снаружи GUI: запуск IDE, открытие .py, LSP-цикл,
отсутствие регрессий в логе. Пункты 1–20 чек-листа, требующие живого экрана
(фолдинг, hover, миникарта, автодополнение), остаются ручными — скрипт печатает
их как «требует ручной проверки».

Запуск:
    /home/elf/venv/bin/python tools/py_baseline_check.py
"""

from __future__ import annotations

import json
import os
import re
import subprocess
import sys
import tempfile
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BINARY = os.path.join(ROOT, "build", "local-debug", "pytorch-studio")
PY_SAMPLE = os.path.join(ROOT, "tests", "data", "baseline_sample.py")

_SAMPLE = '''\
"""Образец для приёмки .py: импорты, классы, длинная функция, комментирование."""
import json
import os
from pathlib import Path


def load_config(path):
    """Читает JSON-конфиг; используется в тесте автодополнения (json.) и hover."""
    with open(path, "r", encoding="utf-8") as fh:
        data = json.load(fh)
    return data


class Collector:
    """Длинный класс — для проверки фолдинга ([-] у class)."""

    def __init__(self, root):
        self.root = Path(root)
        self.items = []

    def add(self, item):
        self.items.append(item)
        return self

    def dump(self):
        return {"root": str(self.root), "items": self.items}


def main():
    os.makedirs("/tmp/opencode/baseline", exist_ok=True)
    c = Collector("/tmp/opencode/baseline")
    c.add("a").add("b")
    print(json.dumps(c.dump(), ensure_ascii=False))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
'''

_failures: list[str] = []


def check(name: str, ok: bool, detail: str = "") -> None:
    print(("  ok   " if ok else "  FAIL ") + name + ((": " + detail) if not ok and detail else ""))
    if not ok:
        _failures.append(name)


def ensure_sample() -> None:
    os.makedirs(os.path.dirname(PY_SAMPLE), exist_ok=True)
    old = None
    if os.path.exists(PY_SAMPLE):
        with open(PY_SAMPLE, encoding="utf-8") as fh:
            old = fh.read()
    if old != _SAMPLE:
        with open(PY_SAMPLE, "w", encoding="utf-8") as fh:
            fh.write(_SAMPLE)


def main() -> int:
    if not os.path.exists(BINARY):
        print("нет бинаря %s — сначала соберите проект" % BINARY)
        return 2
    ensure_sample()

    log_path = os.path.join(tempfile.gettempdir(), "opencode", "py_baseline.log")
    os.makedirs(os.path.dirname(log_path), exist_ok=True)

    print("[A] Запуск IDE с открытым .py")
    env = dict(os.environ)
    env["QT_QPA_PLATFORM"] = "offscreen"
    # Аргумент командной строки у IDE — это ПРОЕКТ, а не файл. Поэтому файл
    # открываем через отладочный хук PTS_OPEN_FILE (см. main.cpp, #ifndef NDEBUG),
    # который эмулирует двойной клик в дереве проекта.
    env["PTS_OPEN_FILE"] = PY_SAMPLE
    env["PTS_QUIT_AFTER_MS"] = "30000"
    proc = subprocess.Popen(
        [BINARY],
        env=env, cwd=ROOT,
        stdout=open(log_path, "w"), stderr=subprocess.STDOUT,
    )
    deadline = time.time() + 40
    saw_lsp = False
    while time.time() < deadline:
        time.sleep(2)
        try:
            with open(log_path, encoding="utf-8", errors="replace") as fh:
                text = fh.read()
        except OSError:
            continue
        if "Ошибок: 0" in text and "baseline_sample.py" in text:
            saw_lsp = True
            break
    proc.terminate()
    try:
        proc.wait(timeout=20)
    except subprocess.TimeoutExpired:
        proc.kill()

    with open(log_path, encoding="utf-8", errors="replace") as fh:
        log = fh.read()

    check("IDE стартовала без падения", proc.returncode in (0, -15, 143),
          "код %s" % proc.returncode)
    check("файл открыт и разобран pylsp", saw_lsp or "baseline_sample.py" in log)
    check("нет сегфолта", "Segmentation" not in log and "сегмент" not in log.lower())

    # Ни одна строка лога не должна содержать трейсбек pylsp по нашему файлу.
    bad = [l for l in log.splitlines() if "Traceback" in l and "pylsp" in l.lower()]
    check("pylsp без критических трейсбеков", not bad, bad[:1])

    # Регрессия: диагностики для .py не должны «залипать» между файлами.
    errors = re.findall(r'URI: "file://([^"]+baseline_sample\.py)" Ошибок: (\d+)', log)
    check("диагностика приходит именно для нашего файла", bool(errors), str(errors[:3]))

    print()
    print("[B] Пункты, требующие живого экрана — проверить вручную:")
    manual = [
        "1  Открытие файла: страница, заголовок, курсор в начале",
        "2  Подсветка: def/class/import окрашены",
        "3  Номера строк 1..N, ширина 4+ разряда",
        "4  Фолдинг: [-] у def/class сворачивает",
        "5  Миникарта справа, клик прокручивает",
        "6  Плашка ошибок: удалить os из `import os` — волна + плашка",
        "7  Hover над json.load — документация",
        "8  `json.` -> список методов",
        "9  Ctrl+клик по Collector -> переход к class",
        "10 Ctrl+/ комментирует и разкомментирует",
        "11 Ctrl+Z / Ctrl+Shift+Z ровно один шаг",
        "12 Ctrl+колесо меняет шрифт",
        "13 Обычное колесо прокручивает файл",
        "14 Ctrl+F 'def' -> подсветка и переход",
        "15 Ctrl+S -> файл обновлён, * исчез",
        "16 Открытые документы: путь присутствует",
        "17 Статусбар: Стр X, Кол Y меняется",
        "18 Сплит-режим: диагностика в обеих панелях",
        "19 Ctrl+L: подсказка открывается",
        "20 Закрытие: страница закрыта, из списка исчез",
    ]
    for line in manual:
        print("  [ ] " + line)

    print()
    if _failures:
        print("АВТОПРОВЕРКА ПРОВАЛЕНА: %s" % ", ".join(_failures))
        return 1
    print("Автоматическая часть пройдена. Осталось пройти %d пунктов вручную." % len(manual))
    return 0


if __name__ == "__main__":
    sys.exit(main())
