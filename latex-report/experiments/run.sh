#!/usr/bin/env bash
# Запуск из корня проекта. Повторный запуск требует нового имени каталога.
set -eu
out="data/experiments/${1:-report_paired}"
src=src/libs/GCGen
bin=$(mktemp)
trap 'rm -f "$bin"' EXIT
g++ -O3 -std=c++17 -fopenmp -Isrc/app/cppSA -Isrc/app/cppSA/sa -Isrc/libs/Logger \
    -I"$src/src" -I"$src/sample_src" -Isrc/libs/hooke_jeeves \
    latex-report/experiments/paired.cpp "$src"/src/{IOptProblem,IGeneralOptProblem}.cpp \
    "$src"/sample_src/GKLS/{GKLSProblem,GKLSOption,gkls_random}.cpp \
    src/libs/hooke_jeeves/hooke_jeeves.cpp -o "$bin"
mkdir "$out"
measure() {
    echo "$1 dimensions, $2 steps per chain, $3"
    "$bin" "$1" "$2" "$3" > "$out/${1}d_${2}_$3.csv"
}
for dim in 5 2 3 10; do
    measure "$dim" 100000 single
done
for dim in 5 10; do
    for mode in multistart best-wins worst-replacement probabilistic stagnation; do
        measure "$dim" 100000 "$mode"
    done
    measure "$dim" 500000 single
done
