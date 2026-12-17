#!/usr/bin/env bash
# Собирает набор и гоняет слои снизу вверх, останавливаясь на первом упавшем.
# Первый упавший слой и есть самый нижний сломанный уровень, а внутри слоя L0
# текст ошибки называет сломанную функцию.

set -u

HERE="$(cd "$(dirname "$0")" && pwd)"
LAB="${HAMARC_DIR:-$HERE/..}"
BUILD="${HAMARC_BUILD:-$HERE/build}"
SAN=0
STOP=1
LAYERS=""
JOBS="$( (nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 4) )"

usage() {
  cat <<'USAGE'
Использование: ./check.sh [опции] [L0 L1 ...]

  --all          не останавливаться на первом упавшем слое
  --fast         прореженные переборы (так же гоняет мутационный скрипт)
  --san          собрать с ASan и UBSan (необязательно, см. README)
  --lab PATH     путь к репозиторию лабы (по умолчанию каталог выше)
  --rebuild      переконфигурировать сборку с нуля
  -h, --help     эта справка

Слои: L0 отдельные функции, L1 кодек, L2 поток блоков, L3 формат архива,
      L4 операции, L5 командная строка.

Разбор всегда начинать со слоя L0: он проверяет внутренние функции лабы по
одной и называет сломанную функцию прямо в тексте ошибки.
USAGE
}

while [ $# -gt 0 ]; do
  case "$1" in
    --san) SAN=1; BUILD="${HAMARC_BUILD:-$HERE/build-san}" ;;
    --all) STOP=0 ;;
    --fast) export HAMARC_TEST_BUDGET=fast ;;
    --lab) shift; LAB="$1" ;;
    --rebuild) rm -rf "$BUILD" ;;
    -h|--help) usage; exit 0 ;;
    L0|L1|L2|L3|L4|L5) LAYERS="$LAYERS $1" ;;
    l0|l1|l2|l3|l4|l5) LAYERS="$LAYERS $(echo "$1" | tr 'a-z' 'A-Z')" ;;
    *) echo "неизвестный аргумент: $1"; usage; exit 2 ;;
  esac
  shift
done

if [ ! -f "$LAB/lib/archiver.cpp" ]; then
  echo "не нашёл лабу: $LAB"
  echo "укажи путь: ./check.sh --lab /path/to/publiclab4"
  exit 2
fi
LAB="$(cd "$LAB" && pwd)"

# Слой | что печатать | программа | фильтр тестов | где искать баг.
steps() {
  cat <<'LIST'
L0|L0 hamming|probe_hamming|L0Hamming|lib/hamming.cpp, сломанная функция названа в самом тесте
L0|L0 stream|probe_stream|L0Stream|lib/hamming_stream.cpp, сломанная функция названа в самом тесте
L0|L0 archiver|probe_archiver|L0Archiver|lib/archiver.cpp, сломанная функция названа в самом тесте
L0|L0 main|probe_main|L0Main|bin/main.cpp, сломанная функция названа в самом тесте
L1|L1|hamarc_unit|L1|lib/hamming.cpp (кодек целиком)
L2|L2|hamarc_unit|L2|lib/hamming_stream.cpp (HammingEncoder, HammingDecoder)
L3|L3|hamarc_unit|L3|lib/archiver.cpp (заголовок записи, порядок полей, размеры)
L4|L4|hamarc_unit|L4|lib/archiver.cpp (Create, Append, List, Extract, Delete, Concatenate)
L5|L5|hamarc_cli|L5|bin/main.cpp (разбор аргументов, коды возврата, вывод)
LIST
}

# Запуск через bash -c: иначе родительская оболочка печатает "Abort trap: 6",
# когда санитайзер убивает процесс.
run_quiet() {
  bash -c '"$1" --gtest_filter="$2*" --gtest_fail_fast $4 >"$3" 2>&1' \
    _ "$1" "$2" "$3" "${4:-}" 2>/dev/null
}

echo "лаба:   $LAB"
echo "сборка: $BUILD"
if [ "$SAN" = "1" ]; then
  SAN_FLAGS="-O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all"
  cmake -S "$HERE" -B "$BUILD" -DHAMARC_DIR="$LAB" -DCMAKE_BUILD_TYPE= \
    -DCMAKE_CXX_FLAGS="$SAN_FLAGS" >/dev/null || exit 2
else
  cmake -S "$HERE" -B "$BUILD" -DHAMARC_DIR="$LAB" -DCMAKE_BUILD_TYPE=Release >/dev/null || exit 2
fi

if ! cmake --build "$BUILD" -j"$JOBS" >"$BUILD/build.log" 2>&1; then
  echo "✗ сборка не прошла:"
  grep -E 'error:|Error' "$BUILD/build.log" | head -20
fi
if [ ! -x "$BUILD/hamarc_cli" ]; then
  echo "✗ не собрался hamarc_cli, смотри $BUILD/build.log"
  exit 2
fi

if [ -z "$LAYERS" ]; then
  LAYERS="L0 L1 L2 L3 L4 L5"
fi

FAILED=""
while IFS='|' read -r layer title binary filter hint; do
  case " $LAYERS " in
    *" $layer "*) ;;
    *) continue ;;
  esac
  log="$BUILD/$filter.log"
  printf '%-15s ' "$title"
  if [ ! -x "$BUILD/$binary" ]; then
    echo "✗ программа $binary не собралась, смотри $BUILD/build.log"
    FAILED="$FAILED $title"
    [ "$STOP" = "1" ] && exit 1
    continue
  fi
  if run_quiet "$BUILD/$binary" "$filter" "$log" --gtest_brief=1; then
    count="$(grep -oE '[0-9]+ tests? from' "$log" | head -1 | grep -oE '^[0-9]+')"
    echo "✓ ${count:-?} тестов"
  else
    echo "✗"
    first="$(grep -m1 -oE '^\[  FAILED  \] [^ ]+' "$log" | sed 's/^\[  FAILED  \] //')"
    if [ -z "$first" ]; then
      # Процесс умер (санитайзер, segfault): имя теста ищем в подробном выводе.
      run_quiet "$BUILD/$binary" "$filter" "$log.full"
      first="$(grep -oE '^\[ RUN      \] [^ ]+' "$log.full" | tail -1 | sed 's/^\[ RUN      \] //')"
      [ -n "$first" ] && first="$first (процесс упал, а не просто не сошлись значения)"
      cat "$log.full" >>"$log"
    fi
    echo
    echo "✗ первый упавший тест: ${first:-не распознан, смотри $log}"
    echo "   ищи баг здесь: $hint"
    echo
    if grep -q -E 'ERROR: AddressSanitizer|runtime error:' "$log"; then
      grep -m1 -A6 -E 'ERROR: AddressSanitizer|runtime error:' "$log"
    else
      grep -vE '^Running main\(\)|: Skipped$|^\[==========\]|^\[----------\]|^\[  PASSED  \]|^\[  SKIPPED \]|^\[ RUN      \]|^\[       OK \]|^\[  FAILED  \]' \
        "$log" | cat -s | sed -n '1,40p'
    fi
    echo
    echo "   полный вывод: $log"
    FAILED="$FAILED $title"
    [ "$STOP" = "1" ] && exit 1
  fi
done <<EOF
$(steps)
EOF

if [ -n "$FAILED" ]; then
  echo "упало:$FAILED"
  exit 1
fi
echo "всё зелёное"
