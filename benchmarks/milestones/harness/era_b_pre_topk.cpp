// first_* = all_* = every matching document in documentId order with every matching line read from disk: the CLI's one search(query, 0) call, timed once and printed under both prefixes.
//
// Issue #20 harness for a0f30c9: layered SearchApplication before TF Top-K, old query syntax
// (`tax AND income`). Later commits of the era use era_b.cpp. No `topk` subcommand here.
//
//   index  <docs_dir> <snapshot_out>
//   load   <snapshot>
//   search <snapshot> <query>
//
// Output is key=value lines on stdout, printed only on success. Errors go to stderr with exit 1.
// *_peak_rss_kib is VmHWM right after that step, because the untimed roundtrip reload raises
// the process-wide max RSS that /usr/bin/time reports.

#include <chrono>
#include <cstdlib>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "mini_lexical_search/application/indexer.hpp"
#include "mini_lexical_search/application/search_application.hpp"
#include "mini_lexical_search/infrastructure/index_storage.hpp"

namespace fs = std::filesystem;
using namespace mini_lexical_search;
using Clock = std::chrono::steady_clock;

namespace {

// The CLI calls search(arguments, kMaxMatchingLines = 0).
constexpr std::size_t kCliMaxMatchingLines = 0;

std::string milliseconds(Clock::duration elapsed) {
    std::ostringstream text;
    text << std::fixed << std::setprecision(3)
         << std::chrono::duration<double, std::milli>(elapsed).count();
    return text.str();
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
    // save) on a snapshot this harness can inspect.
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
    // SearchApplication's constructor is this call plus a status label.
    const auto started = Clock::now();
    const auto snapshot = loadIndexSnapshot(path);
    out << "load_ms=" << milliseconds(Clock::now() - started) << '\n'
        << "documents=" << snapshot.documents.size() << '\n'
        << "terms=" << snapshot.index.termCount() << '\n';
}

void runSearch(const fs::path& path, const std::string& query, std::ostream& out) {
    requireFile(path);
    auto started = Clock::now();
    SearchApplication application(path);
    out << "load_ms=" << milliseconds(Clock::now() - started) << '\n';
    if (!application.ready()) throw std::runtime_error("load failed: " + application.loadError());

    started = Clock::now();
    const auto results = application.search(query, kCliMaxMatchingLines);
    const auto elapsed = milliseconds(Clock::now() - started);
    std::size_t files = 0;
    std::uint64_t rows = 0;
    std::size_t warnings = 0;
    for (const auto& result : results) {
        ++files;
        rows += result.lines.size();
        if (!result.warning.empty()) ++warnings;
    }
    out << "first_ms=" << elapsed << '\n'
        << "first_files=" << files << '\n'
        << "first_rows=" << rows << '\n'
        << "first_peak_rss_kib=" << peakRssKib() << '\n'
        << "all_ms=" << elapsed << '\n'
        << "files=" << files << '\n'
        << "rows=" << rows << '\n'
        << "warnings=" << warnings << '\n';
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
        } else {
            std::cerr << "usage: " << argv[0]
                      << " index <docs_dir> <snapshot_out> | load <snapshot> | search <snapshot> <query>\n";
            return 2;
        }
    } catch (const std::exception& error) {
        std::cerr << "error: " << error.what() << '\n';
        return 1;
    }
    std::cout << out.str();
    return 0;
}
