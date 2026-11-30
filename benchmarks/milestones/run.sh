#!/usr/bin/env bash
# issue #20 마일스톤 벤치마크. 각 경우를 별도 프로세스로 RUNS회 실행하고 raw CSV에 누적한다.
# usage: run.sh [phase ...]   phases: build roundtrip index load search topk reindex viewer naive scale recheck
# 단계를 생략하면 build부터 naive까지 실행한다. scale과 recheck는 따로 지정한다.
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
repo=$(git -C "$here" rev-parse --show-toplevel)
docs=$repo/documents
work=$repo/build/milestones/work
bin=$repo/build/milestones/bin
raw=$(realpath -m "${RAW:-$here/results/raw.csv}")
runs=${RUNS:-3}

# commit  harness  query-syntax(none|old|new)
milestones=(
    "1fbb6e5 era_a none"
    "cd3d8cb era_a old"
    "a0f30c9 era_b_pre_topk old"
    "568e1f5 era_b old"
    "59b8511 era_b old"
    "13824f5 era_b old"
    "c2ef15e era_b old"
    "11f8cbc era_b old"
    "40105ac era_b old"
    "ee886d2 era_c old"
    "6ff6c97 era_c old"
    "97ac584 era_c old"
    "b858128 era_c old"
    "ecdd54e era_c new"
    "2ecc351 era_c new"
    "0b5438d era_c new"
    "651da39 era_c new"
    "4dce548 era_c new"
    "8078ef5 era_c new"
    "1ebeae5 era_c new"
)
topk_commits=(568e1f5 59b8511 13824f5 c2ef15e 11f8cbc 40105ac)
reindex_commits=(2ecc351 0b5438d 1ebeae5)
viewer_commits=(6ff6c97 97ac584)
naive_commit=1ebeae5
viewer_file=$docs/united-states-code/usc42.md  # 코퍼스에서 가장 긴 파일

query() {  # query <syntax> <name>
    case $1:$2 in
        *:common) echo section ;;
        *:rare) echo quagga ;;
        *:nomatch) echo xylophone ;;
        old:and) echo "tax AND income" ;;
        old:or) echo "tax OR income" ;;
        new:and) echo "tax & income" ;;
        new:or) echo "tax income" ;;
    esac
}
queries=(common rare nomatch and or)

# measure <commit> <scenario> <run> <command...>
# 하네스의 key=value 출력과 /usr/bin/time의 최대 RSS를 commit,scenario,run,key,value 행으로 남긴다.
measure() {
    local commit=$1 scenario=$2 run=$3 out status=ok
    shift 3
    out=$(mktemp)
    if ! /usr/bin/time -f "max_rss_kib=%M" -o "$out.time" timeout 1800 "$@" >"$out" 2>"$out.err"; then
        status=fail
        echo "FAIL $commit $scenario run $run: $(tail -n 3 "$out.err" | tr '\n' ' ')" >&2
    fi
    {
        grep -E '^[a-z_]+=' "$out" || true
        grep -E '^max_rss_kib=' "$out.time" || true
        echo "status=$status"
    } | while IFS='=' read -r key value; do
        echo "$commit,$scenario,$run,$key,$value"
    done >>"$raw"
    echo "$commit $scenario run $run: $status $(paste -sd' ' "$out" | cut -c1-160)" >&2
    rm -f "$out" "$out.time" "$out.err"
}

harness_bin() { echo "$bin/$2-$1"; }  # harness_bin <commit> <harness>

phase_build() {
    for entry in "${milestones[@]}"; do
        read -r commit harness _ <<<"$entry"
        "$here/build.sh" "$commit" "$here/harness/$harness.cpp" "$(harness_bin "$commit" "$harness")"
    done
    for commit in "${viewer_commits[@]}"; do
        "$here/build.sh" "$commit" "$here/harness/viewer.cpp" "$(harness_bin "$commit" viewer)" --with-tui
    done
    "$here/build.sh" "$naive_commit" "$here/harness/naive.cpp" "$(harness_bin "$naive_commit" naive)"
}

warm_cache() { cat "$docs"/*/* >/dev/null; }

phase_index() {
    warm_cache
    for run in $(seq "$runs"); do
        for entry in "${milestones[@]}"; do
            read -r commit harness _ <<<"$entry"
            local snapshot=$work/$commit/snapshot
            mkdir -p "$work/$commit" && rm -f "$snapshot"
            BENCH_NO_ROUNDTRIP=1 measure "$commit" index "$run" "$(harness_bin "$commit" "$harness")" index "$docs" "$snapshot"
            [[ -f $snapshot ]] && echo "$commit,index,$run,bytes,$(stat -c %s "$snapshot")" >>"$raw"
        done
    done
}

# 저장 후 다시 로드한 Posting이 메모리의 Posting과 같은지 커밋마다 한 번 확인한다.
phase_roundtrip() {
    for entry in "${milestones[@]}"; do
        read -r commit harness _ <<<"$entry"
        rm -f "$work/$commit/roundtrip"
        measure "$commit" roundtrip 1 "$(harness_bin "$commit" "$harness")" index "$docs" "$work/$commit/roundtrip"
        rm -f "$work/$commit/roundtrip"
    done
}

phase_load() {
    warm_cache
    for run in $(seq "$runs"); do
        for entry in "${milestones[@]}"; do
            read -r commit harness _ <<<"$entry"
            measure "$commit" load "$run" "$(harness_bin "$commit" "$harness")" load "$work/$commit/snapshot"
        done
    done
}

phase_search() {
    warm_cache
    for run in $(seq "$runs"); do
        for entry in "${milestones[@]}"; do
            read -r commit harness syntax <<<"$entry"
            [[ $syntax == none ]] && continue
            for name in "${queries[@]}"; do
                measure "$commit" "search-$name" "$run" "$(harness_bin "$commit" "$harness")" \
                    search "$work/$commit/snapshot" "$(query "$syntax" "$name")"
            done
        done
    done
}

phase_topk() {
    for run in $(seq "$runs"); do
        for commit in "${topk_commits[@]}"; do
            for name in common or; do
                measure "$commit" "topk-$name" "$run" "$(harness_bin "$commit" era_b)" \
                    topk "$work/$commit/snapshot" "$(query old "$name")"
            done
        done
    done
}

# 원본 코퍼스는 건드리지 않고 mtime을 보존한 복사본을 변형한다.
phase_reindex() {
    local corpus=$work/reindex-corpus target sample=usc01.md
    rm -rf "$corpus" && mkdir -p "$corpus" && cp -a "$docs/." "$corpus/"
    target=$corpus/united-states-code
    for commit in "${reindex_commits[@]}"; do
        rm -f "$work/$commit/reindex-base"
        "$(harness_bin "$commit" era_c)" index "$corpus" "$work/$commit/reindex-base" >/dev/null
    done
    for run in $(seq "$runs"); do
        for scenario in unchanged touch-all modify-one add-one remove-one; do
            for commit in "${reindex_commits[@]}"; do
                cp "$work/$commit/reindex-base" "$work/$commit/reindex-snapshot"
                case $scenario in
                    touch-all) touch "$target"/* ;;
                    modify-one) echo "benchmark appended line" >>"$target/$sample" ;;
                    add-one) cp "$target/$sample" "$target/added.md" ;;
                    remove-one) rm "$target/$sample" ;;
                esac
                measure "$commit" "reindex-$scenario" "$run" "$(harness_bin "$commit" era_c)" \
                    reindex "$corpus" "$work/$commit/reindex-snapshot"
                rm -f "$target/added.md"
                cp -a "$docs/united-states-code/." "$target/"  # 내용과 mtime 복원
            done
        done
    done
}

phase_viewer() {
    for run in $(seq "$runs"); do
        for commit in "${viewer_commits[@]}"; do
            measure "$commit" viewer "$run" "$(harness_bin "$commit" viewer)" viewer "$viewer_file" 40 120
        done
    done
}

phase_naive() {
    warm_cache
    for run in $(seq "$runs"); do
        for name in "${queries[@]}"; do
            measure "$naive_commit" "naive-$name" "$run" "$(harness_bin "$naive_commit" naive)" \
                naive "$docs" "$work/$naive_commit/snapshot" "$(query new "$name")"
        done
    done
}

# 같은 바이트를 파일 수만 바꿔 나눈 코퍼스. 58은 원본이다.
scale_corpus() {  # scale_corpus <file-count>
    local count=$1 dir=$work/scale-$1/docs
    if [[ $count == 58 ]]; then echo "$docs"; return; fi
    if [[ ! -d $dir ]]; then
        mkdir -p "$dir.tmp"
        cat "$docs"/united-states-code/* | split -n "l/$count" -d -a 5 --additional-suffix=.md - "$dir.tmp/part-"
        mv "$dir.tmp" "$dir"
    fi
    echo "$dir"
}

# 문서 수에 따른 변화. 성능 수정 전(651da39)·후(1ebeae5)와 Top-K 비교가 가능한 마지막 커밋(40105ac)만
# 측정한다. Naive 비교는 수정 후 커밋으로만 한다.
phase_scale() {
    local counts=(58 100 1000 10000) before=651da39 latest=1ebeae5 topk=40105ac
    for count in "${counts[@]}"; do find "$(scale_corpus "$count")" -type f -exec cat {} + >/dev/null; done
    for run in $(seq "$runs"); do
        for count in "${counts[@]}"; do
            local corpus snapshots=$work/scale-$count
            corpus=$(scale_corpus "$count")
            mkdir -p "$snapshots"
            for pair in "$before era_c" "$latest era_c" "$topk era_b"; do
                read -r commit harness <<<"$pair"
                rm -f "$snapshots/$commit.snapshot"
                BENCH_NO_ROUNDTRIP=1 measure "$commit" "files$count-index" "$run" \
                    "$(harness_bin "$commit" "$harness")" index "$corpus" "$snapshots/$commit.snapshot"
                echo "$commit,files$count-index,$run,bytes,$(stat -c %s "$snapshots/$commit.snapshot")" >>"$raw"
            done
            for name in "${queries[@]}"; do
                for commit in "$before" "$latest"; do
                    measure "$commit" "files$count-search-$name" "$run" "$(harness_bin "$commit" era_c)" \
                        search "$snapshots/$commit.snapshot" "$(query new "$name")"
                done
                measure "$latest" "files$count-naive-$name" "$run" "$(harness_bin "$latest" naive)" \
                    naive "$corpus" "$snapshots/$latest.snapshot" "$(query new "$name")"
            done
            for name in common or; do
                measure "$topk" "files$count-topk-$name" "$run" "$(harness_bin "$topk" era_b)" \
                    topk "$snapshots/$topk.snapshot" "$(query old "$name")"
            done
        done
    done
}

# 3회로 판단하지 못한 검색 항목을 issue 기준(워밍업 1회 + 측정 7회)으로 다시 잰다.
# RUNS=7 RAW=.../recheck.csv run.sh recheck 로 실행한다. index 단계의 스냅샷을 재사용한다.
phase_recheck() {
    local cases=(
        "cd3d8cb era_a old common" "a0f30c9 era_b_pre_topk old common" "568e1f5 era_b old common"
        "13824f5 era_b old common" "40105ac era_b old common" "ee886d2 era_c old common"
        "651da39 era_c new common" "1ebeae5 era_c new common"
    )
    for commit in ee886d2 b858128 ecdd54e 651da39 1ebeae5; do
        syntax=old; [[ $commit == ee886d2 || $commit == b858128 ]] || syntax=new
        cases+=("$commit era_c $syntax and" "$commit era_c $syntax or")
    done
    warm_cache
    for run in $(seq 0 "$runs"); do
        for entry in "${cases[@]}"; do
            read -r commit harness syntax name <<<"$entry"
            local command=("$(harness_bin "$commit" "$harness")" search "$work/$commit/snapshot" "$(query "$syntax" "$name")")
            if ((run == 0)); then "${command[@]}" >/dev/null; else measure "$commit" "search-$name" "$run" "${command[@]}"; fi
        done
    done
}

mkdir -p "$(dirname "$raw")" "$work"
cd "$work"  # 일부 버전은 현재 디렉터리의 .data/log.log에 로그를 남긴다.
[[ -f $raw ]] || echo "commit,scenario,run,key,value" >"$raw"
phases=("$@")
((${#phases[@]})) || phases=(build roundtrip index load search topk reindex viewer naive)
for phase in "${phases[@]}"; do "phase_$phase"; done
