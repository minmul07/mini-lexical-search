// Scope (651da39): index_all_* = SearchApplication::visitAllResults over every matching file and
// line (matched lines read from disk); naive_* = collectDocumentPaths + readDocumentLines of every
// document + SimpleTokenizer on every line, with no snapshot. Both use parseQuery and the PRD rule:
// documents match per term at document level (AND: every term somewhere in the file), and each
// matching document returns every line that contains any query term.
// usage: naive <docs_dir> <snapshot> <query>
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

#include "mini_lexical_search/application/search_application.hpp"
#include "mini_lexical_search/domain/query_processor.hpp"
#include "mini_lexical_search/domain/tokenizer.hpp"
#include "mini_lexical_search/infrastructure/document_io.hpp"

namespace {
using namespace mini_lexical_search;
using Clock = std::chrono::steady_clock;

// One matching file: path relative to the indexing root, its matching line numbers in
// ascending order, and the byte count of those lines (trailing CR removed) as a content check.
struct FileRows {
    std::string path;
    std::vector<std::uint32_t> lines;
    std::uint64_t bytes = 0;
};

double millisecondsSince(Clock::time_point started) {
    return std::chrono::duration<double, std::milli>(Clock::now() - started).count();
}

void print(const char* key, double milliseconds) {
    std::cout << key << '=' << std::fixed << std::setprecision(3) << milliseconds << '\n';
}

std::size_t rowCount(const std::vector<FileRows>& files) {
    std::size_t rows = 0;
    for (const auto& file : files) rows += file.lines.size();
    return rows;
}

std::size_t textBytes(const std::string& line) {
    return !line.empty() && line.back() == '\r' ? line.size() - 1 : line.size();
}

std::vector<FileRows> naiveSearch(const std::filesystem::path& directory, const std::string& text) {
    SimpleTokenizer tokenizer;
    const auto query = parseQuery(text, tokenizer);
    // Same root and path normalization as indexing (absolute + lexically_normal).
    const auto root = std::filesystem::absolute(directory).lexically_normal();
    std::vector<FileRows> result;
    std::vector<char> present(query.terms.size());
    for (const auto& path : collectDocumentPaths(directory)) {
        std::fill(present.begin(), present.end(), 0);
        FileRows file;
        Document document{};
        document.path = path.generic_string();
        readDocumentLines(document, [&](std::uint32_t number, const std::string& line) {
            bool hit = false;
            for (const auto& token : tokenizer.tokenize(line)) {
                const auto term = std::find(query.terms.begin(), query.terms.end(), token);
                if (term == query.terms.end()) continue;
                present[static_cast<std::size_t>(term - query.terms.begin())] = 1;
                hit = true;
            }
            if (!hit) return;
            file.lines.push_back(number);
            file.bytes += textBytes(line);
        });
        const bool matches = query.mode == QueryMode::And
            ? std::all_of(present.begin(), present.end(), [](char seen) { return seen != 0; })
            : std::any_of(present.begin(), present.end(), [](char seen) { return seen != 0; });
        if (!matches) continue;
        file.path = path.lexically_relative(root).generic_string();
        result.push_back(std::move(file));
    }
    return result;
}

// Prints up to 10 differences to stderr. Returns true when both sets are identical.
bool sameRows(std::vector<FileRows> indexed, std::vector<FileRows> naive) {
    const auto byPath = [](const FileRows& a, const FileRows& b) { return a.path < b.path; };
    std::sort(indexed.begin(), indexed.end(), byPath);
    std::sort(naive.begin(), naive.end(), byPath);
    int reported = 0;
    const auto report = [&](const std::string& message) {
        if (reported++ < 10) std::cerr << "mismatch: " << message << '\n';
    };
    std::size_t i = 0, j = 0;
    while (i < indexed.size() || j < naive.size()) {
        if (j == naive.size() || (i < indexed.size() && indexed[i].path < naive[j].path)) {
            report("file only in index: " + indexed[i++].path);
        } else if (i == indexed.size() || naive[j].path < indexed[i].path) {
            report("file only in naive: " + naive[j++].path);
        } else {
            const auto& a = indexed[i++];
            const auto& b = naive[j++];
            const auto diff = std::mismatch(a.lines.begin(), a.lines.end(), b.lines.begin(),
                                            b.lines.end());
            if (diff.first != a.lines.end() || diff.second != b.lines.end()) {
                report(a.path + " first differing line index=" +
                       (diff.first == a.lines.end() ? "-" : std::to_string(*diff.first)) +
                       " naive=" + (diff.second == b.lines.end() ? "-" : std::to_string(*diff.second)));
            } else if (a.bytes != b.bytes) {
                report(a.path + " same lines but text bytes index=" + std::to_string(a.bytes) +
                       " naive=" + std::to_string(b.bytes));
            }
        }
    }
    return reported == 0;
}

int runNaive(const std::filesystem::path& directory, const std::filesystem::path& snapshot,
             const std::string& query) {
    // A missing snapshot loads as an empty index, which would mask a wrong path.
    if (!std::filesystem::exists(snapshot)) throw std::runtime_error("no snapshot: " + snapshot.string());

    const auto loaded = Clock::now();
    SearchApplication application(snapshot);
    const double loadMs = millisecondsSince(loaded);
    if (!application.ready()) throw std::runtime_error("load failed: " + application.loadError());

    std::vector<FileRows> indexed;
    std::size_t warnings = 0;
    const auto traversed = Clock::now();
    application.visitAllResults(query,
        [&](const SearchResult& group) { indexed.push_back({group.relativePath, {}, 0}); },
        [&](const MatchingLine& line) {
            indexed.back().lines.push_back(line.number);
            indexed.back().bytes += line.text.size();
        },
        [&](const std::string& warning) {
            ++warnings;
            std::cerr << "warning: " << warning << '\n';
        });
    const double indexAllMs = millisecondsSince(traversed);

    const auto scanned = Clock::now();
    const auto naive = naiveSearch(directory, query);
    const double naiveMs = millisecondsSince(scanned);

    print("load_ms", loadMs);
    print("index_all_ms", indexAllMs);
    std::cout << "files=" << indexed.size() << '\n';
    std::cout << "rows=" << rowCount(indexed) << '\n';
    std::cout << "warnings=" << warnings << '\n';
    print("naive_ms", naiveMs);
    std::cout << "naive_files=" << naive.size() << '\n';
    std::cout << "naive_rows=" << rowCount(naive) << '\n';
    if (!sameRows(std::move(indexed), naive)) return 1;
    std::cout << "match=1\n";
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    try {
        const std::vector<std::string> args(argv + 1, argv + argc);
        if (args.size() != 4 || args[0] != "naive") {
            std::cerr << "usage: naive <docs_dir> <snapshot> <query>\n";
            return 2;
        }
        return runNaive(args[1], args[2], args[3]);
    } catch (const std::exception& error) {
        std::cerr << "error: " << error.what() << '\n';
        return 1;
    }
}
