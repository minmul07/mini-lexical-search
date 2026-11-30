// first_* = Top-10 documents by TF score with every matching line of those 10 read from disk (the CLI's search(query, 0)); all_* = every matching document and line read from disk (search(query, 0, SIZE_MAX)).
//
// Issue #20 harness for 568e1f5, 59b8511, 13824f5, c2ef15e, 11f8cbc, 40105ac:
// layered SearchApplication with TF Top-K, old query syntax (`tax AND income`).
// a0f30c9 has no Top-K and uses era_b_pre_topk.cpp.
//
//   index  <docs_dir> <snapshot_out>
//   load   <snapshot>
//   search <snapshot> <query>
//   topk   <snapshot> <query>
//
// Output is key=value lines on stdout, printed only on success. Errors go to stderr with exit 1.
// *_peak_rss_kib is VmHWM right after that step, because later untimed work (the roundtrip
// reload, the all_* traversal) raises the process-wide max RSS that /usr/bin/time reports.

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "mini_lexical_search/application/indexer.hpp"
#include "mini_lexical_search/application/search_application.hpp"
#include "mini_lexical_search/domain/query_processor.hpp"
#include "mini_lexical_search/domain/top_k.hpp"
#include "mini_lexical_search/infrastructure/index_storage.hpp"

namespace fs = std::filesystem;
using namespace mini_lexical_search;
using Clock = std::chrono::steady_clock;

namespace {

// The CLI calls search(arguments, kMaxMatchingLines = 0) and keeps the default topK = 10.
constexpr std::size_t kCliMaxMatchingLines = 0;
constexpr std::size_t kCliTopK = 10;
constexpr std::size_t kSelectionBatch = 1000;
constexpr auto kSelectionBudget = std::chrono::milliseconds(200);

std::string milliseconds(std::chrono::duration<double, std::milli> elapsed, int decimals = 3) {
    std::ostringstream text;
    text << std::fixed << std::setprecision(decimals) << elapsed.count();
    return text.str();
}

// Six decimals: one selection takes far less than a millisecond.
std::string perCallMilliseconds(Clock::duration total, std::size_t repeats) {
    return milliseconds(std::chrono::duration<double, std::milli>(total) / static_cast<double>(repeats), 6);
}

std::uint64_t peakRssKib() {
    std::ifstream status("/proc/self/status");
    for (std::string line; std::getline(status, line);) {
        if (line.rfind("VmHWM:", 0) == 0) return std::stoull(line.substr(6));
    }
    throw std::runtime_error("VmHWM missing from /proc/self/status");
}

void requireFile(const fs::path& path) {
    if (!fs::is_regular_file(path)) throw std::runtime_error("no snapshot file: " + path.string());
}

void requireSameSnapshot(const IndexSnapshot& built, const IndexSnapshot& loaded) {
    if (built.documents.size() != loaded.documents.size()) {
        throw std::runtime_error("roundtrip: document count differs");
    }
    for (std::size_t i = 0; i < built.documents.size(); ++i) {
        const auto& a = built.documents[i];
        const auto& b = loaded.documents[i];
        if (a.id != b.id || a.path != b.path || a.title != b.title ||
            a.tokenCount != b.tokenCount || a.hash != b.hash) {
            throw std::runtime_error("roundtrip: document differs: " + a.path);
        }
    }
    if (built.index.termCount() != loaded.index.termCount()) {
        throw std::runtime_error("roundtrip: term count differs");
    }
    for (const auto& [term, postings] : built.index.postings()) {
        const auto* other = loaded.index.find(term);
        if (!other || other->size() != postings.size()) {
            throw std::runtime_error("roundtrip: posting list differs for term " + term);
        }
        for (std::size_t i = 0; i < postings.size(); ++i) {
            const auto& a = postings[i];
            const auto& b = (*other)[i];
            if (a.documentId != b.documentId || a.termFrequency != b.termFrequency ||
                a.lines != b.lines) {
                throw std::runtime_error("roundtrip: posting differs for term " + term);
            }
        }
    }
}

void runIndex(const fs::path& directory, const fs::path& output, std::ostream& out) {
    if (fs::exists(output)) throw std::runtime_error("snapshot_out exists: " + output.string());

    // Same pipeline as SearchApplication::index on a fresh app (prepare, tokenize, merge,
    // save), minus its log line from 59b8511 on, on a snapshot this harness can inspect.
    IndexSnapshot built;
    SimpleTokenizer tokenizer;
    auto started = Clock::now();
    updateIndexSnapshot(directory, built, output, tokenizer);
    out << "index_ms=" << milliseconds(Clock::now() - started) << '\n';
    out << "index_peak_rss_kib=" << peakRssKib() << '\n';
    if (!fs::is_regular_file(output)) throw std::runtime_error("index wrote no snapshot");

    const fs::path resave = output.string() + ".resave";
    started = Clock::now();
    saveIndexSnapshot(built.documents, built.index, resave);
    out << "save_ms=" << milliseconds(Clock::now() - started) << '\n';
    fs::remove(resave);

    std::uint64_t lineRefs = 0;
    for (const auto& [term, postings] : built.index.postings()) {
        for (const auto& posting : postings) lineRefs += posting.lines.size();
    }
    out << "documents=" << built.documents.size() << '\n'
        << "terms=" << built.index.termCount() << '\n'
        << "postings=" << built.index.postingCount() << '\n'
        << "line_refs=" << lineRefs << '\n';

    // 재로드는 최대 RSS를 부풀리므로 측정 실행에서는 BENCH_NO_ROUNDTRIP으로 생략한다.
    if (std::getenv("BENCH_NO_ROUNDTRIP")) return;
    requireSameSnapshot(built, loadIndexSnapshot(output));
    out << "roundtrip_ok=1\n";
}

void runLoad(const fs::path& path, std::ostream& out) {
    requireFile(path);
    // SearchApplication's constructor is this call plus a status label and,
    // from 59b8511 on, one log line.
    const auto started = Clock::now();
    const auto snapshot = loadIndexSnapshot(path);
    out << "load_ms=" << milliseconds(Clock::now() - started) << '\n'
        << "documents=" << snapshot.documents.size() << '\n'
        << "terms=" << snapshot.index.termCount() << '\n';
}

struct Shown {
    std::size_t files = 0;
    std::uint64_t rows = 0;
    std::size_t warnings = 0;
};

Shown countShown(const std::vector<SearchResult>& results) {
    Shown shown;
    for (const auto& result : results) {
        ++shown.files;
        shown.rows += result.lines.size();
        if (!result.warning.empty()) ++shown.warnings;
    }
    return shown;
}

void runSearch(const fs::path& path, const std::string& query, std::ostream& out) {
    requireFile(path);
    auto started = Clock::now();
    SearchApplication application(path);
    out << "load_ms=" << milliseconds(Clock::now() - started) << '\n';
    if (!application.ready()) throw std::runtime_error("load failed: " + application.loadError());

    // 결과 해제는 다음 검색 때 일어나므로 시간을 잰 뒤에 해제한다(era_b_pre_topk와 같은 범위).
    {
        started = Clock::now();
        const auto results = application.search(query, kCliMaxMatchingLines);
        const auto elapsed = milliseconds(Clock::now() - started);
        const auto first = countShown(results);
        out << "first_ms=" << elapsed << '\n'
            << "first_files=" << first.files << '\n'
            << "first_rows=" << first.rows << '\n'
            << "first_peak_rss_kib=" << peakRssKib() << '\n';
    }

    started = Clock::now();
    const auto results = application.search(query, kCliMaxMatchingLines,
                                            std::numeric_limits<std::size_t>::max());
    const auto elapsed = milliseconds(Clock::now() - started);
    const auto all = countShown(results);
    out << "all_ms=" << elapsed << '\n'
        << "files=" << all.files << '\n'
        << "rows=" << all.rows << '\n'
        << "warnings=" << all.warnings << '\n';
}

// Copied from top_k.cpp (anonymous namespace there): score descending, then documentId ascending.
bool ranksAbove(const SearchCandidate& left, const SearchCandidate& right) {
    if (left.score != right.score) return left.score > right.score;
    return left.documentId < right.documentId;
}

// The alternative to the heap: full std::sort by the same order, then keep K.
// Takes candidates by value like selectTopK.
std::vector<SearchCandidate> sortTopK(std::vector<SearchCandidate> candidates, std::size_t k) {
    std::sort(candidates.begin(), candidates.end(), ranksAbove);
    candidates.erase(candidates.begin() + static_cast<std::ptrdiff_t>(std::min(k, candidates.size())),
                     candidates.end());
    return candidates;
}

using Select = std::vector<SearchCandidate> (*)(std::vector<SearchCandidate>, std::size_t);

// Copies are made before the clock starts, so the timed loop holds only the selections.
Clock::duration timeBatch(Select select, const std::vector<SearchCandidate>& ranked,
                          std::uint64_t& checksum) {
    std::vector<std::vector<SearchCandidate>> inputs(kSelectionBatch, ranked);
    const auto started = Clock::now();
    for (auto& input : inputs) {
        const auto top = select(std::move(input), kCliTopK);
        checksum += top.size() + (top.empty() ? 0 : top.front().documentId);
    }
    return Clock::now() - started;
}

bool sameOrder(const std::vector<SearchCandidate>& a, const std::vector<SearchCandidate>& b) {
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](const auto& x, const auto& y) {
        return x.documentId == y.documentId && x.score == y.score;
    });
}

void runTopK(const fs::path& path, const std::string& text, std::ostream& out) {
    requireFile(path);
    const auto snapshot = loadIndexSnapshot(path);
    SimpleTokenizer tokenizer;
    const auto query = parseQuery(text, tokenizer);
    const auto started = Clock::now();
    const auto candidates = QueryProcessor{}.process(query, snapshot.index);
    out << "process_ms=" << milliseconds(Clock::now() - started) << '\n';

    // Selection reads only score and documentId, so repeats run on the same candidates with
    // matchedLines dropped. Deep-copying every line list per repeat would dwarf the selection.
    std::vector<SearchCandidate> ranked;
    ranked.reserve(candidates.size());
    for (const auto& candidate : candidates) ranked.push_back({candidate.documentId, candidate.score, {}});

    const auto shipped = selectTopK(candidates, kCliTopK);
    const auto heap = selectTopK(ranked, kCliTopK);
    const auto sorted = sortTopK(ranked, kCliTopK);
    if (!sameOrder(shipped, heap) || !sameOrder(heap, sorted)) {
        throw std::runtime_error("heap and sort Top-K differ");
    }

    Clock::duration heapTime{};
    Clock::duration sortTime{};
    std::uint64_t heapChecksum = 0;
    std::uint64_t sortChecksum = 0;
    std::size_t repeats = 0;
    while (heapTime < kSelectionBudget || sortTime < kSelectionBudget) {
        heapTime += timeBatch(&selectTopK, ranked, heapChecksum);
        sortTime += timeBatch(&sortTopK, ranked, sortChecksum);
        repeats += kSelectionBatch;
    }
    if (heapChecksum != sortChecksum) throw std::runtime_error("heap and sort Top-K differ in timing loop");

    out << "k=" << kCliTopK << '\n'
        << "candidates=" << candidates.size() << '\n'
        << "heap_ms=" << perCallMilliseconds(heapTime, repeats) << '\n'
        << "sort_ms=" << perCallMilliseconds(sortTime, repeats) << '\n'
        << "repeats=" << repeats << '\n'
        << "same_order=1\n";
}

}  // namespace

int main(int argc, char** argv) {
    const std::vector<std::string> args(argv + 1, argv + argc);
    std::ostringstream out;
    try {
        if (args.size() == 3 && args[0] == "index") {
            runIndex(args[1], args[2], out);
        } else if (args.size() == 2 && args[0] == "load") {
            runLoad(args[1], out);
        } else if (args.size() == 3 && args[0] == "search") {
            runSearch(args[1], args[2], out);
        } else if (args.size() == 3 && args[0] == "topk") {
            runTopK(args[1], args[2], out);
        } else {
            std::cerr << "usage: " << argv[0]
                      << " index <docs_dir> <snapshot_out> | load <snapshot>"
                         " | search <snapshot> <query> | topk <snapshot> <query>\n";
            return 2;
        }
    } catch (const std::exception& error) {
        std::cerr << "error: " << error.what() << '\n';
        return 1;
    }
    std::cout << out.str();
    return 0;
}
