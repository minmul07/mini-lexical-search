// Scope (6ff6c97, 97ac584): tui::run keeps the viewer in a local std::optional<ViewerView> inside a
// ScreenInteractive loop, so this drives the exported ViewerView plus a copy of tui.cpp's viewer
// geometry and Renderer branch into an off-screen ftxui::Screen (no terminal output, no copy notice).
// open_ms = readDocumentLines (SearchApplication::readFile minus its session lookup) + open + layout
// + first frame. pgdn_ms/pgup_ms = mean per press of handleEvent(PageDown/PageUp) + re-render.
// usage: viewer <file> <rows> <cols> [line=1] [query=section]
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <exception>
#include <iomanip>
#include <iostream>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "ftxui.hpp"
#include "mini_lexical_search/infrastructure/document_io.hpp"
#include "mini_lexical_search/presentation/tui/result_view.hpp"
#include "mini_lexical_search/presentation/tui/viewer_view.hpp"

namespace {
using namespace mini_lexical_search;
using namespace mini_lexical_search::tui;
using Clock = std::chrono::steady_clock;

constexpr int kPresses = 200;

double millisecondsSince(Clock::time_point started) {
    return std::chrono::duration<double, std::milli>(Clock::now() - started).count();
}

void print(const char* key, double milliseconds) {
    std::cout << key << '=' << std::fixed << std::setprecision(3) << milliseconds << '\n';
}

// Same element tree as the viewer branch of tui.cpp's Renderer (copy notice omitted: no status).
ftxui::Element viewerElement(const ViewerView& viewer, int areaWidth) {
    ftxui::Elements column{
        ftxui::text(clipped("[" + viewer.path() + "]", areaWidth)) | ftxui::bold};
    if (!viewer.notice().empty())
        column.push_back(ftxui::text(clipped(viewer.notice(), areaWidth)) | ftxui::dim);
    ftxui::Elements visible;
    for (const auto& row : viewer.visibleRows()) {
        ftxui::Elements fragments;
        for (const auto& fragment : row) {
            auto part = ftxui::text(fragment.text);
            if (fragment.highlighted)
                part |= ftxui::bgcolor(ftxui::Color::RGB(60, 70, 80)) |
                        ftxui::color(ftxui::Color::White);
            if (fragment.selected) part |= ftxui::inverted;
            fragments.push_back(std::move(part));
        }
        visible.push_back(ftxui::hbox(std::move(fragments)));
    }
    column.push_back(ftxui::vbox(std::move(visible)) |
                     ftxui::size(ftxui::HEIGHT, ftxui::EQUAL, viewer.height()) |
                     ftxui::size(ftxui::WIDTH, ftxui::EQUAL, areaWidth));
    column.push_back(ftxui::text(clipped(viewer.footer(), areaWidth)) | ftxui::dim);
    auto page = ftxui::hbox({ftxui::text("  "), ftxui::vbox(std::move(column)), ftxui::filler()});
    return ftxui::bgcolor(ftxui::Color::RGB(0, 0, 0), std::move(page));
}

// First original line number printed in the gutter of the rendered body, 0 if none.
// The gutter starts after the 2-cell page margin and the 2-cell target marker.
std::size_t firstVisibleLine(const ftxui::Screen& screen, const ViewerView& viewer,
                             std::size_t lineCount) {
    const int top = 1 + (viewer.notice().empty() ? 0 : 1);
    const int digits = static_cast<int>(std::to_string(lineCount).size());
    for (int y = top; y < top + viewer.height() && y < screen.dimy(); ++y) {
        std::size_t number = 0;
        for (int x = 4; x < 4 + digits && x < screen.dimx(); ++x) {
            const auto& cell = screen.PixelAt(x, y).character;
            if (cell.size() == 1 && cell[0] >= '0' && cell[0] <= '9')
                number = number * 10 + static_cast<std::size_t>(cell[0] - '0');
        }
        if (number != 0) return number;
    }
    return 0;
}

int runViewer(const std::string& file, int rows, int cols, std::uint32_t line,
              const std::string& query) {
    ftxui::Screen screen(cols, rows);
    std::optional<ViewerView> viewer;
    int areaWidth = 1;
    // tui.cpp geometry() with Terminal::Size() replaced by rows x cols.
    const auto geometry = [&] {
        areaWidth = std::max(1, cols - 4);
        viewer->layout(areaWidth, std::max(1, rows - 2 - !viewer->notice().empty()));
    };
    // One ScreenInteractive frame minus terminal output. The press loop clears the screen
    // before each frame so the last frame stays readable for the parity check.
    const auto frame = [&] {
        geometry();
        ftxui::Render(screen, viewerElement(*viewer, areaWidth));
    };

    const auto opened = Clock::now();
    Document document{};
    document.path = file;
    std::vector<std::string> lines;
    readDocumentLines(document, [&](std::uint32_t, const std::string& text) {
        lines.push_back(text);
    });
    const auto lineCount = lines.size();
    viewer.emplace();
    viewer->open(file, std::move(lines), line, query);
    geometry();
    frame();
    const double openMs = millisecondsSince(opened);
    if (!viewer->notice().empty()) std::cerr << "notice: " << viewer->notice() << '\n';

    const auto press = [&](const ftxui::Event& key) {
        const auto started = Clock::now();
        for (int i = 0; i < kPresses; ++i) {
            screen.Clear();
            geometry();
            viewer->handleEvent(key);
            frame();
        }
        return millisecondsSince(started) / kPresses;
    };
    const double pgdnMs = press(ftxui::Event::PageDown);
    const auto pgdnLine = firstVisibleLine(screen, *viewer, lineCount);
    const double pgupMs = press(ftxui::Event::PageUp);
    const auto pgupLine = firstVisibleLine(screen, *viewer, lineCount);

    std::cout << "lines=" << lineCount << '\n';
    std::cout << "presses=" << kPresses << '\n';
    print("open_ms", openMs);
    print("pgdn_ms", pgdnMs);
    print("pgup_ms", pgupMs);
    // Parity checks: first gutter line number on screen after the PgDn and PgUp runs.
    std::cout << "pgdn_line=" << pgdnLine << '\n';
    std::cout << "pgup_line=" << pgupLine << '\n';
    return 0;
}

int usage() {
    std::cerr << "usage: viewer <file> <rows> <cols> [line=1] [query=section]\n";
    return 2;
}

}  // namespace

int main(int argc, char** argv) {
    try {
        const std::vector<std::string> args(argv + 1, argv + argc);
        if (args.size() < 4 || args.size() > 6 || args[0] != "viewer") return usage();
        const int rows = std::stoi(args[2]);
        const int cols = std::stoi(args[3]);
        const auto line = args.size() > 4 ? static_cast<std::uint32_t>(std::stoul(args[4])) : 1U;
        const std::string query = args.size() > 5 ? args[5] : "section";
        if (rows < 4 || cols < 8) return usage();
        return runViewer(args[1], rows, cols, line, query);
    } catch (const std::exception& error) {
        std::cerr << "error: " << error.what() << '\n';
        return 1;
    }
}
