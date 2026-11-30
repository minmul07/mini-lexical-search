// first_* = SearchApplication::search: the first page (files until the page shows >= 50 matching lines, up to 10 per file, lines read from disk); all_* = visitAllResults: every matching file and every matching line, read from disk, counted in callbacks.
//
// Milestone harness for the paged-results era: ee886d2, 6ff6c97, 97ac584, b858128, ecdd54e, 2ecc351,
// 0b5438d, 651da39. One file serves all eight; the API differs only in defaulted progress parameters.
//
//   era_c index   <docs_dir> <snapshot_out>
//   era_c load    <snapshot>
//   era_c search  <snapshot> <query>
//   era_c reindex <docs_dir> <existing_snapshot>
//
// index runs updateIndexSnapshot on an empty snapshot (scan + hash + tokenize + build + first save).
// search and reindex load through the SearchApplication constructor; reindex then calls
// SearchApplication::index, the call /index makes, which saves only when the document table or
// root changed. Both append a line to ./.data/log.log in the working directory, as the app does.

#include <algorithm>
#include <cstdlib>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>

#include "mini_lexical_search/application/indexer.hpp"
#include "mini_lexical_search/application/search_application.hpp"
#include "mini_lexical_search/infrastructure/index_storage.hpp"

using namespace mini_lexical_search;
namespace fs = std::filesystem;

namespace {

template <class Operation>
double measure(Operation&& operation) {
    const auto start = std::chrono::steady_clock::now();
    operation();
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
}

void printMs(const char* key, double ms) {
    std::cout << key << '=' << std::fixed << std::setprecision(3) << ms << '\n';
}

void print(const char* key, std::uint64_t value) { std::cout << key << '=' << value << '\n'; }

void requireSnapshot(const fs::path& path) {
    // loadIndexSnapshot treats a missing file as an empty index, which would benchmark nothing.
    if (!fs::is_regular_file(path)) throw std::runtime_error("snapshot does not exist: " + path.string());
}

std::uint64_t lineRefs(const InvertedIndex& index) {
    std::uint64_t total = 0;
    for (const auto& [term, list] : index.postings())
        for (const auto& posting : list) total += posting.lines.size();
    return total;
}

void requireSamePostings(const IndexSnapshot& built, const IndexSnapshot& loaded) {
    if (built.documents.size() != loaded.documents.size() ||
        built.index.termCount() != loaded.index.termCount())
        throw std::runtime_error("round trip: document or term count differs");
    for (const auto& [term, expected] : built.index.postings()) {
        const auto* actual = loaded.index.find(term);
        if (!actual || actual->size() != expected.size())
            throw std::runtime_error("round trip: posting list differs for " + term);
        for (std::size_t i = 0; i < expected.size(); ++i) {
            const auto& a = expected[i];
            const auto& b = (*actual)[i];
            if (a.documentId != b.documentId || a.termFrequency != b.termFrequency || !std::ranges::equal(a.lines, b.lines))
                throw std::runtime_error("round trip: posting differs for " + term);
        }
    }
}

void runIndex(const fs::path& docs, const fs::path& out) {
    if (fs::exists(out)) throw std::runtime_error("snapshot_out must not exist: " + out.string());
    IndexSnapshot snapshot;
    SimpleTokenizer tokenizer;
    const double indexMs = measure([&] { updateIndexSnapshot(docs, snapshot, out, tokenizer); });
    requireSnapshot(out);
    const double saveMs = measure([&] { saveIndexSnapshot(snapshot, out); });
    printMs("index_ms", indexMs);
    printMs("save_ms", saveMs);
    print("documents", snapshot.documents.size());
    print("terms", snapshot.index.termCount());
    print("postings", snapshot.index.postingCount());
    print("line_refs", lineRefs(snapshot.index));
    // 재로드는 최대 RSS를 부풀리므로 측정 실행에서는 BENCH_NO_ROUNDTRIP으로 생략한다.
    if (std::getenv("BENCH_NO_ROUNDTRIP")) return;
    requireSamePostings(snapshot, loadIndexSnapshot(out));
    print("roundtrip_ok", 1);
}

void runLoad(const fs::path& path) {
    requireSnapshot(path);
    IndexSnapshot snapshot;
    const double loadMs = measure([&] { snapshot = loadIndexSnapshot(path); });
    printMs("load_ms", loadMs);
    print("documents", snapshot.documents.size());
    print("terms", snapshot.index.termCount());
}

// The constructor is the app's own load path: loadIndexSnapshot plus one log line.
double loadApplication(std::optional<SearchApplication>& app, const fs::path& path) {
    requireSnapshot(path);
    const double ms = measure([&] { app.emplace(path); });
    if (!app->ready()) throw std::runtime_error("load failed: " + app->loadError());
    return ms;
}

void runSearch(const fs::path& path, const std::string& query) {
    std::optional<SearchApplication> app;
    const double loadMs = loadApplication(app, path);

    SearchPage page;
    const double firstMs = measure([&] { page = app->search(query); });
    std::uint64_t firstRows = 0;
    for (const auto& file : page.files) firstRows += file.lines.size();
    const std::uint64_t firstFiles = page.files.size();
    page = {};
    app->clearSearch();

    std::uint64_t files = 0, rows = 0, warnings = 0;
    const double allMs = measure([&] {
        app->visitAllResults(query, [&](const SearchResult&) { ++files; },
                             [&](const MatchingLine&) { ++rows; },
                             [&](const std::string&) { ++warnings; });
    });

    printMs("load_ms", loadMs);
    printMs("first_ms", firstMs);
    print("first_files", firstFiles);
    print("first_rows", firstRows);
    printMs("all_ms", allMs);
    print("files", files);
    print("rows", rows);
    print("warnings", warnings);
}

void runReindex(const fs::path& docs, const fs::path& path) {
    std::optional<SearchApplication> app;
    const double loadMs = loadApplication(app, path);
    const auto writtenBefore = fs::last_write_time(path);

    // Stage times are the app's own IndexProgress measurements; tokenize is 0 when nothing changed.
    std::int64_t metadataUs = 0, tokenizeUs = 0;
    const auto progress = [&](const IndexProgress& event) {
        if (event.stage == IndexStage::MetadataCompleted) metadataUs = event.elapsedMicroseconds;
        if (event.stage == IndexStage::TokenizationCompleted) tokenizeUs = event.elapsedMicroseconds;
    };
    IndexUpdate update;
    const double reindexMs = measure([&] { update = app->index(docs, progress); });
    // Every save replaces the file through a staged rename, so an unchanged mtime means no save.
    const bool saved = fs::last_write_time(path) != writtenBefore;

    printMs("load_ms", loadMs);
    printMs("reindex_ms", reindexMs);
    printMs("metadata_ms", metadataUs / 1000.0);
    printMs("tokenize_ms", tokenizeUs / 1000.0);
    print("saved", saved);
    print("not_updated", update.metadata.notUpdated);
    print("updated", update.metadata.updated);
    print("added", update.metadata.added);
    print("deleted", update.metadata.deleted);
    print("tokenized_documents", update.tokens.documents);
    print("tokenized_tokens", update.tokens.tokens);
}

}  // namespace

int main(int argc, char** argv) {
    try {
        const std::string command = argc > 1 ? argv[1] : "";
        if (command == "index" && argc == 4) runIndex(argv[2], argv[3]);
        else if (command == "load" && argc == 3) runLoad(argv[2]);
        else if (command == "search" && argc == 4) runSearch(argv[2], argv[3]);
        else if (command == "reindex" && argc == 4) runReindex(argv[2], argv[3]);
        else {
            std::cerr << "usage: era_c index <docs_dir> <snapshot_out> | load <snapshot> | "
                         "search <snapshot> <query> | reindex <docs_dir> <existing_snapshot>\n";
            return 2;
        }
    } catch (const std::exception& error) {
        std::cerr << "error: " << error.what() << '\n';
        return 1;
    }
    return 0;
}
