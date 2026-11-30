# FTXUI 사용 승인 및 적용 범위

## 라이브러리와 허용 용도

[FTXUI (Functional Terminal User Interface)](https://github.com/ArthurSonzogni/FTXUI)는 C++ 기반 터미널 사용자 인터페이스 라이브러리이다. 사용 범위는 다음 UI 기능으로 한정한다.

* 검색어 입력
* 검색 결과 목록 및 문서 정보 표시·레이아웃
* 키보드 입력 및 화면 전환
* 인덱싱 진행 상태 등 프로그램 상태의 시각적 표시

문서 분석·토큰화, 역색인 구축·저장, 검색 처리, 점수 계산과 결과 정렬은 STL과 직접 작성한 C++ 코드로 구현한다.
Heap Top-K와 Trie 같은 핵심 자료구조도 같은 기준을 따른다.
FTXUI는 핵심 로직이 반환한 결과를 화면에 표시한다.

## 제출 및 빌드 조건

* amalgamated 7.0.3(`f921fad`)의 `ftxui.hpp`, `ftxui.cpp`, `LICENSE`를
  `third_party/ftxui/`에 포함해 제출한다.
* 제출용 Makefile과 CMake의 `ftxui` 타깃은 FTXUI를 pthread와 함께 빌드한다.
  CMake에서 FTXUI에 링크하는 타깃은 `mini_lexical_search_tui`다.
* 라이브러리와 직접 작성한 코드를 포함한 최종 제출 용량은 10MB를 초과하지 않아야 한다.
* Ubuntu 24.04 LTS 64-bit, GNU g++ 및 ISO C++20(`-std=c++20`) 환경에서 별도 패키지 설치나 네트워크 다운로드 없이 `make` 한 번으로 실행 파일을 생성해야 한다.
* 실행 시 `--no-tui` 옵션으로 FTXUI 화면 없이 CLI에서 핵심 검색 기능을 독립적으로 사용할 수 있어야 한다.

## 현재 상태와 후속 검증

`SearchApplication`은 UI에 의존하지 않고 인덱싱·검색 결과와 진행 이벤트를 제공한다.
`start`는 TUI를 열고, `start --no-tui`는 전체 검색 결과를 출력하는 CLI를 연다.

- 입력·결과 화면·스냅샷 복구는 [TUI 디자인](TUI_DESIGN.md)을 참고한다.
- 제출용 `make` 및 개발 빌드는 [개발 환경](DEVELOPMENT.md)을 참고한다.

검색 TUI 도입 후에는 [테스트 가이드](TESTING.md)의 핵심 기능·CLI 검증에 더해 다음을 확인한다.

* 깨끗한 채점 환경에서 네트워크·별도 설치 없이 `make` 및 프로그램 실행 성공
* 동일 문서·질의에 대한 TUI와 `--no-tui` CLI의 검색 결과 일치
* 검색어 입력, 결과 표시, 키보드 조작, 화면 전환 및 상태 표시
* 핵심 모듈의 FTXUI 의존성 부재와 최종 제출 용량 10MB 이하
