// Loom gallery: every widget, one page per category, with the code that makes it.
//
//   sidebar (categories) | page: title, description, live examples, code snippet
//
//   loom_gallery [--scale S] [--light] [--page N] [--capture out.png] [--frames N]

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <numbers>
#include <string>
#include <vector>

#include "Sdl3Platform.hpp"
#include "Sdl3Renderer.hpp"
#include "loom/loom.hpp"

namespace {

struct Fonts {
    loom::Font* regular = nullptr;
    loom::Font* title = nullptr;
    loom::Font* mono = nullptr; ///< code snippets (Inter SemiBold small; no monospace font bundled)
};

/// State every page edits.
struct Gallery {
    int page = 0;
    // Buttons & toggles.
    int clicks = 0;
    bool check1 = true, check2 = false, sw1 = true, sw2 = false;
    int radio = 1, segment = 0;
    // Values.
    float f1 = 0.4f, f2 = 25.0f, drag = 1.5f, progress = 0.0f;
    int i1 = 8, i2 = 3;
    float rgb[3] = {0.30f, 0.52f, 0.94f};
    float alpha = 1.0f;
    // Text input.
    std::string name = "Ada Lovelace", email, password = "secret", code = "ABC";
    std::string submitted;
    // Choices.
    int combo = 0, list = 1;
    std::array<bool, 6> multi{true, false, true, false, false, false};
    // Popups.
    bool floating = false;
    int menuPicks = 0;
    // Drawing.
    float thickness = 2.0f, rounding = 8.0f;
    bool dots[5] = {true, false, true, true, false};
    // Style.
    bool light = false, appliedLight = false;
    float accent[3] = {0.30f, 0.52f, 0.94f};
    float uiRounding = 4.0f, labelRatio = 0.38f, spacing = 6.0f;
    float scale = 0.0f;
};

struct Page {
    std::string_view name;
    std::string_view description;
    void (*draw)(loom::Context&, Gallery&, const Fonts&);
    std::string_view code;
};

// ---- Helpers -------------------------------------------------------------------------------------

void codeBlock(loom::Context& ctx, const Fonts& f, std::string_view code) {
    if (code.empty()) return;
    ctx.spacing(10);
    if (!loom::collapsingHeader(ctx, "Code", true)) return;
    std::size_t lines = 1;
    for (char c : code) lines += c == '\n' ? 1 : 0;
    const float h = static_cast<float>(lines) * f.mono->lineHeight() + ctx.px(16);
    const loom::Rect r = ctx.allocate({0, h});
    loom::DrawList& dl = ctx.drawList();
    dl.rectFilled(r, ctx.style().frame, ctx.px(ctx.style().rounding));
    float y = r.min.y + ctx.px(8);
    std::size_t start = 0;
    while (start <= code.size()) {
        const std::size_t end = std::min(code.find('\n', start), code.size());
        dl.text(*f.mono, {r.min.x + ctx.px(10), y}, ctx.style().accentHover, code.substr(start, end - start));
        y += f.mono->lineHeight();
        if (end >= code.size()) break;
        start = end + 1;
    }
}

/// The custom-widget example from docs/architecture.md.
bool colorDot(loom::Context& ctx, std::string_view label, bool& on) {
    const loom::Rect r = ctx.allocate({ctx.frameHeight(), 0});
    const loom::Id id = ctx.makeId(label);
    const loom::Interaction in = ctx.interact(id, r);
    ctx.setLastItem(id, r, in.hovered);
    if (in.clicked) on = !on;
    ctx.drawList().circleFilled(r.center(), r.height() * 0.4f, on ? ctx.style().accent : ctx.style().button);
    if (in.hovered) ctx.drawList().circle(r.center(), r.height() * 0.4f + ctx.px(2), ctx.style().text.fade(0.5f), ctx.px(1));
    return in.clicked;
}

// ---- Pages ----------------------------------------------------------------------------------------

void pageOverview(loom::Context& ctx, Gallery&, const Fonts&) {
    loom::textWrapped(ctx, "Loom is an immediate-mode UI library for C++20. You describe the UI every frame with "
                         "plain function calls; the toolkit keeps the interaction state and produces triangles that "
                         "any renderer can draw. This gallery is one full-screen window with two panels.");
    loom::separatorText(ctx, "In numbers");
    loom::labelValue(ctx, "Widgets", "30+ free functions in Widgets.hpp");
    loom::labelValue(ctx, "Dependencies", "stb_truetype (vendored)");
    loom::labelValue(ctx, "Vertex format", "pos · uv · RGBA8 (20 bytes)");
    loom::labelValue(ctx, "Draw calls", "one per clip change per window");
    loom::separatorText(ctx, "Try");
    loom::text(ctx, "Pick a category on the left. Hover things for tooltips.");
    loom::text(ctx, "Style lets you change the theme, accent and scale live.");
}

void pageText(loom::Context& ctx, Gallery&, const Fonts& f) {
    loom::text(ctx, "Plain text");
    loom::textDim(ctx, "Dimmed text for secondary information");
    loom::textColored(ctx, loom::Color::hex(0xE8B04B), "Coloured text (warnings)");
    loom::textColored(ctx, loom::Color::hex(0x5BC17F), "Coloured text (success)");
    ctx.pushFont(*f.title);
    loom::text(ctx, "A heading with a pushed font");
    ctx.popFont();
    loom::separatorText(ctx, "Wrapped");
    loom::textWrapped(ctx, "Wrapped text breaks at word boundaries to fit the available width. Resize the window or drag "
                         "the sidebar to see it re-flow. Very long words like Pneumonoultramicroscopicsilicovolcanoconiosis "
                         "are split by characters.");
    loom::separatorText(ctx, "Label / value");
    loom::labelValue(ctx, "Version", "0.1.0");
    loom::labelValue(ctx, "Renderer", "SDL_Renderer");
    loom::separator(ctx);
    loom::text(ctx, "Multi-line\ntext\nwith newlines");
}

void pageButtons(loom::Context& ctx, Gallery& g, const Fonts&) {
    if (loom::button(ctx, "Full-width button")) ++g.clicks;
    loom::tooltip(ctx, "Buttons fill the width unless given a size or placed in a row.");
    ctx.beginRow({1, 1, 1});
    if (loom::button(ctx, "Primary", {.primary = true})) ++g.clicks;
    if (loom::button(ctx, "Normal")) ++g.clicks;
    loom::button(ctx, "Disabled", {.enabled = false});
    ctx.endRow();
    loom::button(ctx, "Fixed 160 px", {.size = {ctx.px(160), 0}});
    loom::button(ctx, "Tall button", {.size = {0, ctx.px(48)}});
    loom::labelValue(ctx, "Clicks", ctx.format("{}", g.clicks));
    loom::separatorText(ctx, "Selectable rows");
    for (int i = 0; i < 3; ++i) {
        ctx.pushId(static_cast<std::uint64_t>(i));
        if (loom::selectable(ctx, ctx.format("Selectable row {}", i + 1), g.multi[static_cast<std::size_t>(i)]))
            g.multi[static_cast<std::size_t>(i)] = !g.multi[static_cast<std::size_t>(i)];
        ctx.popId();
    }
}

void pageToggles(loom::Context& ctx, Gallery& g, const Fonts&) {
    loom::separatorText(ctx, "Checkbox");
    ctx.beginRow({1, 1});
    loom::checkbox(ctx, "Enable shadows", g.check1);
    loom::checkbox(ctx, "Enable bloom", g.check2);
    ctx.endRow();
    loom::separatorText(ctx, "Radio buttons");
    ctx.beginRow({1, 1, 1});
    loom::radioButton(ctx, "Low", g.radio, 0);
    loom::radioButton(ctx, "Medium", g.radio, 1);
    loom::radioButton(ctx, "High", g.radio, 2);
    ctx.endRow();
    loom::separatorText(ctx, "Switches");
    loom::toggleSwitch(ctx, "Wi-Fi", g.sw1);
    loom::toggleSwitch(ctx, "Bluetooth", g.sw2);
    loom::separatorText(ctx, "Segmented");
    constexpr std::array<std::string_view, 3> views{"Day", "Week", "Month"};
    loom::segmented(ctx, "View", views, g.segment);
    constexpr std::array<std::string_view, 4> spaces{"Local", "Parent", "World", "Screen"};
    loom::segmented(ctx, "##space", spaces, g.segment);
}

void pageValues(loom::Context& ctx, Gallery& g, const Fonts&) {
    loom::separatorText(ctx, "Sliders");
    loom::sliderFloat(ctx, "Opacity", g.f1, 0.0f, 1.0f);
    loom::sliderFloat(ctx, "Temperature", g.f2, -10.0f, 40.0f, {.precision = 1});
    loom::sliderInt(ctx, "Samples", g.i1, 1, 32);
    loom::separatorText(ctx, "Drag fields");
    loom::dragFloat(ctx, "Speed", g.drag, {.speed = 0.01f, .min = 0.0f, .max = 10.0f, .precision = 2});
    loom::tooltip(ctx, "Drag left/right. Hold Shift for fine steps.");
    loom::dragInt(ctx, "Count", g.i2, {.speed = 0.2f, .min = 0, .max = 100});
    loom::separatorText(ctx, "Progress");
    g.progress = std::fmod(static_cast<float>(ctx.time()) * 0.15f, 1.0f);
    loom::progressBar(ctx, g.progress);
    loom::progressBar(ctx, g.f1, "Custom overlay");
    loom::separatorText(ctx, "Colour");
    loom::colorEdit(ctx, "Tint", g.rgb);
    loom::colorEdit(ctx, "With alpha", g.rgb, &g.alpha);
}

void pageInput(loom::Context& ctx, Gallery& g, const Fonts&) {
    loom::inputText(ctx, "Name", g.name);
    if (loom::inputTextSubmitted(ctx)) g.submitted = g.name;
    loom::inputText(ctx, "Email", g.email, {.hint = "name@example.com"});
    loom::inputText(ctx, "Password", g.password, {.password = true});
    loom::inputText(ctx, "Code (max 6)", g.code, {.maxLength = 6});
    loom::inputText(ctx, "##nolabel", g.email, {.hint = "No label: fills the whole width"});
    loom::labelValue(ctx, "Last submitted", g.submitted.empty() ? std::string_view("(press Enter in Name)") : std::string_view(g.submitted));
    loom::separatorText(ctx, "Keys");
    loom::textDim(ctx, "Arrows, Home/End, Shift to select, Ctrl+arrows/Backspace by word");
    loom::textDim(ctx, "Ctrl+A/C/X/V, Enter commits, Esc reverts, double-click selects all");
}

void pageChoices(loom::Context& ctx, Gallery& g, const Fonts&) {
    constexpr std::array<std::string_view, 5> fruits{"Apple", "Banana", "Cherry", "Dragon fruit", "Elderberry"};
    loom::combo(ctx, "Fruit", g.combo, fruits);
    loom::labelValue(ctx, "Picked", fruits[static_cast<std::size_t>(g.combo)]);
    loom::separatorText(ctx, "List box");
    constexpr std::array<std::string_view, 10> cities{"Amsterdam", "Berlin", "Cairo", "Delhi",  "Edinburgh",
                                                      "Florence",  "Geneva", "Hanoi", "Istanbul", "Jakarta"};
    loom::listBox(ctx, "City", g.list, cities, 5);
    loom::separatorText(ctx, "Multi-select (selectables)");
    constexpr std::array<std::string_view, 6> tags{"design", "engine", "tools", "audio", "docs", "tests"};
    ctx.beginRow({1, 1, 1});
    for (std::size_t i = 0; i < tags.size(); ++i)
        if (loom::selectable(ctx, tags[i], g.multi[i])) g.multi[i] = !g.multi[i];
    ctx.endRow();
}

void pageStructure(loom::Context& ctx, Gallery&, const Fonts&) {
    if (loom::collapsingHeader(ctx, "Collapsing header", true)) {
        loom::text(ctx, "Content shown when the header is open.");
        if (loom::collapsingHeader(ctx, "Nested header")) loom::textDim(ctx, "Headers nest.");
    }
    if (loom::collapsingHeader(ctx, "Tree", true)) {
        if (loom::beginTreeNode(ctx, "Project", true)) {
            if (loom::beginTreeNode(ctx, "src", true)) {
                loom::text(ctx, "main.cpp");
                loom::text(ctx, "Widgets.cpp");
                loom::endTreeNode(ctx);
            }
            if (loom::beginTreeNode(ctx, "assets")) {
                loom::text(ctx, "fonts/");
                loom::endTreeNode(ctx);
            }
            loom::endTreeNode(ctx);
        }
    }
    if (loom::collapsingHeader(ctx, "Tabs", true)) {
        if (loom::beginTabBar(ctx, "tabs")) {
            if (loom::tabItem(ctx, "General")) loom::text(ctx, "General settings go here.");
            if (loom::tabItem(ctx, "Advanced")) loom::text(ctx, "Advanced settings go here.");
            if (loom::tabItem(ctx, "About")) loom::textDim(ctx, "Tabs remember the selection.");
            loom::endTabBar(ctx);
        }
    }
    if (loom::collapsingHeader(ctx, "Scrolling child", true)) {
        loom::beginChild(ctx, "child", 150);
        for (int i = 0; i < 40; ++i) loom::text(ctx, ctx.format("Line {:02} inside a child region", i + 1));
        loom::endChild(ctx);
    }
}

void pageLayout(loom::Context& ctx, Gallery&, const Fonts&) {
    loom::textDim(ctx, "beginRow({1, 1}): equal shares");
    ctx.beginRow({1, 1});
    loom::button(ctx, "1");
    loom::button(ctx, "1");
    ctx.endRow();
    loom::textDim(ctx, "beginRow({1, 2, 1}): weighted");
    ctx.beginRow({1, 2, 1});
    loom::button(ctx, "1##a");
    loom::button(ctx, "2##b");
    loom::button(ctx, "1##c");
    ctx.endRow();
    loom::textDim(ctx, "beginRow({-80, 1, -80}): fixed 80 px sides");
    ctx.beginRow({-80, 1, -80});
    loom::button(ctx, "80 px");
    loom::button(ctx, "fills the rest");
    loom::button(ctx, "80 px##r");
    ctx.endRow();
    loom::textDim(ctx, "Grid: more items than columns wrap");
    ctx.beginRow({1, 1, 1, 1});
    for (int i = 0; i < 10; ++i) loom::button(ctx, ctx.format("Cell {}", i + 1));
    ctx.endRow();
    loom::textDim(ctx, "indent() / unindent()");
    ctx.indent();
    loom::text(ctx, "Indented once");
    ctx.indent();
    loom::text(ctx, "Indented twice");
    ctx.unindent();
    ctx.unindent();
}

void pagePopups(loom::Context& ctx, Gallery& g, const Fonts&) {
    loom::button(ctx, "Right-click me");
    if (loom::beginContextMenu(ctx, "ctx menu")) {
        if (loom::menuItem(ctx, "Rename", "F2")) ++g.menuPicks;
        if (loom::menuItem(ctx, "Duplicate")) ++g.menuPicks;
        loom::menuSeparator(ctx);
        if (loom::menuItem(ctx, "Delete", "Del")) ++g.menuPicks;
        loom::menuItem(ctx, "Unavailable", {}, false);
        loom::endContextMenu(ctx);
    }
    loom::labelValue(ctx, "Menu picks", ctx.format("{}", g.menuPicks));
    loom::button(ctx, "Hover me for a tooltip");
    loom::tooltip(ctx, "Tooltips appear after Style::tooltipDelay\nand can span several lines.");
    const loom::Id popup = ctx.makeId("custom popup");
    if (loom::button(ctx, "Open a custom popup") && !ctx.wasPopupClosedByThisPress(popup)) ctx.openPopup(popup);
    if (ctx.beginPopup(popup, {.minWidth = ctx.px(260)})) {
        loom::text(ctx, "Any widgets can live in a popup.");
        loom::sliderFloat(ctx, "Value", g.f1, 0, 1);
        if (loom::button(ctx, "Close")) ctx.closeCurrentPopup();
        ctx.endPopup();
    }
    loom::toggleSwitch(ctx, "Floating window", g.floating);
}

void pageDrawing(loom::Context& ctx, Gallery& g, const Fonts&) {
    loom::sliderFloat(ctx, "Thickness", g.thickness, 0.5f, 8.0f, {.precision = 1});
    loom::sliderFloat(ctx, "Rounding", g.rounding, 0.0f, 30.0f, {.precision = 0});
    const loom::Rect r = ctx.allocate({0, ctx.px(220)});
    loom::DrawList& dl = ctx.drawList();
    const loom::Style& st = ctx.style();
    dl.rectFilled(r, st.frame, ctx.px(st.rounding));
    const float cell = r.width() / 4.0f;
    const float t = ctx.px(g.thickness), rd = ctx.px(g.rounding);
    auto box = [&](int i) { return loom::Rect::xywh(r.min.x + cell * static_cast<float>(i) + ctx.px(12), r.min.y + ctx.px(16), cell - ctx.px(24), ctx.px(80)); };
    dl.rectFilled(box(0), st.accent, rd);
    dl.rect(box(1), st.accent, rd, t);
    dl.circleFilled(box(2).center(), ctx.px(36), loom::Color::hex(0xE8B04B));
    dl.circle(box(3).center(), ctx.px(36), loom::Color::hex(0x5BC17F), t);
    // A sine wave polyline and a triangle.
    std::vector<loom::Vec2> wave;
    const float y0 = r.min.y + ctx.px(160);
    for (int i = 0; i <= 120; ++i) {
        const float x = r.min.x + ctx.px(12) + (r.width() * 0.6f) * static_cast<float>(i) / 120.0f;
        wave.push_back({x, y0 + std::sin(static_cast<float>(i) * 0.15f + static_cast<float>(ctx.time()) * 2.0f) * ctx.px(28)});
    }
    dl.polyline(wave, st.accentHover, t);
    const float tx = r.min.x + r.width() * 0.8f;
    dl.triangleFilled({tx, y0 - ctx.px(30)}, {tx + ctx.px(40), y0 + ctx.px(30)}, {tx - ctx.px(40), y0 + ctx.px(30)}, loom::Color::hex(0xE5484D));
    loom::separatorText(ctx, "A custom widget");
    loom::textDim(ctx, "colorDot() below is ~10 lines: allocate, interact, draw.");
    ctx.beginRow({-28, -28, -28, -28, -28, 1});
    for (int i = 0; i < 5; ++i) colorDot(ctx, ctx.format("dot{}", i), g.dots[i]);
    ctx.endRow();
}

void pageStyle(loom::Context& ctx, Gallery& g, const Fonts&) {
    loom::toggleSwitch(ctx, "Light theme", g.light);
    loom::colorEdit(ctx, "Accent", g.accent);
    loom::sliderFloat(ctx, "Rounding", g.uiRounding, 0.0f, 12.0f, {.precision = 0});
    loom::sliderFloat(ctx, "Spacing", g.spacing, 0.0f, 16.0f, {.precision = 0});
    loom::sliderFloat(ctx, "Label ratio", g.labelRatio, 0.2f, 0.6f, {.precision = 2});
    loom::sliderFloat(ctx, "UI scale", g.scale, 0.75f, 2.5f, {.precision = 2});
    loom::tooltip(ctx, "Applied when you release the mouse: fonts are re-rasterised.");
    if (loom::button(ctx, "Reset style")) {
        g.light = false;
        const loom::Color a = loom::Style{}.accent;
        g.accent[0] = a.r / 255.0f;
        g.accent[1] = a.g / 255.0f;
        g.accent[2] = a.b / 255.0f;
        g.uiRounding = 4.0f;
        g.spacing = 6.0f;
        g.labelRatio = 0.38f;
    }
    loom::separatorText(ctx, "Preview");
    bool b = true;
    float v = 0.6f;
    loom::checkbox(ctx, "Checkbox", b);
    loom::sliderFloat(ctx, "Slider", v, 0, 1);
    loom::button(ctx, "Button", {.primary = true});
}

// clang-format off
const std::array<Page, 11> kPages{{
    {"Overview", "What Loom is and how this gallery is built.", pageOverview, ""},
    {"Text", "Labels, dimmed and coloured text, wrapping, separators.", pageText,
     "loom::text(ctx, \"Plain text\");\nloom::textDim(ctx, \"Dimmed\");\nloom::textWrapped(ctx, longParagraph);\nloom::labelValue(ctx, \"Version\", \"0.1.0\");"},
    {"Buttons", "Push buttons, sizes, rows and selectable rows.", pageButtons,
     "if (loom::button(ctx, \"Save\", {.primary = true})) save();\nctx.beginRow({1, 1, 1});\nloom::button(ctx, \"A\"); loom::button(ctx, \"B\"); loom::button(ctx, \"C\");\nctx.endRow();"},
    {"Toggles", "Checkboxes, radio buttons, switches and segmented controls.", pageToggles,
     "loom::checkbox(ctx, \"Enable shadows\", shadows);\nloom::radioButton(ctx, \"High\", quality, 2);\nloom::toggleSwitch(ctx, \"Wi-Fi\", wifi);\nloom::segmented(ctx, \"View\", items, view);"},
    {"Values", "Sliders, drag fields, progress bars and colour editing.", pageValues,
     "loom::sliderFloat(ctx, \"Opacity\", opacity, 0.0f, 1.0f);\nloom::dragFloat(ctx, \"Speed\", speed, {.speed = 0.01f});\nloom::progressBar(ctx, done / total);\nloom::colorEdit(ctx, \"Tint\", rgb, &alpha);"},
    {"Text input", "Single-line editing with selection, clipboard and hints.", pageInput,
     "loom::inputText(ctx, \"Email\", email, {.hint = \"name@example.com\"});\nloom::inputText(ctx, \"Password\", pw, {.password = true});\nif (loom::inputTextSubmitted(ctx)) apply();"},
    {"Choices", "Combo boxes, list boxes and multi-select.", pageChoices,
     "loom::combo(ctx, \"Fruit\", current, items);\nloom::listBox(ctx, \"City\", city, cities, 5);"},
    {"Structure", "Collapsing headers, trees, tabs and scrolling children.", pageStructure,
     "if (loom::collapsingHeader(ctx, \"Advanced\")) { ... }\nif (loom::beginTreeNode(ctx, \"src\")) { ...; loom::endTreeNode(ctx); }\nif (loom::beginTabBar(ctx, \"tabs\")) {\n    if (loom::tabItem(ctx, \"General\")) { ... }\n    loom::endTabBar(ctx);\n}"},
    {"Layout", "Rows with shares and fixed widths, grids and indentation.", pageLayout,
     "ctx.beginRow({-80, 1, -80});   // 80 px | rest | 80 px\nloom::button(ctx, \"Left\");\nloom::button(ctx, \"Middle\");\nloom::button(ctx, \"Right\");\nctx.endRow();"},
    {"Popups", "Context menus, tooltips, custom popups and floating windows.", pagePopups,
     "loom::button(ctx, \"Item\");\nif (loom::beginContextMenu(ctx, \"menu\")) {\n    if (loom::menuItem(ctx, \"Delete\", \"Del\")) remove();\n    loom::endContextMenu(ctx);\n}\nloom::tooltip(ctx, \"Help text\");"},
    {"Drawing", "The DrawList API and a custom widget.", pageDrawing,
     "loom::DrawList& dl = ctx.drawList();\ndl.rectFilled(r, color, rounding);\ndl.circle(center, radius, color, thickness);\ndl.polyline(points, color, thickness);"},
}};
// clang-format on

const Page kStylePage{"Style", "Theme, accent colour, metrics and UI scale, applied live.", pageStyle,
                      "ctx.style() = loom::lightStyle();\nctx.style().accent = loom::Color::hex(0x4D84F0);\nctx.setScale(2.0f);"};

void applyStyle(loom::Context& ctx, Gallery& g) {
    loom::Style s = g.light ? loom::lightStyle() : loom::Style{};
    auto b = [](float v) { return static_cast<std::uint8_t>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
    s.accent = {b(g.accent[0]), b(g.accent[1]), b(g.accent[2]), 255};
    s.accentHover = loom::Color::lerp(s.accent, loom::Color::hex(0xFFFFFF), 0.18f);
    s.buttonActive = loom::Color::lerp(s.accent, loom::Color::hex(0x000000), 0.2f);
    s.selection = s.accent.withAlpha(g.light ? 70 : 90);
    s.rounding = g.uiRounding;
    s.windowRounding = g.uiRounding + 2.0f;
    s.itemSpacing = {g.spacing + 2.0f, g.spacing};
    s.labelRatio = g.labelRatio;
    ctx.style() = s;
}

void buildUi(loom::Context& ctx, Gallery& g, const Fonts& f) {
    applyStyle(ctx, g);
    const loom::Vec2 d = ctx.displaySize();
    ctx.setNextWindowRect({{0, 0}, d});
    if (!ctx.beginWindow("##root", {.flags = loom::WindowNoTitleBar | loom::WindowNoMove | loom::WindowNoResize | loom::WindowNoScrollbar |
                                             loom::WindowNoBackground | loom::WindowNoBringToFront | loom::WindowNoCollapse}))
        return;
    loom::DrawList& dl = ctx.drawList();
    dl.rectFilled({{0, 0}, d}, ctx.style().titleBg);

    const float gap = ctx.px(8);
    const float sideW = ctx.px(230);
    const loom::Rect side{{gap, gap}, {gap + sideW, d.y - gap}};
    const loom::Rect page{{side.max.x + gap, gap}, {d.x - gap, d.y - gap}};

    // Sidebar: title + categories.
    loom::beginPanel(ctx, "##sidebar", side, {.header = false});
    ctx.pushFont(*f.title);
    loom::text(ctx, "Loom");
    ctx.popFont();
    loom::textDim(ctx, "Widget gallery");
    loom::separator(ctx);
    for (std::size_t i = 0; i < kPages.size(); ++i)
        if (loom::selectable(ctx, kPages[i].name, g.page == static_cast<int>(i))) g.page = static_cast<int>(i);
    loom::separator(ctx);
    if (loom::selectable(ctx, kStylePage.name, g.page == static_cast<int>(kPages.size()))) g.page = static_cast<int>(kPages.size());
    loom::endPanel(ctx);

    // Page.
    const Page& p = g.page < static_cast<int>(kPages.size()) ? kPages[static_cast<std::size_t>(g.page)] : kStylePage;
    loom::beginPanel(ctx, "##page", page, {.header = false});
    ctx.indent(12);
    ctx.spacing(6);
    ctx.pushFont(*f.title);
    loom::text(ctx, p.name);
    ctx.popFont();
    loom::textDim(ctx, p.description);
    loom::separator(ctx);
    ctx.spacing(4);
    ctx.pushId(p.name);
    p.draw(ctx, g, f);
    ctx.popId();
    codeBlock(ctx, f, p.code);
    ctx.spacing(12);
    ctx.unindent(12);
    loom::endPanel(ctx);
    ctx.endWindow();

    if (g.floating) {
        if (ctx.beginWindow("Floating window", {.initialRect = loom::Rect::xywh(d.x - ctx.px(360), ctx.px(80), ctx.px(300), ctx.px(200)),
                                                .open = &g.floating})) {
            loom::textWrapped(ctx, "A regular window on top of the layout: drag, resize, collapse or close it.");
            loom::sliderFloat(ctx, "Opacity", g.f1, 0, 1);
            ctx.endWindow();
        }
    }
}

} // namespace

int main(int argc, char** argv) {
    float scale = 0.0f;
    bool light = false;
    const char* capture = nullptr;
    int captureFrames = 5, page = 0;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--scale" && i + 1 < argc) scale = std::strtof(argv[++i], nullptr);
        else if (a == "--light") light = true;
        else if (a == "--page" && i + 1 < argc) page = std::atoi(argv[++i]);
        else if (a == "--capture" && i + 1 < argc) capture = argv[++i];
        else if (a == "--frames" && i + 1 < argc) captureFrames = std::atoi(argv[++i]);
        else std::fprintf(stderr, "unknown argument: %s\n", a.c_str());
    }

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }
    SDL_Window* window = SDL_CreateWindow("Loom Gallery", 1200, 820, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    SDL_Renderer* sdl = window ? SDL_CreateRenderer(window, nullptr) : nullptr;
    if (!sdl) {
        std::fprintf(stderr, "window/renderer creation failed: %s\n", SDL_GetError());
        return 1;
    }
    SDL_SetRenderVSync(sdl, 1);
    SDL_SetWindowMinimumSize(window, 700, 480);

    int status = 0;
    {
        loom::sdl3::Platform platform(window);
        loom::sdl3::Renderer renderer(sdl);
        loom::FontAtlas atlas;
        atlas.setScale(scale > 0.0f ? scale : platform.displayScale());
        const std::filesystem::path fonts = std::filesystem::path(SDL_GetBasePath()) / "fonts";
        Fonts f;
        f.regular = atlas.addFontFromFile(fonts / "Inter-Regular.ttf", 15.0f);
        f.title = atlas.addFontFromFile(fonts / "Inter-SemiBold.ttf", 22.0f);
        f.mono = atlas.addFontFromFile(fonts / "Inter-Regular.ttf", 13.0f);
        if (!f.regular || !f.title || !f.mono) {
            std::fprintf(stderr, "font: %s\n", atlas.lastError().c_str());
            status = 1;
        } else {
            loom::Context ctx(atlas, *f.regular);
            ctx.setScale(atlas.scale());
            platform.installClipboard(ctx);

            Gallery g;
            g.light = light;
            g.page = std::clamp(page, 0, static_cast<int>(kPages.size()));
            g.scale = ctx.scale();

            bool quit = false;
            int frame = 0;
            while (!quit) {
                SDL_Event e;
                while (SDL_PollEvent(&e)) {
                    if (e.type == SDL_EVENT_QUIT || e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) quit = true;
                    platform.processEvent(e);
                }
                platform.newFrame();
                ctx.beginFrame(platform.input(), platform.displaySize());
                buildUi(ctx, g, f);
                const loom::DrawData& draw = ctx.endFrame();
                platform.input().clearFrameEvents();
                platform.applyOutput(ctx.output());

                SDL_SetRenderDrawColor(sdl, 0, 0, 0, 255);
                SDL_RenderClear(sdl);
                renderer.render(draw);
                if (capture && ++frame >= captureFrames) {
                    if (SDL_Surface* shot = SDL_RenderReadPixels(sdl, nullptr)) {
                        if (!SDL_SavePNG(shot, capture)) std::fprintf(stderr, "SDL_SavePNG: %s\n", SDL_GetError());
                        SDL_DestroySurface(shot);
                    }
                    quit = true;
                }
                SDL_RenderPresent(sdl);

                // UI scale changes re-rasterise fonts: apply after the slider is released.
                if (std::abs(g.scale - ctx.scale()) > 0.001f && !platform.input().mouseDown[0]) ctx.setScale(g.scale);
            }
        }
    }
    SDL_DestroyRenderer(sdl);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return status;
}
