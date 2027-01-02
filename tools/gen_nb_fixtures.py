#!/usr/bin/env python3
"""Генерация тестовых Jupyter Notebook (.ipynb v4) для редактора блокнотов.

Создаёт набор фикстур, каждая из которых проверяет отдельную грань парсинга
и сериализации NotebookDocument:
  - analytics_q1_q4.ipynb  : «эталонный» блокнот со скриншота
  - unicode_cells.ipynb    : юникод, эмодзи, кириллица, суррогатные пары
  - edge_cases.ipynb       : пустые ячейки, одиночный \n, длинные строки
  - outputs_variety.ipynb  : все типы outputs (stream/execute_result/display_data/error)
  - minimal.ipynb          : один пустой code-блок
  - empty_cells.ipynb      : пустой массив cells
  - broken_json.ipynb      : намеренно битый JSON (последняя строка не обрывается)
  - not_v4.ipynb           : nbformat=3 (проверка отказа от миграции)
"""
from __future__ import annotations

import json
import os
import sys
from pathlib import Path

OUT = Path(sys.argv[1] if len(sys.argv) > 1 else "/home/elf/zcc/z1/nout_tests")
# Скрипт идемпотентен: перегенерирует фикстуры поверх существующих.
OUT.mkdir(parents=True, exist_ok=True)


def split_source(text: str) -> list[str]:
    """Разбивает исходник на строки так, как это делает jupyter/nbformat:
    каждая строка, кроме последней, оканчивается '\\n'.
    """
    if text == "":
        return []
    lines = text.split("\n")
    return [line + "\n" for line in lines[:-1]] + ([lines[-1]] if lines[-1] else [])


def md(cell_id: str, text: str) -> dict:
    return {
        "cell_type": "markdown",
        "id": cell_id,
        "metadata": {},
        "source": split_source(text),
    }


def code(cell_id: str, text: str, *, execution_count=None, outputs=None) -> dict:
    return {
        "cell_type": "code",
        "id": cell_id,
        "execution_count": execution_count,
        "metadata": {},
        "outputs": outputs or [],
        "source": split_source(text),
    }


def nb(cells: list[dict], *, minor: int = 5,
       metadata: dict | None = None) -> dict:
    return {
        "cells": cells,
        "metadata": metadata or {
            "kernelspec": {
                "display_name": "Python 3",
                "language": "python",
                "name": "python3",
            },
            "language_info": {"name": "python", "version": "3.14.0"},
        },
        "nbformat": 4,
        "nbformat_minor": minor,
    }


def write(name: str, doc: dict | str, *, compact: bool = False) -> None:
    path = OUT / name
    if isinstance(doc, str):
        path.write_text(doc, encoding="utf-8")
        return
    text = json.dumps(doc, ensure_ascii=False,
                      indent=None if compact else 1,
                      separators=(",", ": ") if compact else None)
    path.write_text(text + "\n", encoding="utf-8")


# ---------------------------------------------------------------- 1. эталон
analytics_cells = [
    md("md-intro-0001",
       "# Анализ выручки и автотесты\n"
       "\n"
       "Модульный прототип блокнота: запускайте функции, классы и тесты прямо "
       "из гуттера ячеек."),
    code("code-data-0002",
         "import pandas as pd\n"
         "\n"
         "class RevenueMetrics:\n"
         "    def __init__(self, values):\n"
         "        self.values = list(values)\n"
         "\n"
         "    def total_revenue(self):\n"
         "        return sum(self.values)\n"
         "\n"
         "def calculate_margin(revenue, cost):\n"
         "    return round((revenue - cost) / revenue * 100, 1)\n",
         execution_count=1,
         outputs=[{
             "name": "stdout",
             "output_type": "stream",
             "text": ["RevenueMetrics загружен\n", "calculate_margin готов\n"],
         }]),
    code("code-tests-0003",
         "def test_total_revenue():\n"
         "    m = RevenueMetrics([420, 515, 490, 640])\n"
         "    assert m.total_revenue() == 2065\n"
         "\n"
         "def test_calculate_margin():\n"
         "    assert calculate_margin(500, 350) == 30.0\n"
         "\n"
         "class TestQuarterlySuite:\n"
         "    def test_quarter_count(self):\n"
         "        assert len(RevenueMetrics([420, 515, 490, 640]).values) == 4\n",
         execution_count=2,
         outputs=[{
             "name": "stdout",
             "output_type": "stream",
             "text": ["3 passed in 0.06s\n"],
         }]),
    code("code-table-0004",
         "df = pd.DataFrame({\n"
         "    'Квартал': ['K1', 'K2', 'K3', 'K4'],\n"
         "    'Выручка': [420, 515, 490, 640],\n"
         "    'Прибыль': [110, 175, 135, 250],\n"
         "    'Маржа %': [26.2, 34.0, 27.4, 39.1],\n"
         "    'Рост': ['+8.2%', '+22.6%', '-4.9%', '+30.8%'],\n"
         "})\n"
         "df",
         execution_count=3,
         outputs=[{
             "data": {
                 "text/html": [
                     "<table border=\"1\" class=\"dataframe\">\n",
                     "  <thead><tr><th>Квартал</th><th>Выручка</th></tr></thead>\n",
                     "  <tbody><tr><td>K1</td><td>420</td></tr></tbody>\n",
                     "</table>"
                 ],
                 "text/plain": [
                     "  Квартал  Выручка\n",
                     "0      K1      420"
                 ],
             },
             "execution_count": 3,
             "metadata": {},
             "output_type": "execute_result",
         }]),
]
write("analytics_q1_q4.ipynb", nb(analytics_cells))

# ------------------------------------------------------------- 2. юникод
unicode_cells = [
    md("md-uni-0101",
       "## Тест юникода 🚀\n"
       "\n"
       "Кириллица, эмодзи 😀, математика ∑∫∂, мёртвые символы \u200b"),
    code("code-uni-0102",
         "сообщение = \"Привет, мир! 🌍\"\n"
         "print(сообщение)\n",
         execution_count=1,
         outputs=[{
             "name": "stdout",
             "output_type": "stream",
             "text": ["Привет, мир! 🌍\n"],
         }]),
    code("code-uni-0103",
         "emoji = '👨‍👩‍👧‍👦'\n"
         "assert len(emoji) > 0\n",
         execution_count=2),
]
write("unicode_cells.ipynb", nb(unicode_cells))

# ------------------------------------------------------------ 3. граничные
edge_cells = [
    md("md-edge-0201", ""),                     # пустой markdown
    code("code-edge-0202", "", execution_count=None),          # пустой code
    code("code-edge-0203", "\n"),                # одиночный перевод строки
    code("code-edge-0204", "\n\n\n"),            # несколько пустых строк
    code("code-edge-0205", "x = 1"),             # без завершающего \n
    md("md-edge-0206", "Строка без перевода"),   # markdown без \n
    code("code-edge-0207",
         "# длинная строка\n" + "y = " + " + ".join(["1"] * 120) + "\n"),
    code("code-edge-0208", "z = 1\n", execution_count=None),
]
write("edge_cases.ipynb", nb(edge_cells))

# -------------------------------------------------- 4. всё разнообразие outputs
outputs_variety_cells = [
    code("code-out-0301",
         "print('stdout line 1')\n"
         "print('stdout line 2', file=__import__('sys').stderr)\n",
         execution_count=1,
         outputs=[
             {"name": "stdout", "output_type": "stream",
              "text": ["stdout line 1\n"]},
             {"name": "stderr", "output_type": "stream",
              "text": ["stdout line 2\n"]},
         ]),
    code("code-out-0302",
         "2 + 2",
         execution_count=2,
         outputs=[{
             "data": {"text/plain": ["4"]},
             "execution_count": 2,
             "metadata": {},
             "output_type": "execute_result",
         }]),
    code("code-out-0303",
         "from IPython.display import display, Markdown\n"
         "display(Markdown('**жирный**'))\n",
         execution_count=3,
         outputs=[{
             "data": {"text/markdown": ["**жирный**"],
                      "text/plain": ["<IPython.core.display.Markdown object>"]},
             "metadata": {},
             "output_type": "display_data",
         }]),
    code("code-out-0304",
         "def fail():\n"
         "    raise AssertionError('ожидаемое падение в строке 8')\n"
         "\n"
         "fail()\n",
         execution_count=4,
         outputs=[{
             "ename": "AssertionError",
             "evalue": "ожидаемое падение в строке 8",
             "output_type": "error",
             "traceback": [
                 "\u001b[0;31m---------------------------------------------------------------------------\u001b[0m",
                 "\u001b[0;31mAssertionError\u001b[0m                            Traceback (most recent call last)",
                 "Cell \u001b[0;32mIn[4], line 4\u001b[0m\n"
                 "\u001b[0;32m      1\u001b[0m \u001b[38;5;28;01mdef\u001b[39;00m \u001b[38;5;21mfail\u001b[39m():\n"
                 "\u001b[0;32m      2\u001b[0m     \u001b[38;5;28;01mraise\u001b[39;00m \u001b[38;5;167;01mAssertionError\u001b[39;00m(\u001b[38;5;124m'\u001b[39m\u001b[38;5;124mожидаемое падение в строке 8\u001b[39m\u001b[38;5;124m'\u001b[39m)\n",
                 "\u001b[0;31mAssertionError\u001b[0m: ожидаемое падение в строке 8",
             ],
         }]),
    code("code-out-0305",
         "import time\n"
         "print('после break')\n",
         execution_count=5,
         outputs=[{
             "name": "stdout",
             "output_type": "stream",
             "text": ["Ostровато\n"],
         }]),
]
write("outputs_variety.ipynb", nb(outputs_variety_cells))

# ---------------------------------------------------------------- 5. minimal
write("minimal.ipynb",
      nb([code("code-min-0401", "", execution_count=None)]),
      compact=True)

# ------------------------------------------------------- 6. пустой блокнот
write("empty_cells.ipynb", nb([]), compact=True)

# --------------------------------------------------------- 7. битый JSON
write("broken_json.ipynb",
      '{\n "cells": [\n  {"cell_type": "code", "source": ["x = 1\\n"]},\n'
      '  {"cell_type": "code", "source": ["y = 2')

# ------------------------------------------------------- 8. nbformat = 3
v3 = {
    "cells": [
        {"cell_type": "heading", "level": 1, "metadata": {}, "source": "Старый"},
        {"cell_type": "code", "collapsed": False, "input": ["x = 1"],
         "language": "python", "metadata": {}, "outputs": []},
    ],
    "metadata": {"name": ""},
    "nbformat": 3,
    "nbformat_minor": 0,
}
write("not_v4.ipynb", v3)

print(f"Готово: {OUT}")
for p in sorted(OUT.glob("*.ipynb")):
    print(f"  {p.name:28s} {p.stat().st_size:7d} байт")
