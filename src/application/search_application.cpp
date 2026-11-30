#include "mini_lexical_search/application/search_application.hpp"

#include <chrono>
#include <exception>
#include <sstream>
#include <stdexcept>
#include <utility>

#include "mini_lexical_search/application/log.hpp"
#include "mini_lexical_search/infrastructure/index_storage.hpp"

namespace mini_lexical_search {
namespace {

using Clock = std::chrono::steady_clock;

std::int64_t elapsedMicroseconds(Clock::time_point start) {
    return std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - start).count();
}

void logIndexResult(std::int64_t metadataUs, std::int64_t tokenizeUs,
                    const IndexStats& stats, bool initialized) {
    std::ostringstream line;
    line << "index metadata (" << formatElapsedMilliseconds(metadataUs)
         << " ms) tokenization (" << formatElapsedMilliseconds(tokenizeUs) << " ms) "
         << stats.notUpdated << " not updated, " << stats.updated << " updated, " << stats.added
         << " added, " << stats.deleted << " deleted";
    if (initialized) {
        line << " INDEX_INITIALIZED";
    } else if (stats.added || stats.updated || stats.deleted) {
        line << " INDEX_UPDATED";
    } else {
        line << " INDEX_NOT_UPDATED";
    }
    appendLog(line.str());
}

void logIndexFailed(const std::exception& error) {
    appendLog(std::string("index failed: ") + error.what());
}

}  // namespace

bool SearchApplication::ready() const { return ready_; }
const std::string& SearchApplication::loadError() const { return loadError_; }
const std::filesystem::path& SearchApplication::snapshotPath() const { return snapshotPath_; }

void SearchApplication::requireReady() const {
    if (!ready_) {
        throw std::runtime_error("index snapshot is not loaded; fix or remove " + snapshotPath_.string());
    }
}

IndexUpdate SearchApplication::index(const std::filesystem::path& directory,
                                      const IndexProgressCallback& progress) {
    clearSearch();
    documents_.clear();
    requireReady();
    try {
        const auto notify = [&](const IndexProgress& event) {
            if (progress) progress(event);
        };
        notify({IndexStage::MetadataStarted, 0, {}, {}, 0, 0});
        const auto metadataStarted = Clock::now();
        auto work = prepareIndex(directory, snapshot_.documents,
                                 [&](std::size_t completed, std::size_t total) {
                                     notify({IndexStage::MetadataProgress, 0, {}, {}, completed, total});
                                 });
        const auto metadataUs = elapsedMicroseconds(metadataStarted);
        notify({IndexStage::MetadataCompleted, metadataUs, work.stats, {}, 0, 0});

        notify({IndexStage::TokenizationStarted, 0, {}, {}, 0, work.toTokenize.size()});
        const auto tokenizeStarted = Clock::now();
        const auto tokens = applyIndexWork(
            work, snapshot_.index, tokenizer_,
            [&](std::size_t completed, std::size_t total) {
                notify({IndexStage::TokenizationProgress, 0, {}, {}, completed, total});
            });
        const auto tokenizeUs = work.toTokenize.empty() ? 0 : elapsedMicroseconds(tokenizeStarted);
        const auto root = std::filesystem::absolute(directory).lexically_normal();
        const bool initialized = snapshot_.root.empty() ||
                                 (snapshot_.documents.empty() && work.stats.added > 0);
        const bool save = work.changed || root != snapshot_.root;
        try {
            notify({IndexStage::TokenizationCompleted, tokenizeUs, {}, tokens, 0, 0});
            if (save) {
                notify({IndexStage::SaveStarted, 0, {}, {}, 0, 0});
                const auto saveStarted = Clock::now();
                commitIndexSnapshot(std::move(work.documents), root, snapshot_, snapshotPath_);
                notify({IndexStage::SaveCompleted, elapsedMicroseconds(saveStarted), {}, {}, 0, 0});
            }
        } catch (...) {
            // posting 재구축 후 저장 전에 콜백이 실패할 수 있다.
            // 저장 실패 시 commitIndexSnapshot과 동일하게 상태를 복구한다.
            try {
                snapshot_ = loadIndexSnapshot(snapshotPath_);
            } catch (...) {
                snapshot_ = IndexSnapshot{};
            }
            throw;
        }
        logIndexResult(metadataUs, tokenizeUs, work.stats, initialized);
        return {work.stats, tokens};
    } catch (const std::exception& error) {
        logIndexFailed(error);
        throw;
    } catch (...) {
        appendLog("index failed");
        throw;
    }
}

IndexUpdate SearchApplication::rebuildIndex(const std::filesystem::path& directory,
                                            const IndexProgressCallback& progress) {
    clearSearch();
    documents_.clear();
    IndexSnapshot rebuilt;
    try {
        const auto notify = [&](const IndexProgress& event) {
            if (progress) progress(event);
        };
        notify({IndexStage::MetadataStarted, 0, {}, {}, 0, 0});
        const auto metadataStarted = Clock::now();
        auto work = prepareIndex(directory, std::vector<Document>{},
                                 [&](std::size_t completed, std::size_t total) {
                                     notify({IndexStage::MetadataProgress, 0, {}, {}, completed, total});
                                 });
        const auto metadataUs = elapsedMicroseconds(metadataStarted);
        notify({IndexStage::MetadataCompleted, metadataUs, work.stats, {}, 0, 0});

        notify({IndexStage::TokenizationStarted, 0, {}, {}, 0, work.toTokenize.size()});
        const auto tokenizeStarted = Clock::now();
        const auto tokens = applyIndexWork(
            work, rebuilt.index, tokenizer_,
            [&](std::size_t completed, std::size_t total) {
                notify({IndexStage::TokenizationProgress, 0, {}, {}, completed, total});
            });
        const auto tokenizeUs = work.toTokenize.empty() ? 0 : elapsedMicroseconds(tokenizeStarted);
        notify({IndexStage::TokenizationCompleted, tokenizeUs, {}, tokens, 0, 0});
        notify({IndexStage::SaveStarted, 0, {}, {}, 0, 0});
        const auto saveStarted = Clock::now();
        commitIndexSnapshot(std::move(work.documents), std::filesystem::absolute(directory).lexically_normal(),
                            rebuilt, snapshotPath_);
        notify({IndexStage::SaveCompleted, elapsedMicroseconds(saveStarted), {}, {}, 0, 0});
        logIndexResult(metadataUs, tokenizeUs, work.stats, /*initialized=*/true);
        snapshot_ = std::move(rebuilt);
        ready_ = true;
        loadError_.clear();
        return {work.stats, tokens};
    } catch (const std::exception& error) {
        logIndexFailed(error);
        throw;
    } catch (...) {
        appendLog("index failed");
        throw;
    }
}

}  // namespace mini_lexical_search
