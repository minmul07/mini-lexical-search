# Mini Lexical Search — PRD

## 1. 프로젝트 개요

### 프로젝트명

**Mini Lexical Search**
로컬 문서에 대한 전문 검색(Full-text Search) 엔진

### 목적

다수의 텍스트 문서를 검색할 때 매 검색마다 모든 파일을 순차 탐색하는 대신, 문서를 사전에 인덱싱하여 Line-aware Inverted Index로 저장하고 관련 문서를 검색한다.

색인에는 단어의 등장 횟수(`termFrequency`)와, 그 단어가 나온 **줄 번호**를 함께 저장한다. 검색 결과는 매칭된 문서와 함께 grep처럼 해당 줄에서 검색어가 어떻게 나오는지를 보여 준다.

---

# 2. 문제 정의

가장 단순한 문서 검색은 사용자가 검색할 때마다 모든 파일의 내용을 확인하는 방식으로 구현할 수 있다.

```text
Query
  ↓
doc1 전체 검색
doc2 전체 검색
doc3 전체 검색
...
docN 전체 검색
```

문서 수와 데이터 크기가 증가하면 매 검색마다 전체 데이터를 읽어야 하므로 검색 비용이 증가한다.

본 프로젝트에서는 문서를 최초 등록 또는 갱신할 때 한 번 분석하여 검색용 Index를 생성한다.

```text
Documents
    ↓
줄 단위로 읽기
    ↓
Tokenization / Normalization
    ↓
Indexing - 등장 횟수와 출처 줄 번호 기록
    ↓
Line-aware Inverted Index
```

검색 시에는 어떤 문서가 매칭되는지를 Index로 찾는다. 줄 원문은 표시할 파일에서 필요한 범위만 읽으며, 펼치기는 직전 위치에서 이어 읽는다.

```text
Query: "자료구조가"

       ↓

Indexing과 동일한 Tokenizer / Normalizer

       ↓

Index Lookup ("자료구조")

       ↓

자료구조 → doc7: tf=6, lines=[1, 2]

       ↓

디렉터리 우선·이름순 파일 정렬

       ↓

파일별 결과·페이지 구성

       ↓

표시할 파일을 순차 Scan하여 매칭 줄 추출
  doc7
    1: ...자료구조...
    2: ...자료구조...
```

---

# 3. 목표

## 3.1 핵심 목표

1. 다수의 로컬 문서를 사전에 인덱싱할 수 있다.
2. 특정 키워드가 포함된 문서를 Line-aware Inverted Index로 검색할 수 있다.
3. 검색 결과에 그 단어가 나온 줄 번호와 줄 내용을 포함한다.
4. 결과를 디렉터리 우선·이름순 파일 그룹과 줄 번호순으로 표시한다.
5. TUI에서 파일별 펼치기·페이지 탐색을, no-TUI에서 전체 출력을 제공한다.
6. 여러 키워드에 대한 `&` AND·공백 OR 검색을 지원한다.

## 3.2 확장 목표(낮은 우선순위)

* Trie 기반 검색어 자동완성
* TF-IDF / BM25 기반 Ranking
* Semantic Search
* Lexical + Semantic Hybrid Search

---

# 4. 대상 사용자

본 프로그램은 대규모 웹 검색을 목적으로 하지 않는다.

주 사용 사례는 사용자의 컴퓨터에 존재하는 비교적 제한된 규모의 문서를 빠르게 검색하는 것이다.

예:

```text
documents/
├── data_structure.md
├── operating_system.txt
├── android_notes.md
├── algorithm.md
└── ...
```

사용자가 다음과 같이 검색한다.

```text
> 자료구조
```

출력:

```text
=============================
[algorithm.md] 1
3: 정렬 알고리즘과 자료구조를 함께 다룬다.
[cpp_notes.md] 1
18: STL은 자료구조와 알고리즘을 제공한다.
[data_structure.md] 2
12: 자료구조는 데이터를 효율적으로 저장하는 방법이다.
40: 배열과 자료구조를 비교하면 다음과 같다.
=============================
```

줄 번호는 원본 파일 기준 1부터 시작한다.

---

# 5. 지원 데이터

## P0

지원 파일:

* `.txt`
* `.md`

문자 인코딩:

* UTF-8

초기 구현에서는 파일 형식을 제한하여 Indexing과 검색 구현에 집중한다.

## 이후 확장

* PDF - P1
* HTML - P2
* DOCX - P1

등은 별도의 Text Extractor를 통해 동일한 Indexing Pipeline에 입력할 수 있다.

---

# 6. 전체 시스템 구조

```text
        Local Documents              Search Query
               │                          │
               ▼                          │
        Document Loader                   │
               │                          │
               └────────────┬─────────────┘
                            ▼
                 Tokenizer / Normalizer
                            │
             ┌──────────────┴──────────────┐
             │ 문서 토큰 → Index에 기록     │
             │ 질의 토큰 → Index를 조회     │
             └──────────────┬──────────────┘
                            ▼
             ┌────────────────────────────┐
             │ Line-aware Inverted Index  │
             │  term → (doc, tf, lines)   │
             └─────────────┬──────────────┘
                           │
                           ▼
                    Posting Lists
                           │
                           ▼
                    Query Processing
              Keyword / & AND / Space OR
                           │
                           ▼
                    Matching Document IDs
                           │
                           ▼
                    Directory/File Order
                           │
                           ▼
                    File Groups / Pages
                           │
                           ▼
                   Matching Lines
```

---

# 7. Indexing

프로젝트 루트에서 다음 명령으로 앱을 실행한다.

```bash
./build/mini_lexical_search start --no-tui
```

`start`는 기본으로 TUI를 연다. CLI는 `--no-tui`로 실행하고 표준 입력으로
`/index [디렉터리]`를 전달한다. 디렉터리를 생략하면 `./documents`를 사용한다.
검색어를 직접 입력해 검색하고, `/exit` 또는 `/quit`로 종료한다.
실행 옵션은 `-h`·`--help`, `-v`·`--version`, `--no-tui`다.

TUI는 별도 스레드에서 인덱싱한다. 홈 검색창 위치를 유지하며 검색창 내부에 진행률을,
아래에 단계별 로그를 표시한다.

## 문서 수집과 식별

- 하위 디렉터리의 `.txt`·`.md` 일반 파일을 수집하며 심볼릭 링크는 제외한다.
- 첫 저장에서는 절대 경로순으로 0부터 ID를 부여한다. 이후 기존 ID를 유지하고,
  새 문서에는 이전 목록의 최대 ID 다음부터 할당한다.
- `path`는 절대 경로, `title`은 확장자를 포함한 파일명이다.

## 변경 감지와 저장

1. 절대 경로로 기존 문서를 찾는다. 파일 크기와 수정 시각이 모두 같고 저장된 해시가 있으면
   기존 해시를 재사용한다. 새 문서, 해시·메타데이터가 없는 문서, 크기나 수정 시각이 바뀐
   문서는 SHA-256을 계산한다. 내용만 바뀌고 크기와 수정 시각이 같으면 감지할 수 없다.
2. 기존 문서의 저장된 해시가 없거나 새 해시와 다르면 `updated`로 집계하고 Posting을 다시 만든다.
   새 문서와 `updated` 문서는 줄 단위로 토큰화하고 `tokenCount`를 기록한다.
   해시가 같으면 `not updated`로 집계하고 기존 `tokenCount`와 Posting을 유지하며
   필요한 경우 파일 메타데이터만 갱신한다.
3. 입력 목록에서 빠진 문서는 삭제한다. 인덱싱 디렉터리를 바꾸면 이전 목록에도 같은 규칙을 적용한다.
   `n not updated, n updated, n added, n deleted`를 출력하고, 루트나 문서 정보가 바뀌면
   문서 테이블과 역색인을 한 스냅샷으로 저장한다.

## 스냅샷과 복구

- 현재 작업 디렉터리의 `.data/index.bin`에 저장한다. `.data/`가 없으면 생성을 시도하므로 쓰기 권한이 필요하다.
- 시작 시 스냅샷을 로드해 문서 테이블과 역색인을 메모리에 유지한다. 스냅샷이 없으면
  첫 인덱싱에서 전체 문서를 토큰화해 만든다. 원문은 필요할 때 원본 파일에서 읽는다.
- 손상된 스냅샷은 복구를 확인한 뒤에만 `./documents`로 교체한다.
  확인 없이 실행한 `/index`는 갱신을 거부하고 기존 파일을 유지한다.
- 로드·갱신·검색은 `.data/log.log`에 이벤트당 한 줄을 남긴다.
  인덱싱 단계와 검색 시간은 마이크로초 단위로 측정해 밀리초 소수점 셋째 자리까지 표시한다.

## 바이너리 형식

v5 바이너리는 문서 테이블과 역색인을 함께 저장한다.
역색인은 토큰별 문서 ID, 등장 횟수, 줄 번호를 담는다.

```text
magic            4 bytes  "MLSI"
version          u32      5 (little-endian)
rootLen          varuint32
root             rootLen bytes (정규화된 절대 인덱싱 경로, UTF-8)
documentCount    varuint32
documents:
  id             varuint32
  pathLen        varuint32
  path           pathLen bytes (UTF-8)
  titleLen       varuint32
  title          titleLen bytes (UTF-8)
  tokenCount     varuint32
  hashLen        u8       0 또는 32
  hash           hashLen bytes (raw SHA-256 digest)
  hasFileState   u8       0 또는 1 (v5)
  fileSize       u64      바이트 (hasFileState가 1일 때)
  mtimeSeconds   i64      Unix 시각의 초 (hasFileState가 1일 때)
  mtimeNanos     u32      0–999,999,999 (hasFileState가 1일 때)
termCount        varuint32
terms (byte 순 오름차순):
  termLen        varuint32
  term           termLen bytes (UTF-8)
  postingCount   varuint32
  postings:
    documentIdGap varuint32 (첫 ID는 절댓값)
    termFrequency varuint32
    lineCount    varuint32
    lineGaps     varuint32 * lineCount (첫 줄 번호는 절댓값)
```

**인코딩.** 고정 길이 정수는 리틀엔디언, `varuint32`는 unsigned Base-128 Varint(1~5바이트)다.
문자열은 길이와 UTF-8 바이트를, 해시는 32바이트 SHA-256 digest를 저장한다.
문서 ID는 term별로, 줄 번호는 Posting별로 첫 절댓값과 이후 차이를 Varint로 기록한다.
첫 문서 ID 0 외에 0 차이를 허용하지 않고 복원 시 덧셈 오버플로를 검사한다.

**호환성.** v4와 v5를 읽고 v5로 저장한다. v4는 `hasFileState`와 후속 필드가 없으므로
다음 `/index`에서 원문 해시를 확인해 파일 메타데이터를 채운다.
v1~v3은 시작 시 재생성을 선택하거나 기존 파일을 백업·제거한 뒤 `/index`로 재구축한다.
기존 `.data/index.json`을 사용하던 경우에도 `/index`로 새 스냅샷을 만든다.

**저장과 복구.** 문서와 루트가 모두 같으면 기존 파일을 다시 쓰지 않는다.
루트만 바뀌거나 빈 디렉터리를 인덱싱한 경우에도 해당 루트를 저장한다.
루트·문서·역색인은 함께 원자적으로 저장·복구한다.

**로드 검증.**

- magic/version, 절대 루트와 문서 경로의 포함 관계, 중복 문서 ID·경로·term
- Posting이 참조하는 문서의 존재 여부, Posting 정렬·TF·줄 번호
- Varint 잘림·오버플로·최소 길이, 잘린 데이터와 끝에 붙은 추가 바이트

문서 메타데이터만 다루는 `saveDocuments`/`loadDocuments`와 `.data/documents.json` 배열 형식은 라이브러리 API와 테스트에서 그대로 유지한다.

## 7.1 Document ID

모든 문서에는 내부적으로 고유한 정수 ID를 부여한다.

```cpp
using DocumentId = uint32_t;
```

예:

```text
0 → data_structure.md
1 → android.md
2 → operating_system.md
```

별도의 Document Table에서 ID와 문서 Metadata를 관리한다.

```cpp
struct Document {
    DocumentId id;
    std::string path;
    std::string title;
    uint32_t tokenCount;
    std::string hash; // 원문 바이트의 SHA-256 (소문자 16진수 64자리)
};
```

`tokenCount`는 정규화 이후 토큰 수이며 문서 길이로 사용한다.
`collectDocuments`에서 `0`으로 초기화하고, 토큰화한 뒤 실제 토큰 수를 기록한다.
변경 없는 문서는 기존 값을 유지한다.

---

## 7.2 Tokenization

문서의 원문을 검색 가능한 Token으로 분할한다. Tokenizer는 한 줄의 텍스트만 받고, 줄 번호는 반환하지 않는다. 파일을 읽는 쪽에서 줄 번호를 붙인다. 줄 번호는 1부터 시작하고, 줄의 경계는 개행이다.

```cpp
class Tokenizer {
public:
    virtual std::vector<std::string>
    tokenize(const std::string& text) = 0;
};
```

```cpp
for (uint32_t line = 1; std::getline(file, text); ++line) {
    auto tokens = tokenizer.tokenize(text);

    for (const auto& token : tokens) {
        index.add(token, documentId, line);
    }
}
```

예:

```text
1| 자료구조를 공부하고
2| 있습니다.
```

초기 구현:

```text
줄 1  자료구조를
줄 1  공부하고
줄 2  있습니다
```

한국어 처리 기능 적용 시에도 호출 방식은 같다. 한 줄을 분석기에 넣고, 나온 토큰 전부에 그 줄 번호를 붙인다.

```text
줄 1  자료구조
줄 1  공부
줄 2  있다
```

P0에서는 `SimpleTokenizer`를 사용하며 규칙은 다음과 같다.

* ASCII 공백으로 분리한다.
* ASCII 영문은 소문자로 변환한다.
* ASCII 문장부호와 제어문자는 제거한다.
* `0x80` 이상 바이트(UTF-8 한국어 등)는 그대로 유지한다.

`tokenizeDocuments`는 추가·변경된 문서를 대상으로 다음을 수행한다.

1. 원본 줄마다 1부터 번호를 붙이고 `Tokenizer::tokenize`를 호출한다.
2. 각 토큰을 줄 번호와 함께 `InvertedIndex::add`에 전달한다.
3. 문서별 정규화 토큰 수를 `Document.tokenCount`에 기록한다.

`index.add`는 같은 문서·같은 토큰에 대해 다음을 갱신한다.

* 토큰이 나올 때마다 `termFrequency`를 1 증가시킨다.
* `lines`에는 그 줄 번호가 아직 없을 때만 추가한다.

파일을 위에서 아래로 읽으므로, 같은 줄이 연속해서 들어오면 `lines.back()`과 비교해 중복을 거른다. 한 줄에 같은 단어가 여러 번 나와도 줄 번호는 하나이고, 등장 횟수는 `termFrequency`에 남는다.

```text
1| 자료구조 자료구조 자료구조 자료구조 자료구조
2| C++에서 자료구조를 배운다
```

현재 SimpleTokenizer에서는 둘째 줄의 `자료구조를`가 `자료구조`와 다른 토큰이다. 각 토큰은 별도로 색인된다.

```text
자료구조:   termFrequency = 5, lines = [1]
자료구조를: termFrequency = 1, lines = [2]
```

---

# 8. Line-aware Inverted Index

검색의 기본 색인이다.

일반적인 문서 저장 구조가

```text
Document → Words
```

라면 Inverted Index에서는 관계를 반대로 저장한다.

```text
term
 ↓
document
 ↓
termFrequency, line numbers
```

Line-aware Inverted Index의 위치 정보는 줄 번호다.
구문·근접 검색에 쓰이는 Positional Inverted Index에서는 문서 내 토큰 오프셋을 저장한다.

예:

```text
자료구조
→ doc1: tf=7, lines=[3, 18, 42]
→ doc7: tf=2, lines=[12, 40]
→ doc21: tf=1, lines=[1]

알고리즘
→ doc2: tf=4, lines=[1, 6]
→ doc7: tf=3, lines=[12, 30]

안드로이드
→ doc4: tf=1, lines=[2]
→ doc12: tf=5, lines=[1, 15]
```

C++ 구조:

```cpp
struct Posting {
    DocumentId documentId;
    uint32_t termFrequency;
    std::span<const uint32_t> lines;  // PostingList가 소유한 줄 번호 배열의 일부
};

class PostingList {
    std::vector<Entry> entries_;  // 문서별 documentId, termFrequency, 줄 번호 끝 위치
    std::vector<uint32_t> lines_;  // 모든 Posting의 줄 번호를 문서 순서대로 이어 저장
};

std::unordered_map<
    std::string,
    PostingList
> invertedIndex;
```

각 Token이 Index의 Key가 되고, 해당 Token이 등장한 문서의 Posting List가 값이 된다.
Posting마다 줄 번호 벡터를 따로 할당하지 않으므로 문서가 많아 Posting이 늘어도 메모리가 줄 번호 수에 가깝게 유지된다.

* `termFrequency`는 그 문서에서 토큰이 나온 횟수이다. 저장 필드는 유지하며 현재 파일순 검색은 순위 계산에 사용하지 않는다.
* `lines`는 토큰이 나온 서로 다른 원본 줄 번호이다. Snippet이 보여 줄 줄의 출처이다.
* `lines.size()`는 Term Frequency가 아니다.

저장 순서:

* Posting List는 `documentId` 오름차순
* 한 Posting의 `lines`는 중복 없는 오름차순

`InvertedIndex`는 `std::unordered_map<std::string, PostingList>`를 소유한다.
`add`는 정렬 순서를 유지하면서 같은 줄 번호를 한 번만 넣고,
토큰이 나올 때마다 `termFrequency`를 증가시킨다.

문서가 삭제되거나 내용이 바뀌면 `removeDocument`로 그 문서의 Posting을 제거한다.
Posting List가 비면 term도 지운다. 변경된 문서의 Posting을 다시 만들고,
변경되지 않은 문서는 기존 Posting을 유지한다.

줄 원문과 줄의 byte offset은 Index에 넣지 않는다.

조회 이후의 흐름:

```text
Hash Table
   │
   │ term lookup
   ▼
Posting List
   │
   ├── documentId      → 어떤 문서?
   ├── termFrequency   → 얼마나 많이 등장?
   └── lines           → 어느 줄?
         │
         ▼
   Matching Document IDs
         │
         ▼
   Directory/File Order
         │
         ▼
   File Groups / Pages
         │
         ▼
표시할 원문의 필요한 범위 Scan
         │
         ▼
     Matching Lines
```

---

# 9. Posting List

Posting은 특정 단어가 어떤 문서에 몇 번, 어느 줄에 등장했는지를 표현한다.

예:

```text
"자료구조"

[
    {docId: 1, termFrequency: 7, lines: [3, 18, 42]},
    {docId: 7, termFrequency: 2, lines: [12, 40]}
]
```

한 줄에 다섯 번, 다른 줄에 한 번 나온 경우는 다음과 같다.

```text
Posting {
    documentId = 7,
    termFrequency = 6,
    lines = [1, 2]
}
```

P0에서 저장하는 정보:

```text
Document ID
Term Frequency
Line Numbers
```

---

# 10. Query Processing

검색 질의 역시 Indexing 시 사용한 것과 동일한 Tokenizer와 Normalizer를 적용한 후 Index를 조회한다. P0의 SimpleTokenizer에도 같은 규칙을 적용한다.

```text
문서:   "자료구조" → SimpleTokenizer → "자료구조" → Index
검색어: "자료구조" → 동일한 SimpleTokenizer → "자료구조" → Index Lookup
```

질의 형태:

```text
자료구조
자료구조 & 알고리즘
자료구조 안드로이드
```

일치 문서는 인덱싱 루트 기준 상대 경로로 정렬한다.
각 디렉터리에서 하위 디렉터리부터 깊이 우선으로 방문한 뒤 해당 디렉터리의 파일을 방문한다.
이름은 로케일과 관계없이 UTF-8 바이트순이다. 표시 순서를 계산할 때 문서 ID나 TF 점수를 쓰지 않고,
디스크의 원본 디렉터리도 다시 순회하지 않는다.

공백으로 구분한 키워드는 OR, `&`로 구분한 키워드는 AND다.
키워드는 각각 하나의 정규화 토큰이어야 하며, 반복 키워드는 한 번만 처리한다.
한 질의에서 두 구분자를 섞거나 괄호·따옴표를 쓰면 거부한다.
`AND`와 `OR`는 일반 키워드다.

## 문서 선택과 매칭 행

`QueryProcessor::matchingDocuments`는 문서 ID순 Posting을 병합한다.
단일 검색어는 해당 문서, `&` AND는 교집합, 공백 OR는 합집합을 반환한다.
AND는 문서 기준이며 서로 다른 행에서 일치해도 된다.

Application은 선택된 문서를 트리 순서로 정렬하고, 방문하는 파일마다
검색어별 Posting 행을 커서로 병합한다. 같은 행에 여러 번 일치해도 한 번만 센다.
원본 Posting은 유지하며 전체 후보의 매칭 행과 원문을 미리 복사하지 않는다.

## 파일별 출력과 탐색

- 제목은 `[상대 경로] 건수`다. 중복 제거 후 매칭 행이 1~10개면 실제 건수를,
  11개 이상이면 `10+`를 표시한다. 매칭 행이 없는 파일은 제외한다.
- 본문은 `{1-based 줄번호}: {원문}` 형식으로 파일 내 줄 번호 오름차순이다.
- no-TUI는 결과 앞뒤에 `=============================`를 출력한다.
  TUI는 파일 사이에 수평선을 두고 구조화된 결과 화면을 사용한다.

**TUI 페이지.** 다음 파일을 추가하기 전 매칭 행이 50 미만이면 해당 파일의 처음 최대 10행을
통째로 추가한다. 예를 들어 49행에 10행을 추가하면 59행이다. 파일 제목과 경고는 행 수에서 제외한다.

**더보기와 이동.** 더보기는 남은 행 수를 표시하며 다음 최대 10행을 추가한다.
50행을 넘어도 파일 배치와 페이지 경계를 유지한다.
더보기·이전·다음은 버튼 클릭 또는 키보드 선택 후 Space·Enter로 실행한다.
첫·마지막 페이지에서는 해당 방향 버튼을 비활성화한다.
이전 페이지로 돌아오면 이미 읽은 원문과 펼친 상태를 재사용한다.

no-TUI는 파일 수·행 수 제한 없이 모든 결과를 순회하며 출력한다. more·페이지·탐색은 제공하지 않고 파일별 원문 전체를 메모리에 보관하지 않는다.

원문은 표시 범위만 읽고, 펼치기는 세션에 저장한 바이트 위치에서 이어 읽는다.
읽기에 실패하면 기존 행을 보존하고 파일별 경고를 남긴 뒤 다른 파일을 처리한다.
실패한 파일은 새 검색에서 재시도한다.

원문이 바뀌면 `/index`로 스냅샷을 갱신한다.

새 검색 시도·인덱싱·재생성 시작과 TUI의 Esc 홈 복귀 시 이전 세션을 무효화하며 실패 후에도 이전 Posting 참조·페이지를 재사용하지 않는다. TUI 표시와 스크롤은 [TUI 디자인](TUI_DESIGN.md)을 따른다.

---

# 11. Ranking

현재 사용자 검색은 문서 ID로 후보를 선택하고 트리 순서로 결과를 탐색한다.
TF 저장 필드, `QueryProcessor::process`의 점수 후보, 독립 Top-K 모듈은 알고리즘·테스트용으로 유지한다.

## P1 Ranking

TF-IDF 또는 BM25 방식으로 확장한다. `termFrequency`를 각 term의 빈도 입력값으로 활용한다. 각 query term의 점수를 구한 뒤 더한다.

이를 통해 모든 문서에서 자주 등장하는 일반적인 단어의 영향력을 낮추고 특정 문서를 잘 구분하는 단어의 중요도를 높인다. 문서 길이는 `Document.tokenCount`를 사용한다.

---

# 12. Heap / Priority Queue

이 절은 유지 중인 독립 Top-K 알고리즘의 설명이다. 현재 Application·TUI·no-TUI 검색 경로에서는 호출하지 않는다.

Ranking 결과 전체를 완전히 정렬할 필요 없이 가장 높은 K개의 검색 결과만 필요하다.

예:

```text
후보 문서: 10,000개
사용자가 보는 검색 결과: 10개
```

모든 결과 정렬:

```text
O(N log N)
```

크기 K의 Min Heap을 사용하는 Top-K:

```text
O(N log K)
```

구조:

```text
Candidates
    ↓
Score Calculation
    ↓
Min Heap (size = K)
    ↓
Top-K Results
```

Heap은 상위 K개를 선택할 때 사용하는 임시 자료구조다.
`std::priority_queue`를 크기 K의 min heap으로 사용한다.
Heap에는 `matchedLines` 대신 후보 배열 인덱스만 저장하며, 루트에는 선택된 후보 중
순위가 가장 낮은 후보를 둔다.

- 점수 내림차순, 동점이면 문서 ID 오름차순으로 순위를 정한다. 선택한 후보도 같은 순서로 정렬한다.
- 후보 수가 M이면 선택은 O(M log K), 정렬은 O(K log K), Heap의 추가 공간은 O(K)다.
  `QueryProcessor`의 전체 후보 배열은 메모리에 유지한다.
- 기본 K는 10이다. K가 0이면 빈 결과를 반환하고, 후보가 K보다 적으면 모두 반환한다.

이 모듈은 원문을 읽지 않으며 현재 UI 검색의 파일 선택·표시에 관여하지 않는다.

---

# 13. Trie 자동완성

P1 또는 P2에서 검색어 자동완성을 제공한다.

예:

```text
사용자 입력:

"안드"
```

결과:

```text
안드로이드
안드로이드스튜디오
안드로이드앱
```

Indexing 과정에서 발견된 Vocabulary를 Trie에 저장한다.

```text
          root
           │
           안
           │
           드
           │
           로
           │
           이
           │
           드
```

검색어 Prefix를 기준으로 관련 Token을 탐색한다.

---

# 14. 한국어 검색

한국어에서는 조사와 어미로 인해 동일한 단어가 다른 Token으로 인식될 수 있다.

예:

```text
자료구조를
자료구조가
자료구조는
자료구조의
```

단순 공백 Tokenizer에서는 서로 다른 네 개의 Token이 된다.

Tokenizer 계층은 문서와 질의에 동일한 토큰화 규칙을 적용한다. 인터페이스는 7.2와 같다. 한 줄의 텍스트를 받아 토큰 목록만 반환하고, 줄 번호는 파일을 읽는 쪽이 붙인다.

### SimpleTokenizer

P0에서 사용한다.

* ASCII 영문·숫자와 한글(완성형·자모)만 토큰으로 유지
* 그 밖의 문자(공백·특수문자·이모지·BOM·기타 언어)는 토큰을 분리하고 제외
* 영문 lowercase 변환

---

# 15. 개발 단계

## P0 — Core Search Engine

**목표: 줄 번호를 포함한 검색으로 키워드가 나온 줄을 찾는다**

필수 기능:

* TXT / Markdown 문서 읽기
* 줄 단위 Tokenization과 출처 줄 번호 기록
* Line-aware Inverted Index 생성
* Line-aware Inverted Index 바이너리 저장 / 로드
* Posting List (`documentId`, `termFrequency`, `lines`)
* 단일 Keyword Search
* 파일별 매칭 줄·건수 출력
* 디렉터리 우선·이름순 결과 탐색
* TUI 파일별 10행 펼치기·페이지 탐색 / no-TUI 전체 출력
* 문서 추가 및 전체 Re-indexing

완료 조건:

```text
문서 디렉토리 입력
       ↓
Line-aware Index 생성
       ↓
검색어 입력
       ↓
모든 일치 문서의 파일별 매칭 줄 탐색
```

---

## P1 — Advanced Lexical Search

**목표: 검색 품질 개선**

기능:

* `&` AND / 공백 OR 검색 (Sorted Posting List Merge)
* TF-IDF 또는 BM25 Ranking
* Trie 기반 자동완성
* Stop Word 처리

---

## P2 — Semantic Search Experimental

**목표: Keyword Search의 한계 비교**

EmbeddingGemma 등의 Embedding Model을 이용하여 각 문서를 Vector로 표현한다.

```text
Document
   ↓
EmbeddingGemma
   ↓
Embedding Vector
```

사용자 Query 역시 Embedding으로 변환한다.

```text
Query
   ↓
EmbeddingGemma
   ↓
Query Vector
```

두 Vector의 Cosine Similarity를 이용하여 의미적으로 유사한 문서를 검색한다.

P2에서는 단순 Linear Search도 허용한다.

이 단계의 목적은 Semantic Search 자체를 프로젝트의 핵심으로 삼는 것이 아니라 기존 Keyword Search와 결과 특성을 비교하는 것이다.

---

## P3 — Hybrid / ANN Search

시간 및 프로젝트 범위가 허용될 경우 구현한다.

후보 기능:

* Keyword + Semantic Hybrid Search
* ANN Index
* HNSW 등 Graph 기반 Vector Search
* Keyword 결과와 Semantic 결과 결합

예:

```text
Final Score
 =
α × BM25
+
β × Semantic Similarity
```

P3는 선택적인 연구/확장 단계이며 프로젝트 핵심 평가 범위에는 포함하지 않는다.

---

# 16. 검색 방식 비교

최종 프로젝트에서는 최소 두 가지 검색 방식을 비교한다.

## Naive Search

매 검색마다 모든 문서 검색:

```text
Query
  ↓
All Documents Scan
```

## Indexed Search

```text
Query
  ↓
Indexing과 동일한 Tokenizer / Normalizer
  ↓
Index Lookup
  ↓
Posting List (문서 + termFrequency + 줄 번호)
  ↓
Directory/File Order
  ↓
표시할 파일의 매칭 줄을 필요한 범위만 Scan
```

비교 항목:

* 검색 시간
* 문서 수 증가에 따른 검색 시간 변화
* Indexing 시간
* Index 메모리 사용량

테스트 예:

```text
100 documents
1,000 documents
10,000 documents
```

---

# 17. 성공 기준

P0 기준 프로젝트 성공 조건:

1. 최소 수백~수천 개 이상의 문서를 인덱싱할 수 있다.
2. 매칭 문서를 찾을 때 모든 원본 문서를 다시 읽지 않는다.
3. Line-aware Inverted Index로 키워드가 포함된 문서, 등장 횟수, 줄 번호를 탐색한다.
4. 검색 결과에 해당 줄 번호와 줄 내용을 포함한다.
5. 모든 일치 파일을 트리 순서로 탐색하며 TUI 펼치기·페이지 이동 시 누락·중복이 없다.
6. 동일 데이터에 대해 Naive Search보다 검색 시간이 감소한다.

추가 평가:

* Indexing 시간
* Query Latency
* Memory Usage
* 검색 결과 Precision
* 문서 수 증가에 따른 성능 변화

---

# 18. 비목표 / Out of Scope

기본 프로젝트에서는 다음 기능을 목표로 하지 않는다.

* 웹 전체 Crawling
* Google 수준의 검색 품질
* 분산 검색 시스템
* 대규모 Vector Database
* LLM 기반 답변 생성
* 이미지 / 영상 검색
* 실시간 인터넷 검색

---

# 19. 예상 기술 스택

과제 제출에서는 FTXUI만 외부 라이브러리로 허용한다.
어승경(2023203068)이 UI 용도로 개인 승인을 받았다. 핵심 자료구조·검색 알고리즘은 직접 구현하며,
확장 목표에 나온 임베딩 모델 등 외부 도구는 현재 제출 범위에서 제외한다.
상세 조건은 [FTXUI 사용 승인](FTXUI_APPROVAL.md)을 따른다.

### Core

* ISO C++20 (`-std=c++20`)
* CMake
* STL

### Optional

* FTXUI — amalgamated 7.0.3을 저장소에 포함한다.
  `start`는 기본으로 TUI를 연다. 검색 결과·뷰어·종료 입력의 상세 기준은 [TUI 디자인](TUI_DESIGN.md)을 따른다.

TUI와 CLI는 공통 Application 계층을 사용한다. `--no-tui`로 CLI REPL을 실행한다.
FTXUI 소스를 포함한 제출물은 10MB 이하이며, 채점 환경에서 별도 설치나 다운로드 없이
`make` 한 번으로 빌드할 수 있어야 한다. 테스트는 외부 테스트 라이브러리 없이 CTest로 실행한다.

---

# 20. 프로젝트 핵심 설명

본 프로젝트의 핵심 아이디어는 다음 한 문장으로 정리할 수 있다.

> 모든 문서를 검색 시점에 순차 탐색하는 대신, 토큰의 등장 횟수와 나온 줄을 Line-aware Inverted Index로 사전에 저장하여 관련 문서를 찾고, 트리 순서의 파일별 그룹에서 그 줄이 어떻게 나오는지를 함께 반환한다.

프로젝트가 확장되더라도 중심 구조는 다음과 같이 유지한다.

```text
                  Search Engine
                       │
          ┌────────────┴────────────┐
          │                         │
   Lexical Search             Semantic Search
   [Main / P0-P1]             [Optional / P2-P3]
          │                         │
   Line-aware Inverted Index   Embedding
   (문서 + TF + 줄 번호)               │
          │                         │
          └────────────┬────────────┘
                       │
                 Hybrid Ranking
```

Semantic Search를 추가하더라도 프로젝트의 핵심은 Line-aware Inverted Index 기반 Lexical Search Engine으로 유지한다.
