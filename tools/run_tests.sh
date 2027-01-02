#!/usr/bin/env bash
# tools/run_tests.sh — единая точка прогона всех автотестов блокнота.
#
# Зачем скрипт: цели живут в разных бинарях (GUI-тесты требуют offscreen,
# smoke-тест нужен питон из venv). Раньше каждый прогон набирался руками и
# легко было забыть одну цель — так и проскочили «мёртвые кнопки».
#
#   tools/run_tests.sh            # собрать и прогнать всё
#   tools/run_tests.sh --no-build # только прогнать
set -u

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD="$ROOT/build/local-debug"
PY="${PTS_PYTHON:-/home/elf/venv/bin/python}"

fail=0
pass=0

if [ "${1:-}" != "--no-build" ]; then
    echo "== сборка =="
    if ! cmake --build "$BUILD" -j"$(nproc)" >/tmp/opencode/pts_build.log 2>&1; then
        echo "СБОРКА ПРОВАЛЕНА (см. /tmp/opencode/pts_build.log)"
        tail -30 /tmp/opencode/pts_build.log
        exit 1
    fi
fi

for t in notebook-tests outputwidget-tests notebooklsp-tests \
         notebookcommands-tests notebooktoolbar-tests \
         notebookheaderbar-tests testguttermarks-tests \
         baselinechecklist-tests testtemplate-tests \
         lspdiagnosticselections-tests notebookdiagnosticfilter-tests filekind-tests \
         embeddedheight-tests wheeldispatch-tests \
         outputblocksize-tests viewportanchor-tests \
         celljsonview-tests projectsearch-tests tabsearchfield-tests docslookup-tests notebookrawslice-tests notebooksave-tests indentationguard-tests syntaxcheck-tests astcheck-tests runcopy-tests nbformatcheck-tests notebookstatusbar-tests problemlines-tests pyflakescodes-tests codeeditor-highlight-tests; do
    printf '%-28s ' "$t"
    out=$(QT_QPA_PLATFORM=offscreen "$BUILD/$t" 2>&1)
    line=$(echo "$out" | grep -E '^Totals:')
    if echo "$line" | grep -q ', 0 failed'; then
        echo "${line#Totals: }"
        pass=$((pass + 1))
    else
        echo "ПРОВАЛ"
        echo "$out" | grep -E '^(FAIL|XFAIL)' | head -20
        fail=$((fail + 1))
    fi
done

printf '%-28s ' "nb_runner_smoke"
out=$("$PY" "$ROOT/tools/nb_runner_smoke.py" 2>&1)
if echo "$out" | grep -q 'ВСЕ ПРОВЕРКИ ПРОШЛИ'; then
    echo "ok ($(echo "$out" | grep -c '  ok  ') проверок)"
    pass=$((pass + 1))
else
    echo "ПРОВАЛ"
    echo "$out" | grep -E 'FAIL|ПРОВАЛЕНО' | head -20
    fail=$((fail + 1))
fi

echo
if [ "$fail" -ne 0 ]; then
    echo "ПРОВАЛЕНО целей: $fail, прошло: $pass"
    exit 1
fi
echo "Все $pass целей прошли."
