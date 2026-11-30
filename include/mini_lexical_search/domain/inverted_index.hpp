#pragma once

#include <compare>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

#include "mini_lexical_search/domain/document.hpp"

namespace mini_lexical_search {

// 한 문서에서 검색어가 등장한 총 횟수(termFrequency)와
// 검색어가 포함된 원본 줄 번호(1부터 시작)를 기록한다.
// lines는 PostingList가 소유한 배열을 가리키며 목록이 변경되기 전까지 유효하다.
struct Posting {
    DocumentId documentId = 0;
    std::uint32_t termFrequency = 0;
    std::span<const std::uint32_t> lines;
};

// 한 검색어의 posting 목록. posting마다 줄 번호 벡터를 따로 할당하지 않고
// 모든 줄 번호를 하나의 배열에 문서 순서대로 이어 저장한다.
class PostingList {
public:
    // vector<bool>처럼 참조 대신 Posting 값을 돌려주는 임의 접근 반복자다.
    class Iterator {
    public:
        using iterator_category = std::random_access_iterator_tag;
        using value_type = Posting;
        using difference_type = std::ptrdiff_t;
        using reference = Posting;
        using pointer = void;

        Iterator() = default;
        Iterator(const PostingList* list, std::size_t index) : list_(list), index_(index) {}

        Posting operator*() const { return (*list_)[index_]; }
        Posting operator[](difference_type offset) const { return (*list_)[index_ + offset]; }
        Iterator& operator++() { ++index_; return *this; }
        Iterator operator++(int) { auto copy = *this; ++index_; return copy; }
        Iterator& operator--() { --index_; return *this; }
        Iterator operator--(int) { auto copy = *this; --index_; return copy; }
        Iterator& operator+=(difference_type offset) { index_ += offset; return *this; }
        Iterator& operator-=(difference_type offset) { index_ -= offset; return *this; }
        friend Iterator operator+(Iterator it, difference_type offset) { return it += offset; }
        friend Iterator operator+(difference_type offset, Iterator it) { return it += offset; }
        friend Iterator operator-(Iterator it, difference_type offset) { return it -= offset; }
        friend difference_type operator-(const Iterator& left, const Iterator& right) {
            return static_cast<difference_type>(left.index_) - static_cast<difference_type>(right.index_);
        }
        bool operator==(const Iterator&) const = default;
        auto operator<=>(const Iterator&) const = default;

    private:
        const PostingList* list_ = nullptr;
        std::size_t index_ = 0;
    };

    // 줄 번호를 복사해 목록 끝에 posting을 추가한다. 순서와 값은 InvertedIndex::fromPostings가 검증한다.
    void append(DocumentId documentId, std::uint32_t termFrequency,
                std::span<const std::uint32_t> lines);
    void reserve(std::size_t postings, std::size_t lines);

    Posting operator[](std::size_t index) const;
    Posting front() const { return (*this)[0]; }
    Posting back() const { return (*this)[entries_.size() - 1]; }
    std::size_t size() const { return entries_.size(); }
    bool empty() const { return entries_.empty(); }
    Iterator begin() const { return {this, 0}; }
    Iterator end() const { return {this, entries_.size()}; }

private:
    friend class InvertedIndex;

    // lineEnd는 이 posting의 줄 번호가 lines_에서 끝나는 위치다. 시작은 앞 posting의 lineEnd다.
    struct Entry {
        DocumentId documentId;
        std::uint32_t termFrequency;
        std::uint32_t lineEnd;
    };

    std::size_t lineBegin(std::size_t index) const { return index == 0 ? 0 : entries_[index - 1].lineEnd; }

    std::vector<Entry> entries_;
    std::vector<std::uint32_t> lines_;
};

// 줄 번호를 포함하는 역색인: 검색어 -> posting list를 unordered_map으로 메모리에 저장한다.
// posting list는 documentId 오름차순이며, 각 posting의 줄 번호는 중복 없이 오름차순이다.
// 줄 내용과 byte offset은 저장하지 않고 줄 번호만 저장한다.
class InvertedIndex {
public:
    // 토큰의 등장 한 번을 기록한다. `line`은 1부터 시작한다.
    // 검색어가 비어 있거나 줄 번호가 0이면 std::invalid_argument 예외를 던진다.
    void add(const std::string& term, DocumentId documentId, std::uint32_t line);

    // 문서의 모든 posting을 제거하고, posting이 없어진 검색어도 제거한다.
    // 문서 삭제 또는 변경 후 재구축할 때 사용한다.
    void removeDocument(DocumentId documentId);

    // 정렬을 유지하며 `other`를 이 역색인에 병합한다. 이 역색인에 없는 검색어의 목록은 복사하지 않고 옮긴다.
    // 양쪽에 같은 문서가 있으면 이 역색인의 posting을 변경하기 전에
    // std::runtime_error 예외를 던진다.
    void merge(InvertedIndex other);

    // `term`의 posting list를 반환한다. 검색어가 없으면 nullptr를 반환한다.
    // 결과는 읽기 전용이며 역색인이 변경되기 전까지 유효하다.
    const PostingList* find(const std::string& term) const;

    const std::unordered_map<std::string, PostingList>& postings() const;
    std::size_t termCount() const;
    std::size_t postingCount() const;
    bool empty() const;

    // 파싱된 posting의 불변식을 검증한 뒤 역색인을 생성한다.
    // 검색어와 posting list는 비어 있지 않아야 하며 목록은 정렬되어야 한다.
    // 등장 횟수는 양수이고 줄 개수 이상이어야 하며, 줄 번호는 중복 없이 오름차순이어야 한다.
    static InvertedIndex fromPostings(std::unordered_map<std::string, PostingList> postings);

private:
    std::unordered_map<std::string, PostingList> postings_;
};

}  // namespace mini_lexical_search
