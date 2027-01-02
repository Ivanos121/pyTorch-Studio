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
