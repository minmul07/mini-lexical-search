#!/usr/bin/env bash
# 마일스톤 커밋의 비 UI 소스와 하네스 하나를 Release 조건으로 빌드한다.
# usage: build.sh <commit> <harness.cpp> <output-binary> [--with-tui]
set -euo pipefail

commit=$1 harness=$(realpath "$2") output=$(realpath -m "$3") with_tui=${4:-}
repo=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
source_dir="$repo/build/milestones/src/$commit"

if [[ ! -d $source_dir ]]; then
    rm -rf "$source_dir.tmp" && mkdir -p "$source_dir.tmp"
    # 초기 커밋에는 third_party가 없다.
    paths=$(git -C "$repo" ls-tree --name-only "$commit" include src third_party)
    # shellcheck disable=SC2086
    git -C "$repo" archive "$commit" $paths | tar -x -C "$source_dir.tmp"
    mv "$source_dir.tmp" "$source_dir"
fi

cd "$source_dir"
sources=$(find src -name '*.cpp' ! -name main.cpp ! -path 'src/presentation/*' | sort)
flags=(-std=c++20 -O3 -DNDEBUG -pthread -Iinclude -Isrc)
if [[ $with_tui == --with-tui ]]; then
    sources+=" $(find src/presentation -name '*.cpp' | sort) third_party/ftxui/ftxui.cpp"
    flags+=(-isystem third_party/ftxui)
fi

libs=()
# 1fbb6e5는 SHA-256에 OpenSSL을 썼다. 이후 커밋은 자체 구현이다.
grep -rqs 'openssl/' src include && libs+=(-lcrypto)

mkdir -p "$(dirname "$output")"
# shellcheck disable=SC2086
g++ "${flags[@]}" $sources "$harness" -o "$output" "${libs[@]}"
