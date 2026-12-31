#!/usr/bin/env bash
# Reproduces the 90-invocation empty-poll experiment from docs/SPEC.md Appendix
# against pinned rcsoccersim/rcssserver commit ce870013f2c6b31b9e93774abb2822c2f346c287.
set -euo pipefail

PINNED_COMMIT="ce870013f2c6b31b9e93774abb2822c2f346c287"
RCSS_DIR="${1:-}"
WORK_TMP="$(mktemp -d "${TMPDIR:-/tmp}/empty_poll.XXXXXXXX")"
trap 'rm -rf "$WORK_TMP"' EXIT

if [[ -z "$RCSS_DIR" ]]; then
  RCSS_DIR="$WORK_TMP/rcssserver"
  git init -q "$RCSS_DIR"
  git -C "$RCSS_DIR" remote add origin https://github.com/rcsoccersim/rcssserver.git
  git -C "$RCSS_DIR" fetch -q --depth 1 origin "$PINNED_COMMIT"
  git -C "$RCSS_DIR" checkout -q FETCH_HEAD
fi

test "$(git -C "$RCSS_DIR" rev-parse HEAD)" = "$PINNED_COMMIT"
git -C "$RCSS_DIR" diff --exit-code HEAD -- src/random.h src/stadium.cpp

echo "# Toolchain: $(g++ --version | head -n 1)"
echo "# Arch: $(uname -m) | Kernel: $(uname -r)"
echo "# Commit: $PINNED_COMMIT"
echo "# Columns: seed empty_polls first_client_index next_draw"

{
cat <<'CPP'
#include "rcssserver/src/random.h"
#include <vector>
#include <iostream>
#include <iomanip>
struct Client { int recv(){return -1;} };
CPP
sed -n '2558,2575p' "$RCSS_DIR/src/stadium.cpp"
cat <<'CPP'
int main(int argc,char**argv){
  DefaultRNG::seed(std::stoi(argv[1]));
  Client c[22]; std::vector<Client*> v;
  for(auto& a:c)v.push_back(&a);
  for(int i=0;i<std::stoi(argv[2]);i++)recv_from_clients(v);
  std::cout<<argv[1]<<" "<<argv[2]<<" "<<v.front()-c<<" "
           <<std::setprecision(16)<<drand(-0.1,0.1)<<"\n";
}
CPP
} > "$WORK_TMP/p.cpp"

g++ -I"$(dirname "$RCSS_DIR")" -std=c++17 -fno-fast-math -ffp-contract=off "$WORK_TMP/p.cpp" -o "$WORK_TMP/p"

for s in 1 42 2026; do
  for k in 0 1 2; do
    "$WORK_TMP/p" "$s" "$k" > "$WORK_TMP/first"
    for i in $(seq 2 10); do
      "$WORK_TMP/p" "$s" "$k" > "$WORK_TMP/repeat"
      cmp "$WORK_TMP/first" "$WORK_TMP/repeat"
    done
    cat "$WORK_TMP/first"
  done
done
