#include "Demo.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <format>

namespace demo {

namespace {

void widgetsWindow(loom::Context& ctx, State& s) {
    ctx.setNextWindowRect(loom::Rect::xywh(ctx.px(16), ctx.px(16), ctx.px(400), ctx.displaySize().y - ctx.px(32)));
    if (!ctx.beginWindow("Widgets", {.flags = loom::WindowNoMove | loom::WindowNoBringToFront})) return;

    loom::separatorText(ctx, "Buttons");
    ctx.beginRow({1, 1, 1});
    if (loom::button(ctx, "Click me")) s.log.push_back(std::string("clicked ") + std::to_string(++s.clicks));
    loom::tooltip(ctx, "Adds a line to the log window.\nRight-click for a menu.");
    if (loom::beginContextMenu(ctx, "button menu")) {
        if (loom::menuItem(ctx, "Reset counter", "Ctrl+R")) s.clicks = 0;
        if (loom::menuItem(ctx, "Clear log")) s.log.clear();
        loom::menuItem(ctx, "Disabled item", {}, false);
        loom::endContextMenu(ctx);
    }
    if (loom::button(ctx, "Primary", {.primary = true})) s.log.emplace_back("primary action");
    loom::button(ctx, "Disabled", {.enabled = false});
    ctx.endRow();

    loom::separatorText(ctx, "Toggles");
    ctx.beginRow({1, 1});
    loom::checkbox(ctx, "VSync", s.vsync);
    loom::checkbox(ctx, "Autosave", s.autosave);
    loom::radioButton(ctx, "Low", s.quality, 0);
    loom::radioButton(ctx, "High", s.quality, 1);
    ctx.endRow();
    loom::toggleSwitch(ctx, "Notifications", s.notifications);
    constexpr std::array<std::string_view, 3> aligns{"Left", "Center", "Right"};
    loom::segmented(ctx, "Alignment", aligns, s.align);

    loom::separatorText(ctx, "Values");
    loom::checkbox(ctx, "Lock values", s.lockValues);
    loom::tooltip(ctx, "Wraps the controls below in ctx.beginDisabled().");
    ctx.beginDisabled(s.lockValues);
    loom::sliderFloat(ctx, "Volume", s.volume, 0.0f, 1.0f);
    loom::sliderInt(ctx, "Samples", s.samples, 1, 16);
    loom::dragFloat(ctx, "Exposure", s.exposure, {.speed = 0.01f, .min = -5.0f, .max = 5.0f, .precision = 2});
    // An undo system records one entry per finished drag, not one per frame.
    if (ctx.isItemActivated()) s.exposureBefore = s.exposure;
    if (ctx.isItemDeactivatedAfterEdit())
        s.log.push_back(std::format("exposure {:.2f} -> {:.2f} (undo point)", s.exposureBefore, s.exposure));
    loom::tooltip(ctx, "Drag left/right. Hold Shift for fine steps.\nEach finished drag adds an undo point to the log.");
    loom::colorEdit(ctx, "Tint", s.tint, &s.tintAlpha);
    ctx.endDisabled();
    loom::progressBar(ctx, s.volume);

    loom::separatorText(ctx, "Text");
    loom::inputText(ctx, "Name", s.name);
    if (loom::inputTextSubmitted(ctx)) s.log.push_back("renamed to " + s.name);
    loom::inputText(ctx, "Search", s.search, {.hint = "Type to filter..."});
    loom::inputText(ctx, "Password", s.password, {.password = true});

    loom::separatorText(ctx, "Choices");
    constexpr std::array<std::string_view, 4> renderers{"Vulkan", "Metal", "Direct3D 12", "OpenGL"};
    loom::combo(ctx, "Renderer", s.renderer, renderers);
    constexpr std::array<std::string_view, 8> files{"main.cpp", "Context.cpp", "DrawList.cpp", "Font.cpp",
                                                    "Widgets.cpp", "Windows.cpp", "Style.cpp", "CMakeLists.txt"};
    std::vector<std::string_view> filtered;
    for (auto f : files)
        if (s.search.empty() || std::string_view(f).find(s.search) != std::string_view::npos) filtered.push_back(f);
    loom::listBox(ctx, "Files", s.selectedFile, filtered, 4);
    ctx.endWindow();
}

void tableTab(loom::Context& ctx, State& s) {
    if (s.files.empty()) { // 2000 rows: the clipper submits only the visible ones
        constexpr std::array<std::string_view, 4> kinds{"Mesh", "Texture", "Material", "Script"};
        for (int i = 0; i < 2000; ++i)
            s.files.push_back({std::format("asset_{:04}", (i * 7919) % 2000), (i * 37) % 4096 + 1,
                               std::string(kinds[static_cast<std::size_t>(i % 4)])});
    }
    constexpr std::array<loom::TableColumn, 3> columns{{{"Name"}, {"Size", 80}, {"Kind", 90}}};
    const auto flags = loom::TableBorders | loom::TableRowStripes | loom::TableRowHover | loom::TableResizable | loom::TableSortable;
    if (loom::beginTable(ctx, "files", columns, {.flags = flags, .height = 300})) {
        if (const loom::TableSort sort = loom::tableSort(ctx); sort.changed) {
            std::sort(s.files.begin(), s.files.end(), [&](const FileRow& a, const FileRow& b) {
                const bool less = sort.column == 1 ? a.sizeKb < b.sizeKb : sort.column == 2 ? a.kind < b.kind : a.name < b.name;
                const bool greater = sort.column == 1 ? b.sizeKb < a.sizeKb : sort.column == 2 ? b.kind < a.kind : b.name < a.name;
                return sort.ascending ? less : greater;
            });
        }
        loom::ListClipper clipper(ctx, static_cast<int>(s.files.size()));
        while (clipper.step())
            for (int i = clipper.displayStart(); i < clipper.displayEnd(); ++i) {
                const FileRow& f = s.files[static_cast<std::size_t>(i)];
                loom::tableNextColumn(ctx);
                loom::text(ctx, f.name);
                loom::tableNextColumn(ctx);
                loom::text(ctx, ctx.format("{} KB", f.sizeKb));
                loom::tableNextColumn(ctx);
                loom::textDim(ctx, f.kind);
            }
        loom::endTable(ctx);
    }
    loom::textDim(ctx, ctx.format("{} rows. Click a header to sort, drag its borders to resize.", s.files.size()));
}

void dragDropTab(loom::Context& ctx, State& s) {
    constexpr std::array<std::string_view, 4> assets{"Rock mesh", "Moss texture", "Wet stone material", "Wind script"};
    loom::separatorText(ctx, "Assets (drag these)");
    for (std::size_t i = 0; i < assets.size(); ++i) {
        loom::selectable(ctx, assets[i]);
        if (ctx.beginDragSource()) {
            ctx.setDragPayload("asset", static_cast<int>(i));
            loom::text(ctx, assets[i]);
            ctx.endDragSource();
        }
    }
    loom::separatorText(ctx, "Slots (drop here)");
    for (std::size_t i = 0; i < s.slots.size(); ++i) {
        const int a = s.slots[i];
        loom::button(ctx, ctx.format("Slot {}: {}##slot{}", i + 1, a < 0 ? std::string_view("empty") : assets[static_cast<std::size_t>(a)], i));
        if (ctx.beginDropTarget()) {
            if (const loom::DragPayload* p = ctx.acceptDragPayload("asset")) {
                s.slots[i] = p->as<int>();
                s.log.push_back(std::format("dropped {} on slot {}", assets[static_cast<std::size_t>(s.slots[i])], i + 1));
            }
            ctx.endDropTarget();
        }
    }
}

void layoutWindow(loom::Context& ctx, State& s, const HostInfo& host) {
    const float x = ctx.px(432);
    if (!ctx.beginWindow("Layout & structure", {.initialRect = loom::Rect::xywh(x, ctx.px(16), ctx.px(420), ctx.px(560))})) return;

    if (loom::beginTabBar(ctx, "tabs")) {
        if (loom::tabItem(ctx, "Tree")) {
            if (loom::beginTreeNode(ctx, "Scene", true)) {
                if (loom::beginTreeNode(ctx, "Camera")) {
                    loom::textDim(ctx, "Perspective, 60 deg");
                    loom::endTreeNode(ctx);
                }
                if (loom::beginTreeNode(ctx, "Lights", true)) {
                    loom::text(ctx, "Sun");
                    loom::text(ctx, "Fill light");
                    loom::endTreeNode(ctx);
                }
                loom::endTreeNode(ctx);
            }
        }
        if (loom::tabItem(ctx, "Rows")) {
            loom::textDim(ctx, "beginRow({1, 2, -60}): shares and fixed widths");
            ctx.beginRow({1, 2, -60});
            for (int i = 0; i < 6; ++i) loom::button(ctx, ctx.format("Cell {}", i));
            ctx.endRow();
        }
        if (loom::tabItem(ctx, "Table")) tableTab(ctx, s);
        if (loom::tabItem(ctx, "Drag & drop")) dragDropTab(ctx, s);
        if (loom::tabItem(ctx, "Notes")) {
            loom::inputTextMultiline(ctx, "##notes", s.notes, {.height = 160});
            loom::textDim(ctx, ctx.format("{} characters", s.notes.size()));
        }
        if (loom::tabItem(ctx, "Image")) {
            if (host.image) {
                loom::image(ctx, host.image, {ctx.px(128), ctx.px(128)});
                loom::textDim(ctx, ctx.format("A texture uploaded by the {} backend.", host.backend));
            } else {
                loom::textDim(ctx, "This host has no texture.");
            }
        }
        loom::endTabBar(ctx);
    }

    if (loom::collapsingHeader(ctx, "Properties", true)) {
        loom::labelValue(ctx, "Object", "Cube.001");
        loom::dragFloat3(ctx, "Position", s.position, {.speed = 0.05f, .precision = 2});
        loom::dragFloat(ctx, "Speed", s.speed, {.speed = 0.01f, .min = 0.0f, .max = 10.0f, .precision = 2});
        constexpr std::array<std::string_view, 3> themes{"Dark", "Light", "Contrast"};
        loom::segmented(ctx, "Theme", themes, s.theme);
        constexpr std::array<std::string_view, 3> accents{"Blue", "Green", "Orange"};
        loom::segmented(ctx, "Accent", accents, s.accent);
        loom::sliderFloat(ctx, "UI scale", s.uiScale, 0.75f, 2.0f, {.precision = 2});
        const loom::Id resetDialog = ctx.makeId("reset dialog");
        if (loom::button(ctx, "Reset properties...")) ctx.openPopup(resetDialog);
        if (ctx.beginModal(resetDialog, "Reset properties?")) {
            loom::text(ctx, "Speed, position and scale go back to their defaults.");
            ctx.beginRow({1, 1});
            if (loom::button(ctx, "Reset", {.primary = true})) {
                s.speed = 1.0f;
                s.uiScale = 1.0f;
                s.position[0] = 0.0f, s.position[1] = 1.5f, s.position[2] = -4.0f;
                s.log.emplace_back("properties reset");
                ctx.closeCurrentPopup();
            }
            if (loom::button(ctx, "Cancel")) ctx.closeCurrentPopup();
            ctx.endRow();
            ctx.endModal();
        }
    }
    if (loom::collapsingHeader(ctx, "Wrapped text")) {
        loom::textWrapped(ctx, "Loom lays out text greedily at word boundaries. Resize this window to watch the "
                               "paragraph re-flow; long words such as Supercalifragilisticexpialidocious are split.");
    }
    if (loom::collapsingHeader(ctx, "Scrolling child", true)) {
        loom::beginChild(ctx, "child", 140);
        for (int i = 0; i < 30; ++i) loom::selectable(ctx, ctx.format("Row {:02}", i), i == 7);
        loom::endChild(ctx);
    }
    ctx.endWindow();
}

void statsWindow(loom::Context& ctx, State& s, const HostInfo& host) {
    const loom::Vec2 d = ctx.displaySize();
    if (!ctx.beginWindow("Stats", {.initialRect = loom::Rect::xywh(d.x - ctx.px(296), ctx.px(16), ctx.px(280), ctx.px(10)),
                                   .flags = loom::WindowAutoSize}))
        return;
    loom::labelValue(ctx, "Backend", host.backend);
    loom::labelValue(ctx, "Frame rate", ctx.format("{:.0f} fps", s.fps));
    loom::labelValue(ctx, "Draw calls", ctx.format("{}", host.drawCalls));
    loom::labelValue(ctx, "Vertices", ctx.format("{}", host.vertices));
    loom::labelValue(ctx, "Want mouse", ctx.output().wantMouse ? "yes" : "no");
    loom::labelValue(ctx, "Atlas", ctx.format("{}x{}", ctx.atlas().width(), ctx.atlas().height()));
    if (loom::button(ctx, s.showAbout ? "Hide About" : "Show About")) s.showAbout = !s.showAbout;
    ctx.endWindow();
}

void logWindow(loom::Context& ctx, State& s) {
    const loom::Vec2 d = ctx.displaySize();
    if (!ctx.beginWindow("Log", {.initialRect = loom::Rect::xywh(d.x - ctx.px(296), ctx.px(300), ctx.px(280), ctx.px(200))})) return;
    if (s.log.empty()) loom::textDim(ctx, "Click buttons to add lines.");
    for (const std::string& line : s.log) loom::text(ctx, line);
    ctx.endWindow();
}

void aboutWindow(loom::Context& ctx, State& s, const HostInfo& host) {
    if (!s.showAbout) return;
    const loom::Vec2 d = ctx.displaySize();
    if (!ctx.beginWindow("About", {.initialRect = loom::Rect::xywh(d.x - ctx.px(296), ctx.px(516), ctx.px(280), ctx.px(214)),
                                   .open = &s.showAbout}))
        return;
    loom::textWrapped(ctx, ctx.format("Loom: an immediate-mode C++20 UI library. This host draws it with {}.", host.backend));
    if (!host.device.empty()) loom::textDim(ctx, host.device);
    loom::separator(ctx);
    loom::textDim(ctx, "Drag titles, resize corners, scroll.");
    ctx.endWindow();
}

} // namespace

bool parseCommonArg(Options& o, int& i, int argc, char** argv) {
    const std::string_view a = argv[i];
    const bool hasValue = i + 1 < argc;
    if (a == "--scale" && hasValue) o.scale = std::strtof(argv[++i], nullptr);
    else if (a == "--light") o.light = true;
    else if (a == "--capture" && hasValue) o.capture = argv[++i];
    else if (a == "--frames" && hasValue) o.frames = std::atoi(argv[++i]);
    else return false;
    return true;
}

void setup(loom::Context& ctx, State& s, const Options& o) {
    if (o.light) ctx.style() = loom::lightStyle();
    s.theme = s.appliedTheme = o.light ? 1 : 0;
    s.uiScale = ctx.scale();
}

void build(loom::Context& ctx, State& s, const HostInfo& host) {
    const double now = ctx.time();
    if (s.lastTime > 0.0) s.fps = s.fps * 0.95f + 0.05f * static_cast<float>(1.0 / std::max(1e-6, now - s.lastTime));
    s.lastTime = now;

    widgetsWindow(ctx, s);
    layoutWindow(ctx, s, host);
    statsWindow(ctx, s, host);
    logWindow(ctx, s);
    aboutWindow(ctx, s, host);
}

void applySettings(loom::Context& ctx, State& s, bool mouseDown) {
    if (s.theme != s.appliedTheme || s.accent != s.appliedAccent) {
        loom::Style style = s.theme == 1 ? loom::lightStyle() : s.theme == 2 ? loom::highContrastStyle() : loom::darkStyle();
        constexpr std::array<std::uint32_t, 3> presets{0, 0x2E9E5B, 0xE07B24}; // 0 = the theme's own accent
        if (s.accent > 0) style = loom::withAccent(style, loom::Color::hex(presets[static_cast<std::size_t>(s.accent)]));
        ctx.style() = style;
        s.appliedTheme = s.theme;
        s.appliedAccent = s.accent;
    }
    if (s.uiScale != ctx.scale() && !mouseDown) ctx.setScale(s.uiScale); // after the drag ends
}

loom::Color clearColor(const State& s) {
    if (s.theme == 2) return {0, 0, 0, 255};
    return s.theme == 0 ? loom::Color{18, 19, 22, 255} : loom::Color{214, 218, 224, 255};
}

std::vector<std::uint32_t> gradientImage() {
    constexpr int W = kImageSize, H = kImageSize;
    std::vector<std::uint32_t> px(W * H);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            const auto rr = static_cast<std::uint32_t>(x * 2);
            const auto gg = static_cast<std::uint32_t>(y * 2);
            const auto bb = static_cast<std::uint32_t>(((x / 16 + y / 16) % 2) ? 220 : 120);
            px[static_cast<std::size_t>(y * W + x)] = rr | (gg << 8) | (bb << 16) | (0xFFu << 24); // bytes R,G,B,A
        }
    return px;
}

} // namespace demo
