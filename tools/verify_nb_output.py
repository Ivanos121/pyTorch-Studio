#!/usr/bin/env python3
"""Принимает .ipynb, сгенерированный C++ NotebookDocument::saveToFile,
и проверяет его валидатором nbformat (тот же, что у Jupyter Lab).

Использование:  python3 verify_nb_output.py <file.ipynb>
"""
import json
import sys

import nbformat
from nbformat.validator import validate


def main() -> int:
    path = sys.argv[1]
    raw = open(path, encoding="utf-8").read()
    doc = json.loads(raw)
    validate(nbformat.from_dict(doc), relax_add_props=True)

    print(f"OK  {path}")
    print(f"    cells={len(doc['cells'])}  nbformat={doc['nbformat']}.{doc['nbformat_minor']}")
    for i, c in enumerate(doc["cells"]):
        src = c.get("source")
        if isinstance(src, list):
            preview = "".join(src).split("\n")[0][:40]
            kind = "array"
        else:
            preview = src.split("\n")[0][:40]
            kind = "string"
        print(f"    [{i}] {c['cell_type']:9s} id={c.get('id','-'):20s} src={kind:6s} :: {preview}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
