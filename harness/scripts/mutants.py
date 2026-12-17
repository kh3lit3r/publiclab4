#!/usr/bin/env python3
"""Мутационный прогон набора тестов.

Копирует лабу во временный каталог, по очереди вносит по одной правке в одну
строку, пересобирает набор и гоняет слои, относящиеся к этому файлу. Если тесты
остались зелёными, правка «выжила»: баг в этой строке набор не ловит.

Запуск из каталога harness:

    python3 scripts/mutants.py
    python3 scripts/mutants.py --file lib/hamming.cpp
    python3 scripts/mutants.py --file lib/hamming.cpp --lines 40-80

Прогон долгий: на каждую правку уходит пересборка. Набор зелёный и без него,
мутационный прогон нужен только для поиска дыр в покрытии.
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# Какие программы гонять, если правка попала в этот файл. Порядок — снизу вверх.
LAYERS = {
    "lib/hamming.cpp": ["probe_hamming", "hamarc_unit"],
    "lib/hamming_stream.cpp": ["probe_stream", "hamarc_unit"],
    "lib/archiver.cpp": ["probe_archiver", "hamarc_unit", "hamarc_cli"],
    "bin/main.cpp": ["probe_main", "hamarc_cli"],
}

SWAPS = [
    ("<=", "<"), ("<", "<="), (">=", ">"), (">", ">="),
    ("==", "!="), ("!=", "=="),
    ("&&", "||"), ("||", "&&"),
    ("^=", "|="), ("|=", "&="), ("&=", "|="),
    (">>", "<<"), ("<<", ">>"),
    ("+=", "-="), ("-=", "+="),
    ("true", "false"), ("false", "true"),
]

SKIP = re.compile(r"^\s*(//|#|$|\}|namespace)")


def mutations(line):
    """Варианты правки одной строки: по одной замене за раз."""
    out = []
    for old, new in SWAPS:
        start = 0
        while True:
            at = line.find(old, start)
            if at < 0:
                break
            start = at + 1
            if old in ("<", ">"):
                before = line[at - 1] if at else " "
                after = line[at + 1] if at + 1 < len(line) else " "
                if before in "<>=!" or after in "<>=":
                    continue
            if old in ("true", "false"):
                before = line[at - 1] if at else " "
                after = line[at + len(old)] if at + len(old) < len(line) else " "
                if before.isalnum() or before == "_" or after.isalnum() or after == "_":
                    continue
            out.append(line[:at] + new + line[at + len(old):])
    for match in re.finditer(r"(?<![\w.])(\d+)(?![\w.])", line):
        value = int(match.group(1))
        out.append(line[:match.start()] + str(value + 1) + line[match.end():])
    return out


def run(cmd, env=None):
    return subprocess.run(cmd, shell=True, env=env, capture_output=True, text=True)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--lab", default=os.path.join(HERE, ".."),
                        help="репозиторий лабы (по умолчанию каталог выше harness)")
    parser.add_argument("--file", action="append", default=[],
                        help="какой файл мутировать; можно повторять")
    parser.add_argument("--lines", default="", help="диапазон строк, например 40-80")
    parser.add_argument("--jobs", default=str(os.cpu_count() or 4))
    args = parser.parse_args()

    lab = os.path.abspath(args.lab)
    files = args.file or list(LAYERS)
    low, high = 1, 10 ** 9
    if args.lines:
        parts = args.lines.split("-")
        low, high = int(parts[0]), int(parts[-1])

    work = tempfile.mkdtemp(prefix="hamarc_mutants_")
    copy = os.path.join(work, "lab")
    shutil.copytree(lab, copy, ignore=shutil.ignore_patterns(
        ".git", "build", "build-san", "harness"))
    build = os.path.join(work, "build")

    env = dict(os.environ, HAMARC_TEST_BUDGET="fast")
    setup = run(f'cmake -S "{HERE}" -B "{build}" -DHAMARC_DIR="{copy}" -DCMAKE_BUILD_TYPE=Release')
    if setup.returncode != 0:
        print(setup.stdout + setup.stderr)
        return 2
    if run(f'cmake --build "{build}" -j{args.jobs}').returncode != 0:
        print("чистая сборка не прошла, мутанты бессмысленны")
        return 2

    survived = []
    caught = 0
    broken = 0
    for name in files:
        path = os.path.join(copy, name)
        original = open(path).read()
        lines = original.split("\n")
        for number, line in enumerate(lines, 1):
            if number < low or number > high or SKIP.match(line):
                continue
            for variant in mutations(line):
                patched = list(lines)
                patched[number - 1] = variant
                open(path, "w").write("\n".join(patched))
                if run(f'cmake --build "{build}" -j{args.jobs}').returncode != 0:
                    broken += 1
                    continue
                failed = ""
                for program in LAYERS[name]:
                    done = run(f'"{build}/{program}" --gtest_fail_fast --gtest_brief=1', env=env)
                    if done.returncode != 0:
                        failed = program
                        break
                if failed:
                    caught += 1
                else:
                    survived.append((name, number, variant.strip()))
                    print(f"[ВЫЖИЛ] {name}:{number}  {variant.strip()[:70]}")
                sys.stdout.flush()
        open(path, "w").write(original)

    print()
    print(f"поймано {caught}, выжило {len(survived)}, не собралось {broken}")
    for name, number, variant in survived:
        print(f"  {name}:{number}  {variant[:90]}")
    print(f"временный каталог: {work}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
