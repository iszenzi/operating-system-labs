#!/usr/bin/env bash
# Run in Ubuntu. Keep the source tree and any existing builds intact.
set -euo pipefail
export LC_ALL=C.UTF-8
root=$(cd "$(dirname "$0")/.." && pwd)
results=$(mktemp -d "${TMPDIR:-/tmp}/osi-traces.XXXXXXXX")
echo "Results: $results"
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT

{
    . /etc/os-release
    echo "$PRETTY_NAME"
    uname -srmo
    strace --version | head -1
    cp --version | head -1
    gcc -dumpfullversion
} > "$results/environment.txt"

trace() {
    local name=$1
    shift
    strace -f -yy -s 128 -o "$results/$name.trace" -- "$@" \
        > "$results/$name.out" 2> "$results/$name.err"
}

cd "$work"
printf 'Operating systems\nLab 1\n' > source.txt
trace copy cp --reflink=never source.txt target.txt
cmp source.txt target.txt
if trace missing cp missing.txt target.txt; then
    echo 'Expected cp to fail' >&2
    exit 1
else
    test "$?" -eq 1
    grep -q 'missing.txt.*ENOENT' "$results/missing.trace"
    cmp source.txt target.txt
fi

for lab in lab02 lab03 lab04 lab05 lab06-08; do
    mkdir "$work/$lab"
    cd "$work/$lab"
    cp -R "$root/$lab"/{Makefile,src,include} .
    if [[ -d "$root/$lab/examples" ]]; then
        cp -R "$root/$lab/examples" .
    fi
    make -s -j2
    case "$lab" in
        lab02|lab04)
            printf '%s\n' examples/numbers.txt | trace "$lab" ./build/parent
            ;;
        lab03)
            trace lab03 ./build/dice --threads 4 --seed 42 10 3 21 18 100000
            ;;
        lab05)
            printf '2 42\n' | trace linked ./build/linked
            trace dynamic ./build/dynamic < examples/commands.txt
            ;;
        lab06-08)
            trace nodes ./build/controller < examples/commands.txt
            ;;
    esac
done
cd "$results"
# Compare the two IPC implementations against the expected float results.
diff -u - lab02.out <<'SUMS'
3
8
75.125
0
-4
42.5
0.875
0
55
1.00100005
SUMS
cmp lab02.out lab04.out
grep -Eq 'pipe2?\(' lab02.trace
grep -q 'MAP_SHARED' lab04.trace

grep -Fxq 'Побед игрока 1: 60598' lab03.out
grep -Fxq 'Побед игрока 2: 35264' lab03.out
grep -Fxq 'Ничьих: 4138' lab03.out
test "$(grep -oE 'TID=[0-9]+' lab03.err | sort -u | wc -l)" -eq 4

grep -Fxq '101010' linked.out
awk 'NR == 1 {first = $1}
     NR == 2 {binary = $1}
     NR == 3 {second = $1}
     END {exit !(NR == 4 && first > 1.933 && first < 1.934 &&
                binary == "101010" && second > 1.958 && second < 1.959 &&
                $1 == "1120")}' dynamic.out
grep -q 'mmap(.*liblabmath1.so' linked.trace
grep -q 'mmap(.*liblabmath2.so' dynamic.trace

# Responses from different nodes can arrive in either order.
test "$(grep -E '^Ok: [0-9]+$' nodes.out | sort -u | wc -l)" -eq 2
test "$(grep -c '^Ok: -1$' nodes.out)" -eq 2
test "$(grep -c '^Ok:10$' nodes.out)" -eq 2
test "$(grep -Ec '^Ok:10: [0-9]+$' nodes.out)" -eq 2
grep -Fxq 'Ok:20: 0' nodes.out
grep -Fxq 'Ok' nodes.out
test "$(wc -l < nodes.out)" -eq 10
grep -q 'connect(.*AF_INET' nodes.trace
echo 'Checks passed'
