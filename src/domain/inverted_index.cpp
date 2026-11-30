#include "mini_lexical_search/domain/inverted_index.hpp"

#include <algorithm>
#include <limits>
#include <stdexcept>

namespace mini_lexical_search {
namespace {

constexpr auto byDocument = [](const auto& entry, DocumentId documentId) {
    return entry.documentId < documentId;
};

std::uint32_t lineOffset(std::size_t offset) {
    if (offset > std::numeric_limits<std::uint32_t>::max()) {
        throw std::length_error("too many line numbers for one term");
    }
    return static_cast<std::uint32_t>(offset);
}

}  // namespace

void PostingList::append(DocumentId documentId, std::uint32_t termFrequency,
                         std::span<const std::uint32_t> lines) {
    const auto end = lineOffset(lines_.size() + lines.size());
    lines_.insert(lines_.end(), lines.begin(), lines.end());
    entries_.push_back({documentId, termFrequency, end});
}

void PostingList::reserve(std::size_t postings, std::size_t lines) {
    entries_.reserve(postings);
    lines_.reserve(lines);
}

Posting PostingList::operator[](std::size_t index) const {
    const auto& entry = entries_[index];
    const auto begin = lineBegin(index);
    return {entry.documentId, entry.termFrequency,
            std::span<const std::uint32_t>(lines_.data() + begin, entry.lineEnd - begin)};
}

void InvertedIndex::add(const std::string& term,
                        DocumentId documentId,
                        std::uint32_t line) {
    if (term.empty()) {
        throw std::invalid_argument("token must not be empty");
    }
    if (line == 0) {
        throw std::invalid_argument("line numbers start at 1");
    }
    auto& list = postings_[term];
    auto& entries = list.entries_;
    auto& lines = list.lines_;
    // 문서를 ID 순서로 토큰화하면 항상 마지막 posting의 끝에 추가된다.
    if (!entries.empty() && entries.back().documentId == documentId && lines.back() < line) {
        ++entries.back().termFrequency;
        lines.push_back(line);
        ++entries.back().lineEnd;
        return;
    }
    if (entries.empty() || entries.back().documentId < documentId) {
        lines.push_back(line);
        entries.push_back({documentId, 1, lineOffset(lines.size())});
        return;
    }

    const auto entry = std::lower_bound(entries.begin(), entries.end(), documentId,
                                        byDocument);
    const auto index = static_cast<std::size_t>(entry - entries.begin());
    const auto begin = lines.begin() + static_cast<std::ptrdiff_t>(list.lineBegin(index));
    std::vector<std::uint32_t>::iterator position;
    if (entry != entries.end() && entry->documentId == documentId) {
        ++entry->termFrequency;
        const auto end = lines.begin() + entry->lineEnd;
        position = std::lower_bound(begin, end, line);
        if (position != end && *position == line) return;
    } else {
        entries.insert(entry, {documentId, 1, lineOffset(list.lineBegin(index))});
        position = begin;
    }
    lineOffset(lines.size() + 1);
    lines.insert(position, line);
    for (auto i = index; i < entries.size(); ++i) ++entries[i].lineEnd;
}

void InvertedIndex::removeDocument(DocumentId documentId) {
    for (auto item = postings_.begin(); item != postings_.end();) {
        auto& list = item->second;
        auto& entries = list.entries_;
        const auto entry = std::lower_bound(entries.begin(), entries.end(), documentId,
                                            byDocument);
        if (entry != entries.end() && entry->documentId == documentId) {
            const auto index = static_cast<std::size_t>(entry - entries.begin());
            const auto begin = list.lineBegin(index);
            const auto removed = entry->lineEnd - begin;
            list.lines_.erase(list.lines_.begin() + static_cast<std::ptrdiff_t>(begin),
                              list.lines_.begin() + entry->lineEnd);
            entries.erase(entry);
            for (auto i = index; i < entries.size(); ++i) entries[i].lineEnd -= removed;
        }
        if (entries.empty()) {
            item = postings_.erase(item);
        } else {
            ++item;
        }
    }
}

void InvertedIndex::merge(InvertedIndex other) {
    // 변경 전에 모든 term을 검사한다. 뒤쪽 term에서 충돌이 발생해도
    // 앞쪽 term이 일부만 병합된 상태로 남아서는 안 된다.
    for (const auto& [term, source] : other.postings_) {
        const auto found = postings_.find(term);
        if (found == postings_.end()) {
            continue;
        }
        const auto& target = found->second.entries_;
        std::size_t left = 0;
        std::size_t right = 0;
        while (left < target.size() && right < source.entries_.size()) {
            if (target[left].documentId < source.entries_[right].documentId) {
                ++left;
            } else if (target[left].documentId > source.entries_[right].documentId) {
                ++right;
            } else {
                throw std::runtime_error("duplicate posting for document " +
                                         std::to_string(target[left].documentId) +
                                         " in term '" + term + "'");
            }
        }
    }

    for (auto& [term, source] : other.postings_) {
        if (source.empty()) {
            continue;
        }
        const auto found = postings_.find(term);
        if (found == postings_.end()) {
            postings_.emplace(term, std::move(source));
            continue;
        }
        auto& target = found->second;
        PostingList merged;
        merged.entries_.reserve(target.size() + source.size());
        merged.lines_.reserve(target.lines_.size() + source.lines_.size());
        std::size_t left = 0;
        std::size_t right = 0;
        while (left < target.size() || right < source.size()) {
            const bool takeLeft = right == source.size() ||
                (left < target.size() && target.entries_[left].documentId < source.entries_[right].documentId);
            const auto posting = takeLeft ? target[left++] : source[right++];
            merged.append(posting.documentId, posting.termFrequency, posting.lines);
        }
        target = std::move(merged);
    }
}

const PostingList* InvertedIndex::find(const std::string& term) const {
    const auto entry = postings_.find(term);
    return entry == postings_.end() ? nullptr : &entry->second;
}

const std::unordered_map<std::string, PostingList>& InvertedIndex::postings() const {
    return postings_;
}

std::size_t InvertedIndex::termCount() const {
    return postings_.size();
}

std::size_t InvertedIndex::postingCount() const {
    std::size_t count = 0;
    for (const auto& entry : postings_) {
        count += entry.second.size();
    }
    return count;
}

bool InvertedIndex::empty() const {
    return postings_.empty();
}

InvertedIndex InvertedIndex::fromPostings(std::unordered_map<std::string, PostingList> postings) {
    for (const auto& entry : postings) {
        const auto& term = entry.first;
        const auto& list = entry.second;
        if (term.empty()) {
            throw std::runtime_error("invalid inverted index: empty term");
        }
        if (list.empty()) {
            throw std::runtime_error("invalid inverted index: empty posting list for '" + term + "'");
        }
        std::uint64_t previousId = 0;
        bool firstPosting = true;
        for (const auto& posting : list) {
            if (!firstPosting && posting.documentId <= previousId) {
                throw std::runtime_error("invalid inverted index: postings for '" + term +
                                         "' are not ordered by document");
            }
            previousId = posting.documentId;
            firstPosting = false;
            if (posting.termFrequency == 0) {
                throw std::runtime_error("invalid inverted index: zero term frequency for '" +
                                         term + "'");
            }
            if (posting.lines.empty()) {
                throw std::runtime_error("invalid inverted index: no lines for '" + term + "'");
            }
            if (posting.termFrequency < posting.lines.size()) {
                throw std::runtime_error("invalid inverted index: term frequency below line "
                                         "count for '" + term + "'");
            }
            std::uint32_t previousLine = 0;
            bool firstLine = true;
            for (const std::uint32_t line : posting.lines) {
                if (line == 0 || (!firstLine && line <= previousLine)) {
                    throw std::runtime_error("invalid inverted index: lines for '" + term +
                                             "' are not strictly ascending");
                }
                previousLine = line;
                firstLine = false;
            }
        }
    }
    InvertedIndex index;
    index.postings_ = std::move(postings);
    return index;
}

}  // namespace mini_lexical_search
