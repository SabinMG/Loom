// Golden-image tests: render scenes with the CPU rasterizer and compare them with the PNGs in
// tests/golden/. After an intended visual change, run with LOOM_UPDATE_GOLDEN=1 to rewrite them,
// and review the new images before committing. Failures write <name>.actual.png and
// <name>.diff.png (red = differing pixels) to the build's golden_out/ directory.

#include <array>
#include <cstdlib>
#include <filesystem>
#include <string>

#include "Harness.hpp"
#include "Raster.hpp"

using namespace loom;

namespace {
constexpr int kTolerance = 8;          ///< per channel, absorbs float differences between compilers
constexpr double kMaxDiffering = 0.0001; ///< share of pixels allowed beyond the tolerance (20 in a 360x560 image)

/// `beforeFrame(i)` runs before each of the frames (0..3), e.g. to press keys.
void checkGolden(const std::string& name, Harness& h, const std::function<void(Context&)>& body, int width, int height,
                 Color clear, const std::function<void(int)>& beforeFrame = {}) {
    h.display = {static_cast<float>(width), static_cast<float>(height)};
    for (int i = 0; i < 3; ++i) { // popups measure, content heights settle
        if (beforeFrame) beforeFrame(i);
        h.frame(body);
    }
    if (beforeFrame) beforeFrame(3);
    const raster::Image actual = raster::render(h.frame(body), width, height, clear);

    const std::filesystem::path golden = std::filesystem::path(LOOM_GOLDEN_DIR) / (name + ".png");
    const std::filesystem::path out = std::filesystem::path(LOOM_GOLDEN_OUT) / name;
    const char* update = std::getenv("LOOM_UPDATE_GOLDEN");
    if ((update && *update && std::string(update) != "0") || !std::filesystem::exists(golden)) {
        const bool existed = std::filesystem::exists(golden);
        REQUIRE(raster::savePng(actual, golden));
        if (!existed && !(update && *update)) FAIL_CHECK("created missing golden image " << golden.string() << "; review it and rerun");
        return;
    }
    raster::Image expected;
    REQUIRE(raster::loadPng(golden, expected));
    const raster::Comparison c = raster::compare(expected, actual, kTolerance);
    const double share = c.sameSize ? static_cast<double>(c.differing) / (width * height) : 1.0;
    if (!c.sameSize || share > kMaxDiffering) {
        raster::savePng(actual, out.string() + ".actual.png");
        if (c.sameSize) raster::savePng(c.diff, out.string() + ".diff.png");
        FAIL_CHECK(name << ": " << c.differing << " pixels differ (max delta " << c.maxDelta << "); see " << out.string()
                        << ".actual.png and .diff.png");
    }
}

/// A representative set of widgets in one window filling the image.
struct WidgetScene {
    bool check = true, toggle = true;
    int radio = 1, choice = 0, segment = 1;
    float slider = 0.4f, drag = 1.25f;
    float position[3] = {1.0f, -2.5f, 0.25f};
    std::string name = "Loom";
    std::string empty;
    void operator()(Context& c, Rect rect) {
        c.setNextWindowRect(rect);
        if (!c.beginWindow("Golden", {.flags = WindowNoMove})) return;
        separatorText(c, "Buttons");
        c.beginRow({1, 1, 1});
        button(c, "Normal");
        button(c, "Primary", {.primary = true});
        button(c, "Disabled", {.enabled = false});
        c.endRow();
        c.beginRow({1, 1});
        checkbox(c, "Check", check);
        toggleSwitch(c, "Toggle", toggle);
        radioButton(c, "One", radio, 0);
        radioButton(c, "Two", radio, 1);
        c.endRow();
        constexpr std::array<std::string_view, 3> segs{"Left", "Mid", "Right"};
        segmented(c, "Align", segs, segment);
        sliderFloat(c, "Slider", slider, 0.0f, 1.0f);
        dragFloat(c, "Drag", drag);
        dragFloat3(c, "Position", position);
        inputText(c, "Name", name);
        inputText(c, "Search", empty, {.hint = "Type here"});
        constexpr std::array<std::string_view, 2> items{"Vulkan", "OpenGL"};
        combo(c, "Renderer", choice, items);
        progressBar(c, 0.62f);
        if (collapsingHeader(c, "Header", true)) {
            if (beginTreeNode(c, "Node", true)) {
                text(c, "Leaf");
                textDim(c, "Dim text");
                endTreeNode(c);
            }
        }
        c.endWindow();
    }
};
} // namespace

TEST_CASE("golden: widgets, dark theme") {
    Harness h;
    WidgetScene s;
    checkGolden("widgets_dark", h, [&](Context& c) { s(c, Rect::xywh(0, 0, 360, 560)); }, 360, 560, Color::hex(0x101114));
}

TEST_CASE("golden: widgets, light theme") {
    Harness h;
    h.ctx->style() = lightStyle();
    WidgetScene s;
    checkGolden("widgets_light", h, [&](Context& c) { s(c, Rect::xywh(0, 0, 360, 560)); }, 360, 560, Color::hex(0xD8DBE0));
}

TEST_CASE("golden: widgets, high-contrast theme") {
    Harness h;
    h.ctx->style() = highContrastStyle();
    WidgetScene s;
    checkGolden("widgets_high_contrast", h, [&](Context& c) { s(c, Rect::xywh(0, 0, 360, 560)); }, 360, 560, Color::hex(0x000000));
}

TEST_CASE("golden: widgets at 2x scale") {
    Harness h;
    h.ctx->setScale(2.0f);
    WidgetScene s;
    checkGolden("widgets_scale2", h, [&](Context& c) { s(c, Rect::xywh(0, 0, 720, 1120)); }, 720, 1120, Color::hex(0x101114));
}

TEST_CASE("golden: table and disabled scope") {
    Harness h;
    bool flag = true;
    float v = 0.3f;
    checkGolden(
        "table",
        h,
        [&](Context& c) {
            c.setNextWindowRect(Rect::xywh(0, 0, 380, 330));
            if (!c.beginWindow("Table", {.flags = WindowNoMove})) return;
            constexpr std::array<TableColumn, 3> cols{{{"Name"}, {"Size", 70}, {"Kind", 80}}};
            if (beginTable(c, "t", cols, {.flags = TableBorders | TableRowStripes | TableSortable})) {
                for (int i = 0; i < 5; ++i) {
                    c.pushId(static_cast<std::uint64_t>(i));
                    tableNextColumn(c);
                    text(c, c.format("asset_{}", i));
                    tableNextColumn(c);
                    text(c, c.format("{} KB", (i + 1) * 12));
                    tableNextColumn(c);
                    textDim(c, i % 2 ? "Texture" : "Mesh");
                    c.popId();
                }
                endTable(c);
            }
            c.beginDisabled();
            checkbox(c, "Disabled checkbox", flag);
            sliderFloat(c, "Disabled slider", v, 0.0f, 1.0f);
            c.endDisabled();
            c.endWindow();
        },
        380, 330, Color::hex(0x101114));
}

TEST_CASE("golden: modal over a window") {
    Harness h;
    const Id dialog = 99;
    checkGolden(
        "modal",
        h,
        [&](Context& c) {
            c.setNextWindowRect(Rect::xywh(10, 10, 300, 200));
            if (c.beginWindow("Behind", {.flags = WindowNoMove})) {
                text(c, "Content behind the dialog");
                button(c, "Unreachable");
                c.endWindow();
            }
            if (c.frameIndex() == 1) c.openPopup(dialog);
            if (c.beginModal(dialog, "Confirm")) {
                text(c, "Delete 3 files?");
                c.beginRow({1, 1});
                button(c, "Delete", {.primary = true});
                button(c, "Cancel");
                c.endRow();
                c.endModal();
            }
        },
        420, 260, Color::hex(0x101114));
}

TEST_CASE("golden: keyboard focus ring") {
    Harness h;
    checkGolden(
        "focus_ring",
        h,
        [&](Context& c) {
            c.setNextWindowRect(Rect::xywh(0, 0, 260, 140));
            if (!c.beginWindow("Nav", {.flags = WindowNoMove | WindowNoTitleBar})) return;
            button(c, "First");
            button(c, "Second");
            button(c, "Third");
            c.endWindow();
        },
        260, 140, Color::hex(0x101114), [&](int frame) {
            if (frame == 1 || frame == 2) h.key(Key::Tab); // the ring ends on "Second"
        });
}

namespace {
/// Three docked nodes (one with two tabs) and a floating window.
struct DockGoldenScene {
    bool built = false;
    bool openLog = true;
    void operator()(Context& c) {
        const Id dock = c.dockSpace("dock", Rect::xywh(0, 0, 560, 380));
        if (!built) {
            built = true;
            const auto [left, rest] = c.dockSplit(dock, DockSide::Left, 0.3f);
            const auto [bottom, top] = c.dockSplit(rest, DockSide::Bottom, 0.35f);
            c.dockWindow("Outliner", left);
            c.dockWindow("Viewport", top);
            c.dockWindow("Console", bottom);
            c.dockWindow("Log", bottom);
        }
        if (c.beginWindow("Outliner")) {
            text(c, "Scene");
            text(c, "Camera");
            c.endWindow();
        }
        if (c.beginWindow("Viewport")) {
            textDim(c, "3D view");
            c.endWindow();
        }
        if (c.beginWindow("Console")) {
            text(c, "ready");
            c.endWindow();
        }
        if (c.beginWindow("Log", {.open = &openLog})) {
            text(c, "log line");
            c.endWindow();
        }
        if (c.beginWindow("Floating", {.initialRect = Rect::xywh(330, 200, 200, 120)})) {
            text(c, "Drag me onto a node");
            c.endWindow();
        }
    }
};
} // namespace

TEST_CASE("golden: docked layout with tabs") {
    Harness h;
    DockGoldenScene s;
    checkGolden("dock_layout", h, std::ref(s), 560, 380, Color::hex(0x101114));
}

TEST_CASE("golden: drop targets while dragging a window") {
    Harness h;
    DockGoldenScene s;
    checkGolden("dock_targets", h, std::ref(s), 560, 380, Color::hex(0x101114), [&](int frame) {
        if (frame == 0) h.moveTo({400, 210});      // the floating window's title
        if (frame == 1) h.press();
        if (frame == 2) h.moveTo({390, 125});      // over the viewport node
        if (frame == 3) h.moveTo({404, 122});      // its right drop target
    });
}
