# 마일스톤 벤치마크

[issue #20](https://github.com/minmul07/mini-lexical-search/issues/20)에 따라 같은 `documents/` 코퍼스로 검색 시스템의 주요 커밋 17개와 측정 후 추가한 성능 수정 커밋 3개를 다시 빌드하고 측정했다.
인덱싱·저장·로드 시간, 스냅샷 크기, 최대 RSS, 검색 시간과 결과 범위를 비교하고 현재 인덱스 검색을 Naive Search와 비교한다.
같은 바이트를 파일 100·1,000·10,000개로 나눈 코퍼스로 문서 수에 따른 변화도 측정했다.
모든 경우를 별도 프로세스로 3회 실행했다. 3회로 판단하지 못한 검색 항목은 issue 기준(워밍업 1회와 측정 7회)으로 다시 측정했다.
표의 시간은 `중앙값 (평균)`이다. 최솟값과 최댓값은 [summary.csv](../benchmarks/milestones/results/summary.csv)에 있다.

## 요약

- **성능 수정 3건.** 측정에서 찾은 비효율을 `4dce548`, `8078ef5`, `1ebeae5`에서 고쳤다. 검색 결과와 스냅샷 바이트는 수정 전과 같다.
  - 파일 10,000개에서 `section` 첫 페이지는 75.9 ms에서 8.0 ms, 전체 순회는 253.2 ms에서 163.4 ms가 됐다.
  - 인덱싱 최대 RSS는 58개 파일에서 448.6 MiB에서 226.1 MiB, 10,000개에서 1,374.3 MiB에서 350.7 MiB가 됐다.
  - 인덱싱은 6,486 ms에서 6,017 ms가 됐다. 10,000개에서는 11,778 ms에서 7,176 ms다.
  - 대가로 58개 파일 로드가 388 ms에서 401 ms로 약 3% 느려졌다. 세션의 첫 검색은 전체 문서의 트리 순서를 한 번 계산한다(10,000개에서 약 3.6 ms).
  - 자세한 내용은 [성능 수정 전후](#성능-수정-전후)에 있다.
- **로드.** 스냅샷 형식을 JSON에서 Delta Encoding 바이너리 v3로 바꾸며 로드가 2,176~2,270 ms에서 380 ms로 줄었다.
  스냅샷은 333,627,046바이트에서 54,242,823바이트로, 로드 최대 RSS는 571.0 MiB에서 250.9 MiB로 줄었다.
- **인덱싱.** JSON 시기 7,257~7,922 ms에서 바이너리 시기 6,242~6,688 ms로 줄었다.
  줄어든 약 1초는 재저장 시간 감소(JSON 1,304~1,752 ms, v3 이후 369~400 ms)와 크기가 비슷하다.
  인덱싱 시간의 약 80%는 토큰화와 역색인 생성이라 수정 전 바이너리 시기 커밋끼리는 측정 가능한 차이가 없다.
- **첫 표시.** 파일 그룹 페이지(`ee886d2`) 이후 `section`의 첫 표시가 98.1~106.9 ms에서 0.33~0.35 ms가 됐다.
  표시 범위가 Top-10 파일의 241,288행에서 첫 페이지 50행으로 바뀌었으므로 같은 작업량의 속도 비교가 아니다.
- **전체 순회.** `section`의 395,706행 순회는 `cd3d8cb` 147.3 ms, `a0f30c9`~`40105ac` 165.0~183.7 ms, `ee886d2` 이후 136.9~145.2 ms다.
  `SearchApplication`이 모든 행을 결과 객체에 담아 반환한 시기에 느려졌고, 콜백으로 순회하는 `ee886d2`에서 처음 수준으로 돌아왔다. 7회 재측정에서도 같았다.
  AND·OR 질의의 전체 순회는 모든 버전에서 115.1~125.1 ms로 측정 가능한 차이가 없다.
- **무변경 재인덱싱.** 크기·수정 시각 기반 해시 재사용(`0b5438d`)으로 856.1 ms에서 0.3 ms가 됐다.
  수정 시각만 모두 바뀐 경우는 867.6 ms에서 1,235.4 ms로 느려졌다. 전체를 다시 해시한 뒤 새 수정 시각을 저장하기 때문이다.
- **파일 뷰어.** 지연 계산(`97ac584`)으로 891,502줄 파일의 열기가 4,208.6 ms에서 60.6 ms, 최대 RSS가 280.9 MiB에서 90.5 MiB가 됐다.
  PgDn·PgUp은 0.130~0.131 ms에서 0.154~0.155 ms로 약 18% 느려졌다.
- **Naive Search.** 현재 인덱스 검색과 Naive Search는 5개 질의 모두 같은 파일·행 집합을 반환했다.
  Naive Search는 2,012~2,177 ms, 인덱스 전체 순회는 0.026~143 ms다. 인덱스 로드 시간을 더해도 인덱스 검색이 빠르므로 [PRD 성공 기준](PRD.md#17-성공-기준) 6을 만족한다.
  파일 10,000개에서도 Naive Search는 2.1~2.4초, 인덱스 로드와 전체 순회의 합은 0.9초 이하다.
- **Top-K.** 후보가 9,933개일 때 Heap Top-K는 35.9 µs, 전체 정렬은 606.9 µs다. 후보가 58개인 실제 코퍼스에서는 차이가 없다.

## 측정 환경

| 항목 | 값 |
| --- | --- |
| 측정일 | 2026-11-30 |
| OS | Ubuntu 24.04.5 LTS, WSL2 커널 6.18.58.1-microsoft-standard-WSL2, ext4 |
| CPU·메모리 | Intel Core Ultra X7 358H 16 논리 코어, 메모리 7 GiB |
| 컴파일러 | GNU g++ 13.3.0, `-std=c++20 -O3 -DNDEBUG -pthread` |
| 코퍼스 | `documents/united-states-code/` 58개 파일, 337,235,721바이트, 5,567,000줄 |
| 질의 | 흔한 `section` 395,706행, 희귀 `quagga` 7행, 미일치 `xylophone`, AND·OR는 `tax`와 `income` |

파일별 SHA-256은 [corpus.sha256](../benchmarks/milestones/results/corpus.sha256)에 있다. 재측정 전에 코퍼스가 이 값과 같은지 확인했다.
측정 중에는 벤치마크 프로세스 1개 외에 부하가 큰 작업을 실행하지 않았다.

## 측정 방법

- [`benchmarks/milestones/build.sh`](../benchmarks/milestones/build.sh)가 커밋의 `include`·`src`를 `build/milestones/src/<커밋>`에 풀고
  `main.cpp`와 UI를 제외한 소스를 하네스와 함께 빌드한다. 뷰어 하네스만 TUI와 FTXUI를 함께 빌드한다.
- 하네스는 API 시기별로 나눴다. 각 하네스는 원문을 출력하지 않고 `key=value`만 출력한다.

  | 하네스 | 커밋 | 첫 표시 `first_*` | 전체 순회 `all_*` |
  | --- | --- | --- | --- |
  | [`era_a.cpp`](../benchmarks/milestones/harness/era_a.cpp) | `1fbb6e5`, `cd3d8cb` | 없음 | `/search`와 같이 모든 일치 문서의 모든 행을 디스크에서 읽음 |
  | [`era_b_pre_topk.cpp`](../benchmarks/milestones/harness/era_b_pre_topk.cpp) | `a0f30c9` | 전체 결과를 한 번에 표시하므로 전체 순회와 같은 값 | 문서 ID 순 모든 일치 문서·행 |
  | [`era_b.cpp`](../benchmarks/milestones/harness/era_b.cpp) | `568e1f5`~`40105ac` | TF Top-10 문서와 그 문서의 모든 일치 행 | `search(query, 0, SIZE_MAX)`로 모든 문서·행 |
  | [`era_c.cpp`](../benchmarks/milestones/harness/era_c.cpp) | `ee886d2`~`1ebeae5` | 세션의 첫 검색으로 만든 첫 페이지. 파일당 최대 10행, 50행 이상이 될 때까지 파일 추가 | 첫 페이지 다음에 `visitAllResults` 콜백으로 행 수만 셈 |
  | [`viewer.cpp`](../benchmarks/milestones/harness/viewer.cpp) | `6ff6c97`, `97ac584` | 화면 120×40 off-screen 렌더링 | 해당 없음 |
  | [`naive.cpp`](../benchmarks/milestones/harness/naive.cpp) | `1ebeae5` | 해당 없음 | 인덱스 전체 순회와 Naive Search 결과 비교 |

- 인덱싱 시간은 빈 스냅샷에서 문서 수집·해시·토큰화·역색인 생성·최초 저장까지다. 재저장은 같은 메모리 스냅샷을 다시 저장한 시간이다.
- 저장 후 다시 로드한 Posting이 메모리의 Posting과 같은지 커밋마다 한 번 확인했다. 20개 커밋 모두 같았다.
  이 확인은 최대 RSS를 부풀리므로 측정 실행에서는 `BENCH_NO_ROUNDTRIP`으로 생략했다.
- 검색 시간은 스냅샷 로드가 끝난 뒤부터 잰다. 로드 시간은 별도 열에 기록한다.
- 검색 최대 RSS는 로드·첫 표시·전체 순회를 모두 실행한 프로세스의 값이다.
- 측정 전에 코퍼스를 한 번 읽어 OS 파일 캐시를 데웠다. 회차마다 모든 커밋을 한 번씩 실행해 시간에 따른 변화가 특정 커밋에 몰리지 않게 했다.

### issue의 측정 방법과 다른 점

- issue는 워밍업 1회와 측정 7회를 요구한다. 이번 측정은 요청에 따라 경우마다 3회 실행하고 평균과 중앙값을 기록했다.
  워밍업 실행 대신 코퍼스를 미리 읽어 파일 캐시를 데웠다.
- 3회 측정이므로 실행 간 범위보다 작은 차이는 차이로 보지 않는다. 3회로 판단하지 못한 항목은 [7회 재측정](#7회-재측정)에서 issue 기준으로 다시 쟀다.
- 콜드 캐시 조건은 WSL2에서 파일 캐시를 제어하기 어려워 측정하지 않았다.
- `1fbb6e5`는 SHA-256에 OpenSSL을 사용해 `-lcrypto`를 추가로 링크했다. `build.sh`가 소스에서 `openssl/`을 찾으면 자동으로 추가한다. 다른 커밋은 조정 없이 빌드됐다.

### 측정 중 수정한 사항

`era_b.cpp`는 처음에 검색 결과의 해제 시간을 첫 표시와 전체 순회 시간에 포함했다. 같은 시기의 `era_b_pre_topk.cpp`는 해제 전에 시간을 잰다.
두 방식을 같은 스냅샷에서 번갈아 7회 실행하자 해제가 `section` 전체 순회에 11~17 ms를 더했다([era-b-free-timing.csv](../benchmarks/milestones/results/era-b-free-timing.csv)).
해제는 다음 검색 때 일어나므로 시간을 잰 뒤에 해제하도록 고쳤다.

첫 측정 뒤 성능 수정 3건을 커밋했다. 이 문서의 모든 값은 수정 커밋을 마일스톤에 더해 처음부터 다시 측정한 결과다.

## 재현 방법

```bash
benchmarks/milestones/run.sh            # 빌드, Posting 확인, 커밋별 측정
RUNS=7 RAW=benchmarks/milestones/results/recheck.csv benchmarks/milestones/run.sh recheck
RAW=benchmarks/milestones/results/scale.csv benchmarks/milestones/run.sh scale
for name in raw recheck scale; do
	python3 benchmarks/milestones/summarize.py benchmarks/milestones/results/$name.csv \
		> benchmarks/milestones/results/$name-summary.csv
done
mv benchmarks/milestones/results/raw-summary.csv benchmarks/milestones/results/summary.csv
```

`run.sh build index load`처럼 단계를 지정할 수 있다. 기본 단계는 `build`, `roundtrip`, `index`, `load`, `search`, `topk`, `reindex`, `viewer`, `naive`다.
`recheck`는 `index` 단계의 스냅샷을 재사용하고 `scale`은 따로 지정한다. `RUNS`로 반복 횟수를 바꾼다.
결과는 `commit,scenario,run,key,value` 형식으로 [raw.csv](../benchmarks/milestones/results/raw.csv), [recheck.csv](../benchmarks/milestones/results/recheck.csv), [scale.csv](../benchmarks/milestones/results/scale.csv)에 누적된다.
작업 파일은 `build/milestones/`에 생성된다. 빌드를 포함한 기본 단계는 약 24분, `recheck`는 약 2분, `scale`은 약 10분 걸렸다.

## 인덱싱·저장·로드

| 커밋 | 인덱싱 ms | 재저장 ms | 로드 ms | 스냅샷 bytes | 인덱싱 최대 RSS MiB | 로드 최대 RSS MiB |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| [`1fbb6e5`](https://github.com/minmul07/mini-lexical-search/commit/1fbb6e5) | 7,312 (7,681) | 1,752 (1,700) | 2,702 (2,740) | 360,855,613 | 570.3 | 658.9 |
| [`cd3d8cb`](https://github.com/minmul07/mini-lexical-search/commit/cd3d8cb) | 7,831 (7,707) | 1,544 (2,098) | 2,214 (2,240) | 333,627,046 | 448.5 | 571.0 |
| [`a0f30c9`](https://github.com/minmul07/mini-lexical-search/commit/a0f30c9) | 7,922 (7,712) | 1,352 (1,334) | 2,206 (2,217) | 333,627,046 | 448.6 | 571.0 |
| [`568e1f5`](https://github.com/minmul07/mini-lexical-search/commit/568e1f5) | 7,257 (7,390) | 1,326 (1,316) | 2,176 (2,213) | 333,627,046 | 448.6 | 571.0 |
| [`59b8511`](https://github.com/minmul07/mini-lexical-search/commit/59b8511) | 7,265 (7,319) | 1,304 (1,297) | 2,270 (2,286) | 333,627,046 | 448.6 | 571.0 |
| [`13824f5`](https://github.com/minmul07/mini-lexical-search/commit/13824f5) | 6,538 (6,601) | 552 (552) | 538 (539) | 171,972,912 | 448.7 | 363.2 |
| [`c2ef15e`](https://github.com/minmul07/mini-lexical-search/commit/c2ef15e) | 6,496 (6,552) | 592 (588) | 452 (460) | 119,131,461 | 448.6 | 312.8 |
| [`11f8cbc`](https://github.com/minmul07/mini-lexical-search/commit/11f8cbc) | 6,311 (6,298) | 380 (378) | 380 (382) | 54,242,823 | 448.6 | 250.9 |
| [`40105ac`](https://github.com/minmul07/mini-lexical-search/commit/40105ac) | 6,242 (6,397) | 372 (377) | 374 (372) | 54,242,823 | 448.7 | 250.8 |
| [`ee886d2`](https://github.com/minmul07/mini-lexical-search/commit/ee886d2) | 6,688 (6,689) | 379 (390) | 395 (392) | 54,242,872 | 448.6 | 250.9 |
| [`6ff6c97`](https://github.com/minmul07/mini-lexical-search/commit/6ff6c97) | 6,501 (6,715) | 387 (389) | 374 (376) | 54,242,872 | 448.5 | 250.9 |
| [`97ac584`](https://github.com/minmul07/mini-lexical-search/commit/97ac584) | 6,547 (6,761) | 373 (383) | 363 (370) | 54,242,872 | 448.7 | 251.0 |
| [`b858128`](https://github.com/minmul07/mini-lexical-search/commit/b858128) | 6,408 (6,721) | 372 (381) | 364 (369) | 54,242,872 | 448.5 | 251.0 |
| [`ecdd54e`](https://github.com/minmul07/mini-lexical-search/commit/ecdd54e) | 6,429 (6,603) | 377 (380) | 395 (404) | 54,242,872 | 448.5 | 250.9 |
| [`2ecc351`](https://github.com/minmul07/mini-lexical-search/commit/2ecc351) | 6,620 (6,607) | 381 (389) | 391 (395) | 54,242,872 | 448.6 | 251.0 |
| [`0b5438d`](https://github.com/minmul07/mini-lexical-search/commit/0b5438d) | 6,455 (6,544) | 387 (391) | 370 (373) | 54,244,090 | 448.6 | 251.0 |
| [`651da39`](https://github.com/minmul07/mini-lexical-search/commit/651da39) | 6,486 (6,493) | 372 (377) | 388 (380) | 54,244,090 | 448.6 | 251.0 |
| [`4dce548`](https://github.com/minmul07/mini-lexical-search/commit/4dce548) | 6,401 (6,445) | 400 (415) | 378 (380) | 54,244,090 | 448.6 | 251.0 |
| [`8078ef5`](https://github.com/minmul07/mini-lexical-search/commit/8078ef5) | 6,579 (6,518) | 371 (373) | 392 (391) | 54,244,090 | 448.8 | 251.0 |
| [`1ebeae5`](https://github.com/minmul07/mini-lexical-search/commit/1ebeae5) | 6,017 (5,980) | 369 (370) | 401 (407) | 54,244,090 | 226.1 | 235.7 |

- `1fbb6e5`는 토크나이저가 공백 기준이라 용어 378,235개, Posting 1,206,663개로 다른 커밋과 작업량이 다르다.
  `cd3d8cb` 이후는 모두 용어 89,873개, Posting 628,882개, 행 번호 40,775,529개로 같다.
- `8078ef5`까지 인덱싱 최대 RSS는 형식과 관계없이 448.5~448.8 MiB다. 메모리 최댓값은 저장 형식이 아니라 역색인 생성 단계에서 정해진다.
  `1ebeae5`는 역색인 구조를 바꿔 226.1 MiB가 됐다([성능 수정 전후](#성능-수정-전후)).
- JSON, 바이너리 v1, Varint v2, Delta v3 순서로 스냅샷은 333.6 MB, 172.0 MB, 119.1 MB, 54.2 MB다.
  로드는 2,176~2,270 ms, 538 ms, 452 ms, 380 ms이고 로드 최대 RSS는 571.0 MiB, 363.2 MiB, 312.8 MiB, 250.9 MiB다.
- `ee886d2`(v4 인덱싱 루트)와 `0b5438d`(v5 파일 메타데이터)의 크기 증가는 각각 49바이트, 1,218바이트다. 성능 수정 3건은 스냅샷 바이트를 바꾸지 않았다.

### 인덱싱 시간의 구성

`651da39`와 `1ebeae5`의 `SearchApplication::index` 단계 시간을 번갈아 3회 측정했다.

| 단계 | `651da39` ms | `1ebeae5` ms |
| --- | ---: | ---: |
| 메타데이터·SHA-256 해시 | 853~864 | 856~883 |
| 토큰화·역색인 생성 | 4,990~5,072 | 4,572~4,614 |
| 저장 | 337~338 | 333~344 |
| 전체 | 6,191~6,263 | 5,785~5,830 |

인덱싱 시간을 제한하는 것은 토큰화이며 저장 형식 변경이 줄일 수 있는 범위는 저장 시간뿐이다.
`1ebeae5`가 줄인 약 0.45초는 모두 토큰화·역색인 생성 단계에서 나왔다.

이 단독 실행은 표의 인덱싱 시간보다 약 0.2~0.3초 짧다.
본 측정은 커밋마다 수백 MB의 스냅샷을 연속으로 기록하므로 앞선 쓰기의 영향을 받은 것으로 추정한다.
커밋 간 비교는 같은 조건에서 교차 실행했으므로 유효하지만 절대값은 단독 실행보다 크다.

## 검색

결과 파일·행 수는 3회 모두 같았고 읽기 경고는 0건이었다.

### 흔한 검색어 `section`

| 커밋 | 첫 표시 ms | 첫 표시 파일 / 행 | 전체 순회 ms | 전체 파일 / 행 | 최대 RSS MiB |
| --- | ---: | ---: | ---: | ---: | ---: |
| [`cd3d8cb`](https://github.com/minmul07/mini-lexical-search/commit/cd3d8cb) | - | - | 147.262 (147.049) | 58 / 395,706 | 571.0 |
| [`a0f30c9`](https://github.com/minmul07/mini-lexical-search/commit/a0f30c9) | 165.433 (166.591) | 58 / 395,706 | 165.433 (166.591) | 58 / 395,706 | 571.3 |
| [`568e1f5`](https://github.com/minmul07/mini-lexical-search/commit/568e1f5) | 98.320 (99.178) | 10 / 241,288 | 167.730 (168.628) | 58 / 395,706 | 571.1 |
| [`59b8511`](https://github.com/minmul07/mini-lexical-search/commit/59b8511) | 99.747 (100.800) | 10 / 241,288 | 165.005 (164.750) | 58 / 395,706 | 571.2 |
| [`13824f5`](https://github.com/minmul07/mini-lexical-search/commit/13824f5) | 98.126 (98.692) | 10 / 241,288 | 168.649 (169.286) | 58 / 395,706 | 363.2 |
| [`c2ef15e`](https://github.com/minmul07/mini-lexical-search/commit/c2ef15e) | 99.385 (99.595) | 10 / 241,288 | 174.518 (173.346) | 58 / 395,706 | 334.0 |
| [`11f8cbc`](https://github.com/minmul07/mini-lexical-search/commit/11f8cbc) | 103.617 (103.480) | 10 / 241,288 | 170.824 (173.442) | 58 / 395,706 | 334.0 |
| [`40105ac`](https://github.com/minmul07/mini-lexical-search/commit/40105ac) | 106.879 (106.150) | 10 / 241,288 | 183.668 (181.725) | 58 / 395,706 | 334.0 |
| [`ee886d2`](https://github.com/minmul07/mini-lexical-search/commit/ee886d2) | 0.345 (0.345) | 5 / 50 | 140.275 (140.250) | 58 / 395,706 | 251.0 |
| [`6ff6c97`](https://github.com/minmul07/mini-lexical-search/commit/6ff6c97) | 0.345 (0.352) | 5 / 50 | 141.953 (140.593) | 58 / 395,706 | 251.0 |
| [`97ac584`](https://github.com/minmul07/mini-lexical-search/commit/97ac584) | 0.329 (0.336) | 5 / 50 | 139.207 (139.580) | 58 / 395,706 | 251.0 |
| [`b858128`](https://github.com/minmul07/mini-lexical-search/commit/b858128) | 0.334 (0.334) | 5 / 50 | 137.830 (139.420) | 58 / 395,706 | 250.9 |
| [`ecdd54e`](https://github.com/minmul07/mini-lexical-search/commit/ecdd54e) | 0.344 (0.338) | 5 / 50 | 140.430 (140.367) | 58 / 395,706 | 251.0 |
| [`2ecc351`](https://github.com/minmul07/mini-lexical-search/commit/2ecc351) | 0.338 (0.349) | 5 / 50 | 140.785 (142.643) | 58 / 395,706 | 250.9 |
| [`0b5438d`](https://github.com/minmul07/mini-lexical-search/commit/0b5438d) | 0.336 (0.345) | 5 / 50 | 136.872 (138.983) | 58 / 395,706 | 251.0 |
| [`651da39`](https://github.com/minmul07/mini-lexical-search/commit/651da39) | 0.337 (0.335) | 5 / 50 | 142.211 (143.800) | 58 / 395,706 | 251.1 |
| [`4dce548`](https://github.com/minmul07/mini-lexical-search/commit/4dce548) | 0.322 (0.402) | 5 / 50 | 143.130 (144.338) | 58 / 395,706 | 251.0 |
| [`8078ef5`](https://github.com/minmul07/mini-lexical-search/commit/8078ef5) | 0.264 (0.271) | 5 / 50 | 144.461 (146.621) | 58 / 395,706 | 251.1 |
| [`1ebeae5`](https://github.com/minmul07/mini-lexical-search/commit/1ebeae5) | 0.250 (0.250) | 5 / 50 | 145.152 (144.414) | 58 / 395,706 | 235.8 |

### 희귀 검색어 `quagga`

| 커밋 | 첫 표시 ms | 첫 표시 파일 / 행 | 전체 순회 ms | 전체 파일 / 행 | 최대 RSS MiB |
| --- | ---: | ---: | ---: | ---: | ---: |
| [`cd3d8cb`](https://github.com/minmul07/mini-lexical-search/commit/cd3d8cb) | - | - | 1.493 (1.508) | 2 / 7 | 571.0 |
| [`a0f30c9`](https://github.com/minmul07/mini-lexical-search/commit/a0f30c9) | 1.565 (1.588) | 2 / 7 | 1.565 (1.588) | 2 / 7 | 571.1 |
| [`568e1f5`](https://github.com/minmul07/mini-lexical-search/commit/568e1f5) | 1.511 (1.538) | 2 / 7 | 1.433 (1.452) | 2 / 7 | 571.2 |
| [`59b8511`](https://github.com/minmul07/mini-lexical-search/commit/59b8511) | 1.578 (1.586) | 2 / 7 | 1.526 (1.523) | 2 / 7 | 571.2 |
| [`13824f5`](https://github.com/minmul07/mini-lexical-search/commit/13824f5) | 1.529 (1.531) | 2 / 7 | 1.438 (1.443) | 2 / 7 | 363.1 |
| [`c2ef15e`](https://github.com/minmul07/mini-lexical-search/commit/c2ef15e) | 1.517 (1.639) | 2 / 7 | 1.516 (1.498) | 2 / 7 | 312.7 |
| [`11f8cbc`](https://github.com/minmul07/mini-lexical-search/commit/11f8cbc) | 1.523 (1.525) | 2 / 7 | 1.417 (1.510) | 2 / 7 | 250.9 |
| [`40105ac`](https://github.com/minmul07/mini-lexical-search/commit/40105ac) | 1.528 (1.718) | 2 / 7 | 1.462 (1.647) | 2 / 7 | 250.9 |
| [`ee886d2`](https://github.com/minmul07/mini-lexical-search/commit/ee886d2) | 1.605 (1.596) | 2 / 7 | 1.547 (1.542) | 2 / 7 | 251.0 |
| [`6ff6c97`](https://github.com/minmul07/mini-lexical-search/commit/6ff6c97) | 1.663 (1.677) | 2 / 7 | 1.491 (1.465) | 2 / 7 | 250.9 |
| [`97ac584`](https://github.com/minmul07/mini-lexical-search/commit/97ac584) | 1.605 (1.592) | 2 / 7 | 1.558 (1.763) | 2 / 7 | 250.9 |
| [`b858128`](https://github.com/minmul07/mini-lexical-search/commit/b858128) | 1.562 (1.573) | 2 / 7 | 1.500 (1.508) | 2 / 7 | 250.9 |
| [`ecdd54e`](https://github.com/minmul07/mini-lexical-search/commit/ecdd54e) | 1.561 (1.585) | 2 / 7 | 1.498 (1.492) | 2 / 7 | 251.0 |
| [`2ecc351`](https://github.com/minmul07/mini-lexical-search/commit/2ecc351) | 1.607 (1.655) | 2 / 7 | 1.497 (1.497) | 2 / 7 | 251.0 |
| [`0b5438d`](https://github.com/minmul07/mini-lexical-search/commit/0b5438d) | 1.608 (1.641) | 2 / 7 | 1.483 (1.463) | 2 / 7 | 250.9 |
| [`651da39`](https://github.com/minmul07/mini-lexical-search/commit/651da39) | 1.723 (1.886) | 2 / 7 | 1.486 (1.560) | 2 / 7 | 250.9 |
| [`4dce548`](https://github.com/minmul07/mini-lexical-search/commit/4dce548) | 1.593 (1.599) | 2 / 7 | 1.529 (1.672) | 2 / 7 | 251.0 |
| [`8078ef5`](https://github.com/minmul07/mini-lexical-search/commit/8078ef5) | 1.683 (1.648) | 2 / 7 | 1.563 (1.567) | 2 / 7 | 251.1 |
| [`1ebeae5`](https://github.com/minmul07/mini-lexical-search/commit/1ebeae5) | 1.607 (1.602) | 2 / 7 | 1.476 (1.479) | 2 / 7 | 235.8 |

### 미일치 검색어 `xylophone`

| 커밋 | 첫 표시 ms | 첫 표시 파일 / 행 | 전체 순회 ms | 전체 파일 / 행 | 최대 RSS MiB |
| --- | ---: | ---: | ---: | ---: | ---: |
| [`cd3d8cb`](https://github.com/minmul07/mini-lexical-search/commit/cd3d8cb) | - | - | 0.015 (0.015) | 0 / 0 | 570.9 |
| [`a0f30c9`](https://github.com/minmul07/mini-lexical-search/commit/a0f30c9) | 0.010 (0.010) | 0 / 0 | 0.010 (0.010) | 0 / 0 | 571.3 |
| [`568e1f5`](https://github.com/minmul07/mini-lexical-search/commit/568e1f5) | 0.010 (0.011) | 0 / 0 | 0.003 (0.003) | 0 / 0 | 571.3 |
| [`59b8511`](https://github.com/minmul07/mini-lexical-search/commit/59b8511) | 0.012 (0.012) | 0 / 0 | 0.003 (0.003) | 0 / 0 | 571.2 |
| [`13824f5`](https://github.com/minmul07/mini-lexical-search/commit/13824f5) | 0.009 (0.009) | 0 / 0 | 0.003 (0.003) | 0 / 0 | 363.1 |
| [`c2ef15e`](https://github.com/minmul07/mini-lexical-search/commit/c2ef15e) | 0.009 (0.009) | 0 / 0 | 0.003 (0.003) | 0 / 0 | 312.8 |
| [`11f8cbc`](https://github.com/minmul07/mini-lexical-search/commit/11f8cbc) | 0.009 (0.009) | 0 / 0 | 0.003 (0.003) | 0 / 0 | 250.8 |
| [`40105ac`](https://github.com/minmul07/mini-lexical-search/commit/40105ac) | 0.009 (0.010) | 0 / 0 | 0.002 (0.002) | 0 / 0 | 250.9 |
| [`ee886d2`](https://github.com/minmul07/mini-lexical-search/commit/ee886d2) | 0.011 (0.011) | 0 / 0 | 0.002 (0.002) | 0 / 0 | 251.0 |
| [`6ff6c97`](https://github.com/minmul07/mini-lexical-search/commit/6ff6c97) | 0.012 (0.012) | 0 / 0 | 0.002 (0.002) | 0 / 0 | 251.0 |
| [`97ac584`](https://github.com/minmul07/mini-lexical-search/commit/97ac584) | 0.010 (0.010) | 0 / 0 | 0.002 (0.002) | 0 / 0 | 250.9 |
| [`b858128`](https://github.com/minmul07/mini-lexical-search/commit/b858128) | 0.011 (0.011) | 0 / 0 | 0.003 (0.003) | 0 / 0 | 251.0 |
| [`ecdd54e`](https://github.com/minmul07/mini-lexical-search/commit/ecdd54e) | 0.009 (0.009) | 0 / 0 | 0.002 (0.002) | 0 / 0 | 250.9 |
| [`2ecc351`](https://github.com/minmul07/mini-lexical-search/commit/2ecc351) | 0.008 (0.008) | 0 / 0 | 0.002 (0.002) | 0 / 0 | 250.9 |
| [`0b5438d`](https://github.com/minmul07/mini-lexical-search/commit/0b5438d) | 0.009 (0.009) | 0 / 0 | 0.002 (0.002) | 0 / 0 | 250.9 |
| [`651da39`](https://github.com/minmul07/mini-lexical-search/commit/651da39) | 0.009 (0.009) | 0 / 0 | 0.002 (0.002) | 0 / 0 | 251.0 |
| [`4dce548`](https://github.com/minmul07/mini-lexical-search/commit/4dce548) | 0.032 (0.031) | 0 / 0 | 0.002 (0.002) | 0 / 0 | 251.0 |
| [`8078ef5`](https://github.com/minmul07/mini-lexical-search/commit/8078ef5) | 0.030 (0.031) | 0 / 0 | 0.001 (0.001) | 0 / 0 | 251.0 |
| [`1ebeae5`](https://github.com/minmul07/mini-lexical-search/commit/1ebeae5) | 0.027 (0.028) | 0 / 0 | 0.001 (0.001) | 0 / 0 | 235.8 |

### AND `tax`·`income`

`b858128`까지는 `tax AND income`, `ecdd54e`부터는 `tax & income`으로 실행했다.

| 커밋 | 첫 표시 ms | 첫 표시 파일 / 행 | 전체 순회 ms | 전체 파일 / 행 | 최대 RSS MiB |
| --- | ---: | ---: | ---: | ---: | ---: |
| [`cd3d8cb`](https://github.com/minmul07/mini-lexical-search/commit/cd3d8cb) | - | - | 115.442 (115.683) | 51 / 31,081 | 571.0 |
| [`a0f30c9`](https://github.com/minmul07/mini-lexical-search/commit/a0f30c9) | 125.125 (124.911) | 51 / 31,081 | 125.125 (124.911) | 51 / 31,081 | 571.1 |
| [`568e1f5`](https://github.com/minmul07/mini-lexical-search/commit/568e1f5) | 59.964 (59.716) | 10 / 27,875 | 117.671 (117.089) | 51 / 31,081 | 571.1 |
| [`59b8511`](https://github.com/minmul07/mini-lexical-search/commit/59b8511) | 59.745 (60.526) | 10 / 27,875 | 119.291 (118.096) | 51 / 31,081 | 571.2 |
| [`13824f5`](https://github.com/minmul07/mini-lexical-search/commit/13824f5) | 59.038 (59.181) | 10 / 27,875 | 120.245 (119.511) | 51 / 31,081 | 363.1 |
| [`c2ef15e`](https://github.com/minmul07/mini-lexical-search/commit/c2ef15e) | 60.073 (60.001) | 10 / 27,875 | 123.103 (121.046) | 51 / 31,081 | 312.8 |
| [`11f8cbc`](https://github.com/minmul07/mini-lexical-search/commit/11f8cbc) | 59.084 (59.871) | 10 / 27,875 | 116.782 (116.291) | 51 / 31,081 | 250.9 |
| [`40105ac`](https://github.com/minmul07/mini-lexical-search/commit/40105ac) | 60.410 (60.494) | 10 / 27,875 | 118.821 (117.991) | 51 / 31,081 | 250.9 |
| [`ee886d2`](https://github.com/minmul07/mini-lexical-search/commit/ee886d2) | 2.576 (2.436) | 6 / 59 | 120.249 (119.546) | 51 / 31,081 | 251.0 |
| [`6ff6c97`](https://github.com/minmul07/mini-lexical-search/commit/6ff6c97) | 1.816 (1.874) | 6 / 59 | 117.083 (116.591) | 51 / 31,081 | 250.9 |
| [`97ac584`](https://github.com/minmul07/mini-lexical-search/commit/97ac584) | 1.831 (1.830) | 6 / 59 | 119.411 (119.644) | 51 / 31,081 | 251.0 |
| [`b858128`](https://github.com/minmul07/mini-lexical-search/commit/b858128) | 1.837 (1.830) | 6 / 59 | 118.951 (119.552) | 51 / 31,081 | 251.0 |
| [`ecdd54e`](https://github.com/minmul07/mini-lexical-search/commit/ecdd54e) | 1.834 (1.825) | 6 / 59 | 118.197 (119.754) | 51 / 31,081 | 251.0 |
| [`2ecc351`](https://github.com/minmul07/mini-lexical-search/commit/2ecc351) | 1.797 (1.854) | 6 / 59 | 121.547 (121.563) | 51 / 31,081 | 251.0 |
| [`0b5438d`](https://github.com/minmul07/mini-lexical-search/commit/0b5438d) | 1.892 (1.929) | 6 / 59 | 121.397 (121.404) | 51 / 31,081 | 251.1 |
| [`651da39`](https://github.com/minmul07/mini-lexical-search/commit/651da39) | 1.839 (1.884) | 6 / 59 | 121.182 (120.827) | 51 / 31,081 | 250.9 |
| [`4dce548`](https://github.com/minmul07/mini-lexical-search/commit/4dce548) | 1.780 (2.057) | 6 / 59 | 122.532 (124.977) | 51 / 31,081 | 250.9 |
| [`8078ef5`](https://github.com/minmul07/mini-lexical-search/commit/8078ef5) | 1.838 (1.836) | 6 / 59 | 122.551 (122.263) | 51 / 31,081 | 251.1 |
| [`1ebeae5`](https://github.com/minmul07/mini-lexical-search/commit/1ebeae5) | 1.952 (2.085) | 6 / 59 | 124.084 (124.538) | 51 / 31,081 | 235.8 |

### OR `tax`·`income`

`b858128`까지는 `tax OR income`, `ecdd54e`부터는 `tax income`으로 실행했다.

| 커밋 | 첫 표시 ms | 첫 표시 파일 / 행 | 전체 순회 ms | 전체 파일 / 행 | 최대 RSS MiB |
| --- | ---: | ---: | ---: | ---: | ---: |
| [`cd3d8cb`](https://github.com/minmul07/mini-lexical-search/commit/cd3d8cb) | - | - | 115.884 (119.164) | 56 / 31,105 | 571.0 |
| [`a0f30c9`](https://github.com/minmul07/mini-lexical-search/commit/a0f30c9) | 119.205 (119.712) | 56 / 31,105 | 119.205 (119.712) | 56 / 31,105 | 571.1 |
| [`568e1f5`](https://github.com/minmul07/mini-lexical-search/commit/568e1f5) | 59.580 (59.272) | 10 / 27,875 | 115.097 (115.275) | 56 / 31,105 | 571.3 |
| [`59b8511`](https://github.com/minmul07/mini-lexical-search/commit/59b8511) | 60.761 (60.707) | 10 / 27,875 | 118.076 (117.786) | 56 / 31,105 | 571.2 |
| [`13824f5`](https://github.com/minmul07/mini-lexical-search/commit/13824f5) | 59.846 (59.930) | 10 / 27,875 | 117.868 (118.015) | 56 / 31,105 | 363.1 |
| [`c2ef15e`](https://github.com/minmul07/mini-lexical-search/commit/c2ef15e) | 59.814 (60.841) | 10 / 27,875 | 118.596 (119.542) | 56 / 31,105 | 312.8 |
| [`11f8cbc`](https://github.com/minmul07/mini-lexical-search/commit/11f8cbc) | 59.144 (59.310) | 10 / 27,875 | 117.052 (117.310) | 56 / 31,105 | 250.9 |
| [`40105ac`](https://github.com/minmul07/mini-lexical-search/commit/40105ac) | 59.492 (61.247) | 10 / 27,875 | 117.399 (120.791) | 56 / 31,105 | 250.9 |
| [`ee886d2`](https://github.com/minmul07/mini-lexical-search/commit/ee886d2) | 0.938 (0.940) | 6 / 50 | 119.105 (118.743) | 56 / 31,105 | 251.0 |
| [`6ff6c97`](https://github.com/minmul07/mini-lexical-search/commit/6ff6c97) | 0.937 (0.966) | 6 / 50 | 122.049 (121.668) | 56 / 31,105 | 251.0 |
| [`97ac584`](https://github.com/minmul07/mini-lexical-search/commit/97ac584) | 0.927 (0.930) | 6 / 50 | 119.226 (118.471) | 56 / 31,105 | 250.9 |
| [`b858128`](https://github.com/minmul07/mini-lexical-search/commit/b858128) | 0.917 (0.913) | 6 / 50 | 120.319 (120.647) | 56 / 31,105 | 250.9 |
| [`ecdd54e`](https://github.com/minmul07/mini-lexical-search/commit/ecdd54e) | 0.926 (0.921) | 6 / 50 | 122.061 (122.024) | 56 / 31,105 | 251.0 |
| [`2ecc351`](https://github.com/minmul07/mini-lexical-search/commit/2ecc351) | 0.917 (0.924) | 6 / 50 | 120.963 (121.786) | 56 / 31,105 | 250.9 |
| [`0b5438d`](https://github.com/minmul07/mini-lexical-search/commit/0b5438d) | 0.966 (0.971) | 6 / 50 | 123.200 (121.696) | 56 / 31,105 | 251.0 |
| [`651da39`](https://github.com/minmul07/mini-lexical-search/commit/651da39) | 0.909 (0.925) | 6 / 50 | 120.861 (121.442) | 56 / 31,105 | 251.1 |
| [`4dce548`](https://github.com/minmul07/mini-lexical-search/commit/4dce548) | 1.039 (1.012) | 6 / 50 | 124.656 (127.477) | 56 / 31,105 | 251.0 |
| [`8078ef5`](https://github.com/minmul07/mini-lexical-search/commit/8078ef5) | 0.869 (0.879) | 6 / 50 | 119.991 (119.812) | 56 / 31,105 | 251.0 |
| [`1ebeae5`](https://github.com/minmul07/mini-lexical-search/commit/1ebeae5) | 0.836 (0.867) | 6 / 50 | 123.282 (123.182) | 56 / 31,105 | 235.8 |

### 검색 결과 해석

- **같은 작업량에서 느려졌다가 돌아온 항목.** `section` 전체 순회는 `a0f30c9`~`40105ac`에서 165.0~183.7 ms로 `cd3d8cb`(147.3 ms)보다 느리다.
  `ee886d2` 이후는 136.9~145.2 ms로 돌아왔다. [7회 재측정](#7회-재측정)에서도 `a0f30c9`~`40105ac`의 범위가 `cd3d8cb`와 겹치지 않았다.
  `a0f30c9`부터 `SearchApplication::search`가 모든 행을 결과 객체에 담아 반환하고, `ee886d2`부터는 콜백으로 넘긴다.
  `cd3d8cb` 하네스는 파일별로 행을 읽고 바로 버린다. 결과를 쌓는 비용이 차이의 원인으로 보이며 프로파일로 확인하지는 않았다.
  이 시기의 `c2ef15e`~`40105ac`는 `section` 전체 순회의 행을 메모리에 담아 최대 RSS가 334.0 MiB까지 늘어난다.
- **결과 범위가 달라 별도로 해석할 항목.** 첫 표시 시간은 `cd3d8cb`·`a0f30c9`는 전체 결과, `568e1f5`~`40105ac`는 Top-10 문서의 모든 행, `ee886d2` 이후는 첫 페이지다.
  사용자가 처음 결과를 보기까지의 시간은 `section`에서 165.4 ms, 98.1~106.9 ms, 0.33~0.35 ms 순으로 줄었지만 같은 작업량의 비교가 아니다.
- **측정 가능한 차이가 없는 항목.** 희귀어 검색은 모든 버전에서 1.4~1.8 ms다. 미일치는 `651da39`까지 0.02 ms 미만이다.
  AND·OR 전체 순회는 115.1~125.1 ms이며 실행 간 범위가 겹친다.
- **성능 수정 후 미일치 첫 표시.** `4dce548` 이후 미일치 첫 표시가 0.009 ms에서 0.027~0.032 ms가 됐다.
  세션의 첫 검색이 전체 문서의 트리 순서를 한 번 계산하기 때문이다. 같은 프로세스의 두 번째 검색부터는 0.001 ms 미만이다([성능 수정 전후](#성능-수정-전후)).
- **AND·OR 문법 전환.** `b858128`과 `ecdd54e`는 AND·OR 모두 같은 파일·행 집합을 반환했다.
  첫 표시는 AND 1.837 ms와 1.834 ms, OR 0.917 ms와 0.926 ms로 차이가 없다. 7회 재측정에서도 AND 1.870 ms와 1.854 ms로 같았다.
- 검색 최대 RSS는 스냅샷 로드가 결정한다. JSON 시기 약 571 MiB, v1 363 MiB, v3 이후 약 251 MiB, `1ebeae5` 235.8 MiB다.
  `c2ef15e`~`40105ac`의 `section`은 전체 순회가 모든 행을 메모리에 담아 334.0 MiB까지 늘었다.

## TF Heap Top-K와 전체 정렬

같은 후보 목록에서 출시된 Heap Top-K 선택과 같은 비교 함수의 `std::sort` 후 10개 선택을 비교했다.
1회 선택 시간이 1 µs 미만이라 프로세스 안에서 50만 회 이상 반복한 호출당 평균이다.

| 커밋 | 질의 | 후보 | Heap Top-K µs | 전체 정렬 µs | 같은 순서 |
| --- | --- | ---: | ---: | ---: | --- |
| [`568e1f5`](https://github.com/minmul07/mini-lexical-search/commit/568e1f5) | common | 58 | 0.357 (0.357) | 0.398 (0.396) | 예 |
| [`568e1f5`](https://github.com/minmul07/mini-lexical-search/commit/568e1f5) | or | 56 | 0.353 (0.354) | 0.401 (0.400) | 예 |
| [`59b8511`](https://github.com/minmul07/mini-lexical-search/commit/59b8511) | common | 58 | 0.359 (0.358) | 0.399 (0.398) | 예 |
| [`59b8511`](https://github.com/minmul07/mini-lexical-search/commit/59b8511) | or | 56 | 0.359 (0.359) | 0.409 (0.410) | 예 |
| [`13824f5`](https://github.com/minmul07/mini-lexical-search/commit/13824f5) | common | 58 | 0.370 (0.369) | 0.404 (0.405) | 예 |
| [`13824f5`](https://github.com/minmul07/mini-lexical-search/commit/13824f5) | or | 56 | 0.352 (0.358) | 0.406 (0.416) | 예 |
| [`c2ef15e`](https://github.com/minmul07/mini-lexical-search/commit/c2ef15e) | common | 58 | 0.362 (0.363) | 0.403 (0.406) | 예 |
| [`c2ef15e`](https://github.com/minmul07/mini-lexical-search/commit/c2ef15e) | or | 56 | 0.343 (0.344) | 0.406 (0.406) | 예 |
| [`11f8cbc`](https://github.com/minmul07/mini-lexical-search/commit/11f8cbc) | common | 58 | 0.368 (0.370) | 0.407 (0.407) | 예 |
| [`11f8cbc`](https://github.com/minmul07/mini-lexical-search/commit/11f8cbc) | or | 56 | 0.351 (0.351) | 0.409 (0.411) | 예 |
| [`40105ac`](https://github.com/minmul07/mini-lexical-search/commit/40105ac) | common | 58 | 0.366 (0.367) | 0.391 (0.395) | 예 |
| [`40105ac`](https://github.com/minmul07/mini-lexical-search/commit/40105ac) | or | 56 | 0.352 (0.352) | 0.409 (0.408) | 예 |

- 두 방법의 결과 순서는 모든 경우에 같았다.
- Heap Top-K가 약 0.03~0.06 µs 빠르지만 후보가 문서 수(최대 58개)라 첫 표시 시간 약 98~107 ms에 비해 무시할 수 있다.
  후보 수는 일치 문서 수와 같다. 후보 수에 따른 차이는 [문서 수에 따른 변화](#문서-수에-따른-변화)에 있다.

## 재인덱싱

코퍼스 복사본을 인덱싱한 기준 스냅샷에서 시작해 변경을 적용하고 `SearchApplication::index`를 1회 실행했다.
각 실행 후 내용과 수정 시각을 복원했다. 수정할 파일은 `usc01.md`이고 추가 파일은 그 복사본이다.

| 시나리오 | 변경 |
| --- | --- |
| unchanged | 변경 없음 |
| touch-all | 58개 파일의 수정 시각만 변경 |
| modify-one | `usc01.md` 끝에 한 줄 추가 |
| add-one | `usc01.md`를 `added.md`로 복사 |
| remove-one | `usc01.md` 삭제 |

| 시나리오 | 2ecc351 ms | 0b5438d ms | 1ebeae5 ms | 1ebeae5 범위 | 저장 (2ecc351 / 0b5438d / 1ebeae5) | 1ebeae5 최대 RSS MiB |
| --- | ---: | ---: | ---: | ---: | --- | ---: |
| unchanged | 856.1 (854.8) | 0.3 (0.3) | 0.2 (0.2) | 0.2~0.2 | 0 / 0 / 0 | 235.8 |
| touch-all | 867.6 (866.0) | 1,235.4 (1,239.1) | 1,228.5 (1,226.0) | 1,213.5~1,235.9 | 0 / 1 / 1 | 235.8 |
| modify-one | 1,256.7 (1,264.1) | 537.3 (693.0) | 385.7 (387.4) | 374.2~402.2 | 1 / 1 / 1 | 235.7 |
| add-one | 1,239.1 (1,237.9) | 391.7 (388.7) | 371.0 (485.8) | 369.7~716.7 | 1 / 1 / 1 | 235.8 |
| remove-one | 1,223.4 (1,343.1) | 364.3 (637.1) | 361.5 (360.9) | 359.3~362.0 | 1 / 1 / 1 | 235.8 |

- `2ecc351`은 매번 58개 파일을 모두 해시하므로 메타데이터 단계가 시나리오와 관계없이 854~877 ms다.
  `0b5438d` 이후는 크기와 수정 시각이 같은 파일의 해시를 재사용해 이 단계가 0.2~0.6 ms다.
- touch-all에서는 `0b5438d`가 모든 파일을 다시 해시(885 ms)한 뒤 새 수정 시각을 저장해 `2ecc351`보다 368 ms 느리다.
  `2ecc351`은 해시가 같으면 스냅샷을 저장하지 않는다.
- 파일 1개 변경은 토큰화와 스냅샷 저장이 대부분이다. `0b5438d`의 modify-one·remove-one은 같은 작업에서 354~1,193 ms로 퍼져 있고,
  `1ebeae5`의 add-one도 한 번 717 ms였다. 메타데이터·토큰화 단계는 안정적이었으므로 편차는 저장 단계의 파일 쓰기에서 생긴 것으로 추정한다.
- `1ebeae5`의 토큰화 단계는 modify-one 22.0 ms에서 34.1 ms, add-one 17.9 ms에서 23.0 ms로 늘었다.
  새 `merge`는 기존 용어의 목록에 문서를 더할 때 그 용어의 행 번호 배열 전체를 새 배열로 복사한다. 늘어난 시간은 이 복사로 추정하며 프로파일로 확인하지는 않았다.
  저장 시간이 더 커서 재인덱싱 전체 시간은 줄거나 같다. 최대 RSS는 251.0 MiB에서 235.8 MiB가 됐다.

## 파일 뷰어

코퍼스에서 가장 긴 `usc42.md`(891,502줄)를 120×40 화면으로 열고 PgDn·PgUp을 각각 200회 입력했다.
실제 `tui::run()`의 뷰어 상태는 지역 변수라 직접 구동할 수 없다. 대신 공개된 `ViewerView`를 구동하고 `tui.cpp`의 뷰어 레이아웃과 렌더 트리를 off-screen 화면에 렌더링했다.
열기는 파일 읽기·뷰어 초기화·첫 화면 렌더링, PgDn·PgUp은 입력 처리와 다시 렌더링한 시간의 입력당 평균이다.

| 커밋 | 열기 ms | PgDn ms | PgUp ms | 최대 RSS MiB |
| --- | ---: | ---: | ---: | ---: |
| [`6ff6c97`](https://github.com/minmul07/mini-lexical-search/commit/6ff6c97) | 4,208.6 (4,202.9) | 0.131 (0.131) | 0.130 (0.128) | 280.9 |
| [`97ac584`](https://github.com/minmul07/mini-lexical-search/commit/97ac584) | 60.6 (59.9) | 0.155 (0.154) | 0.154 (0.155) | 90.5 |

- 두 커밋 모두 200회 입력 후 같은 위치(5,964행, 1행)에 도달했다.
- 지연 계산으로 열기가 4.21초에서 61 ms로 줄었다. 이전에는 열 때 모든 줄의 표시 행을 미리 계산했다.
- PgDn은 0.130~0.131 ms에서 0.150~0.156 ms로 느려졌고 범위가 겹치지 않는다.
  입력마다 화면 높이만큼 줄을 다시 계산하기 때문으로 추정하며 프로파일러로 확인하지는 않았다.

## Naive Search 비교

Naive Search는 매번 문서 디렉터리를 다시 훑고 모든 파일을 현재 토크나이저로 처리한다. 질의는 `parseQuery`로 해석한다.
AND는 모든 키워드를 포함한 문서에서 어느 키워드든 포함한 행을 반환하며 인덱스 검색과 같은 규칙이다.
두 방법의 상대 경로·원본 줄 번호 집합과 행 텍스트를 비교한 뒤 시간을 쟀다. 성능 수정 후 커밋 `1ebeae5`로 측정했다.

| 질의 | 결과 파일 / 행 | 인덱스 로드 ms | 인덱스 전체 순회 ms | Naive ms | 동일 결과 |
| --- | ---: | ---: | ---: | ---: | --- |
| common | 58 / 395,706 | 385.1 (388.8) | 143.162 (143.511) | 2,036.2 (2,041.9) | 예 |
| rare | 2 / 7 | 388.6 (390.1) | 1.612 (1.608) | 2,032.1 (2,033.8) | 예 |
| nomatch | 0 / 0 | 389.1 (395.6) | 0.026 (0.026) | 2,011.9 (2,007.9) | 예 |
| and | 51 / 31,081 | 383.9 (383.8) | 120.116 (119.340) | 2,176.9 (2,179.9) | 예 |
| or | 56 / 31,105 | 384.4 (385.4) | 122.245 (122.339) | 2,175.9 (2,185.9) | 예 |

- Naive Search 시간은 질의와 관계없이 2.0~2.2초다. 337 MB 전체를 읽고 토큰화하는 작업이 대부분이다.
- 인덱스 전체 순회는 일치하는 파일의 원문만 읽으므로 결과 행 수에 비례한다. 미일치 질의는 파일을 읽지 않는다.
- 인덱스 로드는 세션 시작 시 한 번만 필요하다. 로드를 포함해도 `section`이 528 ms로 Naive Search보다 약 3.9배 빠르다.

## 7회 재측정

3회로 판단하지 못한 항목을 issue 기준으로 다시 측정했다. 기본 단계의 스냅샷으로 워밍업 1회 후 7회 실행했다.
`section` 전체 순회의 느려진 구간, AND·OR 문법 전환 전후, 성능 수정 전후의 첫 표시가 대상이다.

| 커밋 | 질의 | 첫 표시 ms | 첫 표시 범위 | 전체 순회 ms | 전체 순회 범위 |
| --- | --- | ---: | ---: | ---: | ---: |
| [`cd3d8cb`](https://github.com/minmul07/mini-lexical-search/commit/cd3d8cb) | `section` | - | - | 146.6 (149.0) | 142.8~160.5 |
| [`a0f30c9`](https://github.com/minmul07/mini-lexical-search/commit/a0f30c9) | `section` | 167.493 (169.408) | 163.398~183.476 | 167.5 (169.4) | 163.4~183.5 |
| [`568e1f5`](https://github.com/minmul07/mini-lexical-search/commit/568e1f5) | `section` | 99.503 (100.077) | 98.333~103.320 | 166.3 (168.0) | 162.8~178.5 |
| [`13824f5`](https://github.com/minmul07/mini-lexical-search/commit/13824f5) | `section` | 99.672 (102.057) | 98.006~112.854 | 165.5 (166.2) | 163.3~169.8 |
| [`40105ac`](https://github.com/minmul07/mini-lexical-search/commit/40105ac) | `section` | 100.524 (101.582) | 97.115~107.987 | 168.5 (173.2) | 165.0~186.8 |
| [`ee886d2`](https://github.com/minmul07/mini-lexical-search/commit/ee886d2) | `section` | 0.357 (0.364) | 0.334~0.408 | 141.2 (144.1) | 139.7~157.2 |
| [`651da39`](https://github.com/minmul07/mini-lexical-search/commit/651da39) | `section` | 0.337 (0.337) | 0.329~0.346 | 145.0 (144.1) | 134.1~158.6 |
| [`1ebeae5`](https://github.com/minmul07/mini-lexical-search/commit/1ebeae5) | `section` | 0.244 (0.253) | 0.230~0.333 | 144.1 (144.8) | 139.9~150.9 |
| [`ee886d2`](https://github.com/minmul07/mini-lexical-search/commit/ee886d2) | `tax AND income` | 1.881 (1.896) | 1.825~2.033 | 123.2 (121.8) | 117.7~125.6 |
| [`ee886d2`](https://github.com/minmul07/mini-lexical-search/commit/ee886d2) | `tax OR income` | 0.940 (0.958) | 0.912~1.086 | 121.0 (122.2) | 119.6~126.7 |
| [`b858128`](https://github.com/minmul07/mini-lexical-search/commit/b858128) | `tax AND income` | 1.870 (1.903) | 1.814~2.147 | 120.4 (121.1) | 118.8~124.5 |
| [`b858128`](https://github.com/minmul07/mini-lexical-search/commit/b858128) | `tax OR income` | 0.928 (0.958) | 0.871~1.225 | 121.8 (122.1) | 115.4~132.9 |
| [`ecdd54e`](https://github.com/minmul07/mini-lexical-search/commit/ecdd54e) | `tax & income` | 1.854 (1.871) | 1.792~1.986 | 119.5 (121.1) | 117.7~125.0 |
| [`ecdd54e`](https://github.com/minmul07/mini-lexical-search/commit/ecdd54e) | `tax income` | 0.930 (1.021) | 0.895~1.519 | 122.7 (124.1) | 119.4~132.7 |
| [`651da39`](https://github.com/minmul07/mini-lexical-search/commit/651da39) | `tax & income` | 1.827 (1.852) | 1.806~1.939 | 119.9 (120.9) | 117.3~125.6 |
| [`651da39`](https://github.com/minmul07/mini-lexical-search/commit/651da39) | `tax income` | 0.915 (1.006) | 0.895~1.506 | 122.3 (123.6) | 120.6~128.4 |
| [`1ebeae5`](https://github.com/minmul07/mini-lexical-search/commit/1ebeae5) | `tax & income` | 1.763 (1.797) | 1.713~1.983 | 121.9 (122.4) | 118.9~126.5 |
| [`1ebeae5`](https://github.com/minmul07/mini-lexical-search/commit/1ebeae5) | `tax income` | 0.830 (0.926) | 0.821~1.510 | 122.3 (122.5) | 119.8~126.0 |

- `cd3d8cb`의 `section` 전체 순회 범위는 142.8~160.5 ms, `a0f30c9`~`40105ac`는 162.8~186.8 ms로 겹치지 않는다.
  `ee886d2`, `651da39`, `1ebeae5`는 134.1~158.6 ms로 `cd3d8cb`와 겹친다. 3회 측정의 결론과 같다.
- AND·OR 첫 표시와 전체 순회는 `ee886d2`~`651da39` 네 커밋의 범위가 모두 겹친다. 문법 전환은 검색 시간을 바꾸지 않았다.
- `section` 첫 표시는 `651da39` 0.337 ms(0.329~0.346)에서 `1ebeae5` 0.244 ms(0.230~0.333)로 줄었다. 범위가 조금 겹치지만 7회 중앙값의 차이는 약 0.09 ms다.
  AND·OR 첫 표시는 `1ebeae5`가 1.763 ms와 0.830 ms로 수정 전과 범위가 겹친다.

## 문서 수에 따른 변화

원본 58개 파일을 순서대로 이어 붙인 뒤 `split -n l/N`으로 줄을 자르지 않고 N개 파일로 나눴다.
나눈 파일을 다시 이으면 원본과 같다(`cmp`로 확인). 총 337,235,721바이트와 5,567,000줄은 같고 파일 수만 다르다.
성능 수정 전 `651da39`와 수정 후 `1ebeae5`로 인덱싱·로드·검색을, `1ebeae5`로 Naive Search를, `40105ac`로 Top-K와 전체 정렬을 측정했다.
3회 실행하며 회차마다 네 코퍼스를 번갈아 측정했다. 이 절의 표 안에서만 비교한다.

### 인덱싱·로드

| 파일 수 | 커밋 | Posting | 인덱싱 ms | 재저장 ms | 스냅샷 bytes | 인덱싱 최대 RSS MiB | 로드 ms | 검색 프로세스 최대 RSS MiB |
| ---: | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 58 | `651da39` | 628,882 | 6,485 (6,528) | 364 (368) | 54,244,090 | 448.7 | 372 (374) | 250.9 |
| 58 | `1ebeae5` | 628,882 | 6,003 (6,016) | 362 (365) | 54,244,090 | 226.3 | 382 (382) | 235.7 |
| 100 | `651da39` | 1,065,747 | 6,743 (6,759) | 379 (380) | 55,480,812 | 507.3 | 391 (392) | 273.9 |
| 100 | `1ebeae5` | 1,065,747 | 6,064 (6,022) | 381 (378) | 55,480,812 | 232.8 | 396 (397) | 241.9 |
| 1,000 | `651da39` | 3,360,368 | 8,931 (8,705) | 441 (437) | 61,718,038 | 764.3 | 522 (519) | 398.3 |
| 1,000 | `1ebeae5` | 3,360,368 | 6,425 (6,482) | 414 (429) | 61,718,038 | 265.3 | 481 (481) | 274.6 |
| 10,000 | `651da39` | 9,002,799 | 11,778 (11,807) | 572 (575) | 78,231,321 | 1,374.3 | 806 (818) | 719.7 |
| 10,000 | `1ebeae5` | 9,002,799 | 7,176 (7,166) | 528 (526) | 78,231,321 | 350.7 | 711 (723) | 359.9 |

- 행 번호는 모든 경우 40,775,529개로 같지만 Posting은 628,882개에서 9,002,799개로 14배가 된다. 용어가 여러 파일에 나뉘어 등장하기 때문이다.
- `651da39`의 인덱싱 최대 RSS는 늘어난 Posting 1개당 약 116바이트씩 늘었다. Posting마다 행 번호 벡터를 따로 할당하는 비용이다.
  `1ebeae5`는 행 번호를 용어별 연속 배열에 저장해 Posting 1개당 약 16바이트로 줄었다. 고정 크기 항목 12바이트와 배열 여유 공간이다(추정).
- 인덱싱은 `651da39`가 6.5~11.8초, `1ebeae5`가 6.0~7.2초다. 로드는 파일 1,000개 이상에서 `1ebeae5`가 빠르고 58·100개에서는 1~3% 느리다.

### 검색

| 질의 | 파일 수 | 일치 파일 / 행 | 첫 페이지 ms 수정 전 | 첫 페이지 ms 수정 후 | 전체 순회 ms 수정 전 | 전체 순회 ms 수정 후 | Naive ms | 동일 결과 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| `section` | 58 | 58 / 395,706 | 0.327 (0.326) | 0.225 (0.229) | 144.028 (148.804) | 145.052 (145.678) | 2,096 (2,094) | 예 |
| `section` | 100 | 100 / 395,706 | 0.437 (0.438) | 0.181 (0.177) | 142.813 (142.050) | 143.835 (142.926) | 2,093 (2,089) | 예 |
| `section` | 1,000 | 1,000 / 395,706 | 5.218 (5.202) | 0.805 (0.850) | 161.188 (156.008) | 144.902 (145.107) | 2,208 (2,199) | 예 |
| `section` | 10,000 | 9,933 / 395,706 | 75.863 (75.967) | 8.023 (8.167) | 253.177 (251.044) | 163.445 (174.310) | 2,224 (2,231) | 예 |
| `quagga` | 58 | 2 / 7 | 1.615 (1.651) | 1.607 (1.603) | 1.593 (1.604) | 1.507 (1.501) | 2,071 (2,062) | 예 |
| `quagga` | 100 | 3 / 7 | 2.260 (2.301) | 2.257 (2.392) | 2.264 (2.232) | 2.159 (2.248) | 2,042 (2,061) | 예 |
| `quagga` | 1,000 | 3 / 7 | 0.334 (0.330) | 0.615 (0.698) | 0.274 (0.276) | 0.233 (0.256) | 2,134 (2,121) | 예 |
| `quagga` | 10,000 | 3 / 7 | 0.354 (0.353) | 3.616 (3.589) | 0.327 (0.320) | 0.023 (0.023) | 2,125 (2,142) | 예 |
| `xylophone` | 58 | 0 / 0 | 0.009 (0.009) | 0.026 (0.026) | 0.002 (0.002) | 0.001 (0.001) | 2,032 (2,029) | 예 |
| `xylophone` | 100 | 0 / 0 | 0.011 (0.011) | 0.044 (0.044) | 0.003 (0.003) | 0.001 (0.001) | 2,059 (2,074) | 예 |
| `xylophone` | 1,000 | 0 / 0 | 0.034 (0.034) | 0.349 (0.350) | 0.027 (0.028) | 0.001 (0.001) | 2,096 (2,094) | 예 |
| `xylophone` | 10,000 | 0 / 0 | 0.274 (0.280) | 3.641 (3.651) | 0.237 (0.245) | 0.002 (0.002) | 2,117 (2,145) | 예 |
| `tax & income` | 58 | 51 / 31,081 | 1.867 (1.852) | 1.788 (1.768) | 120.080 (120.305) | 119.934 (120.235) | 2,201 (2,189) | 예 |
| `tax & income` | 100 | 100 / 31,105 | 1.765 (1.768) | 1.510 (1.511) | 114.300 (114.120) | 113.345 (114.155) | 2,202 (2,214) | 예 |
| `tax & income` | 1,000 | 568 / 29,402 | 3.214 (3.369) | 1.328 (1.392) | 69.374 (69.394) | 62.864 (63.324) | 2,260 (2,268) | 예 |
| `tax & income` | 10,000 | 1,396 / 21,670 | 8.265 (8.271) | 4.579 (4.626) | 27.731 (27.933) | 19.571 (19.843) | 2,357 (2,375) | 예 |
| `tax income` | 58 | 56 / 31,105 | 0.904 (0.913) | 0.834 (0.845) | 121.600 (121.652) | 119.390 (119.842) | 2,180 (2,178) | 예 |
| `tax income` | 100 | 100 / 31,105 | 1.826 (1.815) | 1.496 (1.539) | 115.326 (116.536) | 113.246 (113.586) | 2,229 (2,258) | 예 |
| `tax income` | 1,000 | 869 / 31,105 | 4.903 (5.183) | 1.368 (1.367) | 89.074 (91.327) | 86.275 (86.982) | 2,389 (2,355) | 예 |
| `tax income` | 10,000 | 3,827 / 31,105 | 24.515 (24.744) | 5.741 (5.704) | 68.428 (70.428) | 45.314 (46.746) | 2,327 (2,364) | 예 |

- **수정 전 첫 페이지는 일치 파일 수에 비례했다.** `section`은 일치 파일 58·100·1,000·9,933개에서 0.327·0.437·5.218·75.863 ms다.
  첫 페이지는 매번 5개 파일 50행이지만 `startSearch`가 일치 파일 전체를 `treeLess`로 정렬했다. `treeLess`는 비교할 때마다 `std::filesystem::path` 두 개를 만든다.
  `4dce548` 이후는 스냅샷마다 문서별 트리 순서를 한 번 계산하고 일치 파일을 그 순서 번호로 정렬해 0.225·0.181·0.805·8.023 ms가 됐다.
- **수정 후 첫 검색의 고정 비용.** 미일치·희귀어 첫 페이지는 파일 10,000개에서 약 0.3 ms에서 약 3.6 ms로 늘었다.
  세션의 첫 검색이 전체 문서 10,000개의 트리 순서를 계산하기 때문이다. 같은 프로세스에서 `xylophone`을 3회 검색하면
  `651da39`는 0.267·0.257·0.260 ms, `1ebeae5`는 3.558·0.002·0.0004 ms였다. 수정 전에는 검색마다 전체 문서 ID 표를 다시 만들었다.
  전체 순회는 첫 페이지 다음에 실행하므로 이 비용이 없다.
- 전체 순회도 같은 정렬을 포함해 수정 전에는 `section`이 144.0 ms에서 253.2 ms로 늘었다. 수정 후에는 145.1 ms에서 163.4 ms다.
- 희귀어 전체 순회는 파일 100개에서 2.2 ms, 1,000개 이상에서 0.33 ms 이하다. 일치 행까지 원문을 읽으므로 파일이 작을수록 읽는 양이 준다(추정).
- AND는 문서 단위로 판단하므로 파일을 나누면 결과가 바뀐다(51개 파일 31,081행에서 1,396개 파일 21,670행). 파일 수 사이의 AND 시간은 같은 작업량이 아니다.
- Naive Search는 파일 수와 관계없이 2.0~2.4초다. 파일 10,000개에서도 `1ebeae5`의 인덱스 로드 711 ms와 `section` 전체 순회 163.4 ms의 합이 Naive Search보다 짧다.

### Top-K와 전체 정렬

| 질의 | 파일 수 | 후보 | Heap Top-K µs | 전체 정렬 µs | 같은 순서 |
| --- | ---: | ---: | ---: | ---: | --- |
| `section` | 58 | 58 | 0.407 (0.405) | 0.404 (0.404) | 예 |
| `section` | 100 | 100 | 0.473 (0.475) | 0.843 (0.852) | 예 |
| `section` | 1,000 | 1,000 | 3.561 (3.581) | 12.759 (12.869) | 예 |
| `section` | 10,000 | 9,933 | 35.890 (35.779) | 606.879 (616.354) | 예 |
| `tax OR income` | 58 | 56 | 0.344 (0.348) | 0.406 (0.409) | 예 |
| `tax OR income` | 100 | 100 | 0.485 (0.488) | 0.816 (0.817) | 예 |
| `tax OR income` | 1,000 | 869 | 3.129 (3.223) | 11.019 (11.548) | 예 |
| `tax OR income` | 10,000 | 3,827 | 15.338 (15.319) | 174.384 (175.337) | 예 |

- 두 방법의 결과 순서는 모든 경우에 같았다.
- 후보 58개에서는 차이가 없고, 1,000개에서 Heap Top-K가 약 3.6배, 9,933개에서 약 17배 빠르다.
- 후보 9,933개의 전체 정렬 0.61 ms는 같은 실행의 질의 처리 시간 0.69 ms와 비슷한 크기다.

## 성능 수정 전후

측정에서 찾은 비효율 3건을 고친 커밋이다. 각 커밋의 효과는 위 표의 같은 회차 교차 측정값이다.

| 커밋 | 변경 | 측정된 효과 |
| --- | --- | --- |
| [`4dce548`](https://github.com/minmul07/mini-lexical-search/commit/4dce548) | 검색 결과의 트리 순서를 비교마다 경로를 만드는 `treeLess` 대신 스냅샷마다 한 번 계산한 순서 번호로 정렬 | 파일 1,000·10,000개의 `section` 첫 페이지 5.2·75.9 ms → 0.8·8.0 ms |
| [`8078ef5`](https://github.com/minmul07/mini-lexical-search/commit/8078ef5) | 검색마다 만들던 전체 문서 ID 표를 스냅샷당 한 번 생성 | 파일 10,000개에서 두 번째 검색부터 미일치 0.26 ms → 0.002 ms, 희귀어 전체 순회 0.33 ms → 0.023 ms |
| [`1ebeae5`](https://github.com/minmul07/mini-lexical-search/commit/1ebeae5) | Posting마다 따로 두던 행 번호 벡터를 용어별 연속 배열로 바꾸고 인덱싱 중 역색인 전체 복사를 제거 | 인덱싱 최대 RSS 448.6 → 226.1 MiB, 인덱싱 6,486 → 6,017 ms. 파일 10,000개에서 1,374.3 → 350.7 MiB, 11,778 → 7,176 ms |

- **검증.** 수정 후 커밋도 저장 후 다시 로드한 Posting이 같았고 스냅샷 바이트가 수정 전과 같다.
  Naive Search와 5개 질의 모두 같은 결과를 반환했고, 파일 100·1,000·10,000개 코퍼스에서도 같았다.
- **로드가 약간 느려졌다.** 58개 파일 로드는 기본 측정에서 388 ms(360~392)에서 401 ms(401~421)로 범위가 겹치지 않는다.
  문서 수 측정에서는 372 ms에서 382 ms로 범위가 겹친다. 용어마다 행 번호를 한 번 더 복사해 최종 배열에 넣는 비용으로 추정한다.
  파일 1,000개 이상에서는 Posting마다 벡터를 할당하지 않아 로드가 빨라진다(10,000개 806 → 711 ms).
- **첫 검색의 고정 비용.** `4dce548` 이후 세션의 첫 검색은 전체 문서의 트리 순서를 계산한다. 58개 파일에서 약 0.02 ms, 10,000개에서 약 3.6 ms다.
  인덱싱·재인덱싱 뒤에도 다시 계산한다. 이후 검색은 매칭 파일만 정렬한다.
- **증분 병합이 느려졌다.** 재인덱싱 토큰화 단계가 modify-one에서 22.0 ms에서 34.1 ms가 됐다. 재인덱싱 전체 시간은 줄거나 같다.

## 해석상의 한계

- 측정은 WSL2와 따뜻한 파일 캐시에서 3회 실행한 값이다. 하드웨어·파일시스템·캐시 상태가 다르면 절대값이 달라진다.
- WSL2의 호스트는 노트북이며 충전 중·유휴 상태·균형 전원 모드에서 측정했다. 온도와 시스템 자원 사용량은 충분히 제어하지 못했다.
- 검색 시간은 원문을 출력하지 않으므로 실제 CLI·TUI 출력 시간은 포함하지 않는다.
- 하네스가 각 버전의 공개 API를 직접 호출한다. CLI의 로그 기록·진행 표시는 일부 버전에서 측정에 포함되지 않는다.
- 문서 수에 따른 변화([PRD 16장](PRD.md#16-검색-방식-비교))는 같은 텍스트를 나눠서 측정했다. 실제로 작은 문서가 많은 코퍼스는 용어 분포가 다를 수 있다.
- 콜드 캐시 조건의 검색과 인덱싱은 측정하지 않았다.