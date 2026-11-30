// first_*: not reported, /search prints every result at once. all_*: parseQuery + QueryProcessor::process + readMatchingLines of every matched line of every matching document, read from disk (cd3d8cb only; 1fbb6e5 has no search).
// Era A harness for 1fbb6e5 and cd3d8cb: flat API, JSON IndexSnapshot.
#include <cstdlib>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "mini_lexical_search/indexer.hpp"

// cd3d8cb adds the query side on top of the same index API as 1fbb6e5.
#if __has_include("mini_lexical_search/query_processor.hpp")
#define ERA_A_HAS_SEARCH 1
#include "mini_lexical_search/matching_lines.hpp"
#include "mini_lexical_search/query_processor.hpp"
#endif

namespace mls = mini_lexical_search;
namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

namespace {

double msSince(Clock::time_point started) {
    return std::chrono::duration<double, std::milli>(Clock::now() - started).count();
}

void printMs(const char* key, double ms) { std::printf("%s=%.3f\n", key, ms); }

void printCount(const char* key, std::uint64_t value) {
    std::printf("%s=%llu\n", key, static_cast<unsigned long long>(value));
}

// loadIndexSnapshot returns an empty snapshot for a missing file; the harness
// treats that as an error.
mls::IndexSnapshot loadExisting(const fs::path& path) {
    if (!fs::is_regular_file(path)) throw std::runtime_error("snapshot not found: " + path.string());
    return mls::loadIndexSnapshot(path);
}

bool samePostings(const mls::InvertedIndex& left, const mls::InvertedIndex& right) {
    if (left.termCount() != right.termCount()) return false;
    for (const auto& [term, list] : left.postings()) {
        const auto* other = right.find(term);
        if (!other || other->size() != list.size()) return false;
        for (std::size_t i = 0; i < list.size(); ++i) {
            const auto& a = list[i];
            const auto& b = (*other)[i];
            if (a.documentId != b.documentId || a.termFrequency != b.termFrequency ||
                a.lines != b.lines) {
                return false;
            }
        }
    }
    return true;
}

bool sameDocuments(const std::vector<mls::Document>& left, const std::vector<mls::Document>& right) {
    if (left.size() != right.size()) return false;
    for (std::size_t i = 0; i < left.size(); ++i) {
        const auto& a = left[i];
        const auto& b = right[i];
        if (a.id != b.id || a.path != b.path || a.hash != b.hash || a.tokenCount != b.tokenCount) {
            return false;
        }
    }
    return true;
}

// Fresh /index as the REPL runs it: prepareIndex against an empty table,
// applyIndexWork, then commitIndexSnapshot (save + adopt documents).
int runIndex(const fs::path& documents, const fs::path& output) {
    if (fs::exists(output)) throw std::runtime_error("snapshot already exists: " + output.string());

    const auto indexStarted = Clock::now();
    mls::IndexSnapshot snapshot;
    mls::SimpleTokenizer tokenizer;
    auto work = mls::prepareIndex(documents, snapshot.documents);
    mls::applyIndexWork(work, snapshot.index, tokenizer);
    mls::commitIndexSnapshot(std::move(work.documents), snapshot, output);
    const double indexMs = msSince(indexStarted);

    const auto saveStarted = Clock::now();
    mls::saveIndexSnapshot(snapshot.documents, snapshot.index, output);
    const double saveMs = msSince(saveStarted);

    std::uint64_t postings = 0;
    std::uint64_t lineRefs = 0;
    for (const auto& [term, list] : snapshot.index.postings()) {
        postings += list.size();
        for (const auto& posting : list) lineRefs += posting.lines.size();
    }

    printMs("index_ms", indexMs);
    printMs("save_ms", saveMs);
    printCount("documents", snapshot.documents.size());
    printCount("terms", snapshot.index.termCount());
    printCount("postings", postings);
    printCount("line_refs", lineRefs);

    // 재로드는 최대 RSS를 부풀리므로 측정 실행에서는 BENCH_NO_ROUNDTRIP으로 생략한다.
    if (std::getenv("BENCH_NO_ROUNDTRIP")) return 0;
    const auto reloaded = loadExisting(output);
    if (!sameDocuments(snapshot.documents, reloaded.documents) ||
        !samePostings(snapshot.index, reloaded.index)) {
        throw std::runtime_error("reloaded snapshot differs from the saved one");
    }
    printCount("roundtrip_ok", 1);
    return 0;
}

int runLoad(const fs::path& path) {
    const auto started = Clock::now();
    const auto snapshot = loadExisting(path);
    printMs("load_ms", msSince(started));
    printCount("documents", snapshot.documents.size());
    printCount("terms", snapshot.index.termCount());
    return 0;
}

#ifdef ERA_A_HAS_SEARCH
// /search of cd3d8cb minus printing: every candidate in document ID order with
// all of its matched lines read back from the source file.
int runSearch(const fs::path& path, const std::string& text) {
    const auto loadStarted = Clock::now();
    const auto snapshot = loadExisting(path);
    printMs("load_ms", msSince(loadStarted));

    const auto started = Clock::now();
    mls::SimpleTokenizer tokenizer;
    const auto query = mls::parseQuery(text, tokenizer);
    const auto candidates = mls::QueryProcessor{}.process(query, snapshot.index);
    std::unordered_map<mls::DocumentId, const mls::Document*> documents;
    for (const auto& document : snapshot.documents) documents.emplace(document.id, &document);
    std::uint64_t rows = 0;
    std::uint64_t warnings = 0;
    for (const auto& candidate : candidates) {
        try {
            rows += mls::readMatchingLines(*documents.at(candidate.documentId),
                                           candidate.matchedLines, 0).size();
        } catch (const std::exception& error) {
            ++warnings;
            std::cerr << "warning: " << error.what() << "\n";
        }
    }
    printMs("all_ms", msSince(started));
    printCount("files", candidates.size());
    printCount("rows", rows);
    printCount("warnings", warnings);
    return 0;
}
#endif

}  // namespace

int main(int argc, char* argv[]) {
    const std::string command = argc > 1 ? argv[1] : "";
    try {
        if (command == "index" && argc == 4) return runIndex(argv[2], argv[3]);
        if (command == "load" && argc == 3) return runLoad(argv[2]);
#ifdef ERA_A_HAS_SEARCH
        if (command == "search" && argc == 4) return runSearch(argv[2], argv[3]);
#endif
    } catch (const std::exception& error) {
        std::cerr << "error: " << error.what() << "\n";
        return 1;
    }
    std::cerr << "usage: " << argv[0] << " index <docs_dir> <snapshot_out> | load <snapshot>"
#ifdef ERA_A_HAS_SEARCH
              << " | search <snapshot> <query>"
#endif
              << "\n";
    return 2;
}
