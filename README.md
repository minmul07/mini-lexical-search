# Mini Lexical Search

로컬 문서(.txt / .md)를 위한 **Line-aware Inverted Index** 기반 전문 검색 엔진.

매 검색마다 모든 파일을 읽는 대신, 문서를 인덱싱하여 토큰의 **등장 횟수(TF)** 와 **출처 줄 번호** 를 저장한다. 검색은 Index로 일치 문서를 찾고, 디렉터리 우선·이름순으로 파일을 묶어 매칭 줄을 보여 준다.

## 핵심 아이디어

```text
Documents → Tokenization → Line-aware Inverted Index
                                    │
Query → Matching Document IDs → Directory/File Order → Matching Lines
```

* **Index**: `term → (doc, termFrequency, lines)`
* **정렬**: 각 디렉터리에서 하위 디렉터리 우선, 이름은 UTF-8 바이트순. 파일 안에서는 1-based 줄 번호순
* **TUI**: 파일마다 처음 최대 10행. 파일 추가 전 누적 행이 50 미만인지 확인하며, 파일별 펼치기는 50행을 넘어도 허용
* **no-TUI**: 일치하는 모든 파일·행을 한 번에 출력

### 검색어 입력

| 입력 | 검색 조건 |
| --- | --- |
| `alpha` | 단일 키워드 |
| `alpha beta` | 공백으로 구분한 OR |
| `alpha & beta` | `&`로 구분한 AND |

검색어는 그대로 입력하고 명령은 `/`로 시작한다. 빈 입력은 무시한다.

### TUI 검색 결과

파일 제목은 인덱싱 루트 기준 상대 경로다.
매칭 행이 1~10개면 실제 건수, 11개 이상이면 `10+`를 표시한다.

- 검색창 마지막 줄에서 ↓로 첫 결과에 진입하고, 첫 결과에서 ↑로 검색창에 돌아간다.
  결과에서는 ↑↓로 행·버튼을 선택하고 휠·PgUp/PgDn으로 스크롤한다.
- 더보기·이전·다음 버튼은 클릭하거나 선택 후 Space·Enter로 실행한다.
  `더보기 · N행 남음`은 다음 최대 10행을 펼친다. 페이지 경계와 펼친 상태는 유지된다.

파일을 읽지 못하면 경고를 표시하고 다른 파일을 계속 처리한다.
실패한 파일은 새 검색에서 재시도한다. 원문이 바뀌면 `/index`를 다시 실행한다.
새 검색·인덱싱·재생성을 시작하면 이전 검색 세션을 지운다.

### TUI 파일 뷰어

매칭 행을 더블클릭하거나 선택 후 Space·Enter로 연다. 한 번 클릭하면 행을 선택한다.
뷰어는 열 때마다 원문을 다시 읽고 읽기 전용으로 표시한다.

- ↑↓·PgUp/PgDn·Home/End·휠로 탐색한다. 줄바꿈을 끄면 ←→·Ctrl+휠로 가로 이동한다.
- `n`·`ㅜ`로 줄번호를, `w`·`ㅈ`으로 자동 줄바꿈을 전환한다. 두 기능은 기본으로 켜져 있다.
- 본문을 드래그한 뒤 우클릭하면 클립보드로 복사한다. OSC 52를 지원하는 터미널이 필요하다.
- Esc·Ctrl+C로 돌아가면 기존 검색 결과 상태가 유지된다.

진입 줄 배치와 복사 알림 등 상세 동작은 [TUI 디자인](docs/TUI_DESIGN.md#파일-뷰어)을 참고한다.

## no-TUI 출력 예시

```text
> 자료구조
searched (1.234 ms)
=============================
[data_structure.md] 2
12: 자료구조는 데이터를 효율적으로 저장하는 방법이다.
40: 배열과 자료구조를 비교하면 다음과 같다.
=============================
```

## 빌드 및 실행

제출 환경에서는 별도 설치·다운로드나 CMake 없이 빌드한다.

```bash
make
./mini_lexical_search start
./mini_lexical_search start --no-tui
```

개발 및 자동 테스트용 CMake 빌드:

```bash
cmake -S . -B build
cmake --build build -j
./build/mini_lexical_search start
./build/mini_lexical_search start --no-tui
```

테스트:

```bash
ctest --test-dir build --output-on-failure
```

자세한 내용은 [개발 환경](docs/DEVELOPMENT.md)을 참고한다.

### 사용 방법

* **TUI** — `start`로 실행하고 검색어나 `/index`, `/help`, `/exit`, `/quit`을 입력한 뒤 Enter를 누른다.
  인덱싱 진행률과 단계별 로그는 홈 검색창에서 확인할 수 있다.
* **no-TUI** — `start --no-tui`로 실행하고 같은 검색어와 명령을 한 줄씩 입력한다.

검색 결과와 뷰어에서 Esc 또는 Ctrl+C로 이전 화면으로 돌아간다.
종료하려면 `/exit`, `/quit`을 입력하거나 홈에서 Ctrl+C를 2초 안에 두 번 누른다.
명령 출력 화면에서는 Ctrl+C 한 번으로 종료한다.
검색 결과 표시와 조작 방법은 [TUI 디자인](docs/TUI_DESIGN.md)을 참고한다.

### 인덱스 저장 및 갱신

`/index [디렉터리]`는 기본 `./documents` 또는 지정한 디렉터리의
`.txt`·`.md` 문서를 인덱싱하고 `.data/index.bin`에 저장한다.
앱은 시작할 때 스냅샷을 불러온다. 로드에 실패하면 오류를 표시하고 검색을 차단한다.

파일 크기와 수정 시각이 모두 같으면 기존 인덱스를 재사용하므로,
두 값이 그대로인 내용 변경은 감지할 수 없다.
추가되거나 내용이 바뀐 문서만 다시 토큰화한다.
로드·갱신·검색 기록은 `.data/log.log`에 남긴다.

스냅샷은 인덱싱 루트와 파일 메타데이터를 포함하는 v5 형식으로 저장한다.

- **v4**는 바로 읽을 수 있다. 다음 `/index`에서 해시를 확인해 파일 메타데이터를 채운다.
- **v1~v3**은 시작 시 재생성을 선택하거나 기존 파일을 백업·제거한 뒤 `/index`를 실행한다.

`-h`, `--help`, `-v`, `--version`, `--no-tui`는 실행 시 옵션으로 사용할 수 있다.

저장 위치는 현재 작업 디렉터리 기준이다. 저장 시 `.data/`가 없으면 생성을 시도하므로 해당 경로에 대한 쓰기 권한이 필요하다.

## 문서

* [PRD](docs/PRD.md)
* [개발 환경](docs/DEVELOPMENT.md)
* [FTXUI 사용 승인 및 적용 범위](docs/FTXUI_APPROVAL.md)
* [TUI 디자인](docs/TUI_DESIGN.md)

## 개발 단계

* **P0** — TXT/Markdown 인덱싱, 단일·`&` AND·공백 OR 검색, 파일별 매칭 줄 출력·펼치기·페이지 탐색
* **P1** — `&` AND·공백 OR 검색, TF-IDF/BM25, Trie 자동완성
* **P2** — Hybrid / ANN Search / PDF 인덱싱
* **P3** — Semantic Search (Embedding)

## 기술 스택

ISO C++20 (`-std=c++20`), GNU Make / CMake, STL (SHA-256 자체 구현)
