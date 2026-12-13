// Loom editor shell: a classic desktop-app layout built from one full-screen window.
//
//   menu bar · toolbar · outliner | viewport | inspector · console · status bar
//
// Panels are fixed rectangles computed every frame from the window size and the splitter
// positions, so the layout reflows when the app window is resized.
//
//   loom_editor [--scale S] [--light] [--capture out.png] [--frames N]

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

#include "Sdl3Platform.hpp"
#include "Sdl3Renderer.hpp"
#include "loom/loom.hpp"

namespace {

// ---- Document model ----------------------------------------------------------------------------

enum class Kind { Box, Circle, Light, Camera };
constexpr std::array<std::string_view, 4> kKindNames{"Box", "Circle", "Light", "Camera"};

struct Object {
    std::string name;
    Kind kind = Kind::Box;
    float pos[2] = {0, 0};
    float size[2] = {80, 60}; ///< width/height; circles use size[0] as the diameter
    float color[3] = {0.8f, 0.8f, 0.8f};
    bool visible = true;
};

struct LogLine {
    double time;
    std::string text;
    bool warning;
};

struct Editor {
    std::vector<Object> objects;
    int selected = -1;
    int nextId = 1;
    std::vector<LogLine> log;
    std::string logFilter, outlinerFilter;
    std::string status = "Ready";

    // Viewport.
    float camera[2] = {0, 0};
    float zoom = 1.0f;
    int tool = 0; // 0 select/move, 1 pan
    bool grid = true, snap = false;
    float gridSize = 40.0f;
    float background[3] = {0.11f, 0.12f, 0.14f};

    // Layout (physical pixels; set on the first frame).
    float leftW = 0, rightW = 0, bottomH = 0;
    bool showOutliner = true, showInspector = true, showConsole = true;
    bool lightTheme = false, appliedLight = false;
    bool showAbout = false;
    bool quit = false;
};

void addLog(Editor& ed, double time, std::string text, bool warning = false) {
    ed.status = text;
    ed.log.push_back({time, std::move(text), warning});
}

void addObject(Editor& ed, Kind kind, double time) {
    Object o;
    o.kind = kind;
    o.name = std::string(kKindNames[static_cast<std::size_t>(kind)]) + " " + std::to_string(ed.nextId++);
    o.pos[0] = ed.camera[0] + static_cast<float>((ed.nextId * 37) % 160 - 80);
    o.pos[1] = ed.camera[1] + static_cast<float>((ed.nextId * 53) % 120 - 60);
    switch (kind) {
    case Kind::Box: o.color[0] = 0.33f; o.color[1] = 0.55f; o.color[2] = 0.95f; break;
    case Kind::Circle: o.size[0] = o.size[1] = 70; o.color[0] = 0.95f; o.color[1] = 0.55f; o.color[2] = 0.30f; break;
    case Kind::Light: o.size[0] = o.size[1] = 28; o.color[0] = 1.0f; o.color[1] = 0.85f; o.color[2] = 0.35f; break;
    case Kind::Camera: o.size[0] = 44; o.size[1] = 30; o.color[0] = 0.6f; o.color[1] = 0.9f; o.color[2] = 0.6f; break;
    }
    ed.objects.push_back(o);
    ed.selected = static_cast<int>(ed.objects.size()) - 1;
    addLog(ed, time, "Added " + o.name);
}

void duplicateSelected(Editor& ed, double time) {
    if (ed.selected < 0) return;
    Object copy = ed.objects[static_cast<std::size_t>(ed.selected)];
    copy.name += " copy";
    copy.pos[0] += 20;
    copy.pos[1] += 20;
    ed.objects.push_back(copy);
    ed.selected = static_cast<int>(ed.objects.size()) - 1;
    addLog(ed, time, "Duplicated " + copy.name);
}

void deleteSelected(Editor& ed, double time) {
    if (ed.selected < 0) return;
    addLog(ed, time, "Deleted " + ed.objects[static_cast<std::size_t>(ed.selected)].name, true);
    ed.objects.erase(ed.objects.begin() + ed.selected);
    ed.selected = -1;
}

void newScene(Editor& ed, double time) {
    ed.objects.clear();
    ed.selected = -1;
    ed.nextId = 1;
    ed.camera[0] = ed.camera[1] = 0;
    ed.zoom = 1.0f;
    addObject(ed, Kind::Camera, time);
    ed.objects.back().pos[0] = -220; ed.objects.back().pos[1] = -60;
    addObject(ed, Kind::Light, time);
    ed.objects.back().pos[0] = 160; ed.objects.back().pos[1] = -150;
    addObject(ed, Kind::Box, time);
    ed.objects.back().pos[0] = -40; ed.objects.back().pos[1] = 40; ed.objects.back().size[0] = 140;
    addObject(ed, Kind::Circle, time);
    ed.objects.back().pos[0] = 120; ed.objects.back().pos[1] = 60;
    ed.selected = 2;
    addLog(ed, time, "New scene");
}

loom::Color toColor(const float c[3], std::uint8_t a = 255) {
    auto b = [](float v) { return static_cast<std::uint8_t>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
    return {b(c[0]), b(c[1]), b(c[2]), a};
}

// ---- Panels ---------------------------------------------------------------------------------------

void menuBar(loom::Context& ctx, Editor& ed, loom::Rect rect) {
    const double t = ctx.time();
    loom::beginMenuBar(ctx, rect);
    if (loom::beginMenu(ctx, "File")) {
        if (loom::menuItem(ctx, "New scene")) newScene(ed, t);
        loom::menuSeparator(ctx);
        if (loom::menuItem(ctx, "Quit")) ed.quit = true;
        loom::endMenu(ctx);
    }
    if (loom::beginMenu(ctx, "Edit")) {
        if (loom::menuItem(ctx, "Duplicate", {}, ed.selected >= 0)) duplicateSelected(ed, t);
        if (loom::menuItem(ctx, "Delete", "Del", ed.selected >= 0)) deleteSelected(ed, t);
        loom::menuSeparator(ctx);
        if (loom::menuItem(ctx, "Add box")) addObject(ed, Kind::Box, t);
        if (loom::menuItem(ctx, "Add circle")) addObject(ed, Kind::Circle, t);
        if (loom::menuItem(ctx, "Add light")) addObject(ed, Kind::Light, t);
        loom::endMenu(ctx);
    }
    if (loom::beginMenu(ctx, "View")) {
        loom::menuCheck(ctx, "Outliner", ed.showOutliner);
        loom::menuCheck(ctx, "Inspector", ed.showInspector);
        loom::menuCheck(ctx, "Console", ed.showConsole);
        loom::menuSeparator(ctx);
        loom::menuCheck(ctx, "Grid", ed.grid);
        loom::menuCheck(ctx, "Light theme", ed.lightTheme);
        if (loom::menuItem(ctx, "Reset layout")) {
            ed.leftW = ed.rightW = ed.bottomH = 0; // re-initialised from defaults
            ed.showOutliner = ed.showInspector = ed.showConsole = true;
        }
        loom::endMenu(ctx);
    }
    if (loom::beginMenu(ctx, "Help")) {
        if (loom::menuItem(ctx, "About")) ed.showAbout = true;
        loom::endMenu(ctx);
    }
    loom::endMenuBar(ctx);
}

void toolbar(loom::Context& ctx, Editor& ed, loom::Rect rect) {
    const double t = ctx.time();
    loom::beginPanel(ctx, "##toolbar", rect, {.background = ctx.style().titleBg, .header = false});
    ctx.beginRow({-90, -96, -90, -12, -190, 1, -70, -70});
    if (loom::button(ctx, "Add box")) addObject(ed, Kind::Box, t);
    if (loom::button(ctx, "Add circle")) addObject(ed, Kind::Circle, t);
    if (loom::button(ctx, "Add light")) addObject(ed, Kind::Light, t);
    (void)ctx.allocate(); // spacer
    constexpr std::array<std::string_view, 2> tools{"Select", "Pan"};
    loom::segmented(ctx, "##tool", tools, ed.tool);
    loom::tooltip(ctx, "Select: click to pick, drag to move.\nPan: drag to move the view.\nRight-drag always pans; wheel zooms.");
    (void)ctx.allocate(); // flexible spacer
    loom::checkbox(ctx, "Grid", ed.grid);
    loom::checkbox(ctx, "Snap", ed.snap);
    ctx.endRow();
    loom::endPanel(ctx);
}

void outliner(loom::Context& ctx, Editor& ed, loom::Rect rect) {
    const double t = ctx.time();
    loom::beginPanel(ctx, "Outliner", rect);
    loom::inputText(ctx, "##filter", ed.outlinerFilter, {.hint = "Filter objects..."});
    if (loom::beginTreeNode(ctx, "Scene", true)) {
        int toDelete = -1, toDuplicate = -1;
        for (std::size_t i = 0; i < ed.objects.size(); ++i) {
            Object& o = ed.objects[i];
            if (!ed.outlinerFilter.empty() && o.name.find(ed.outlinerFilter) == std::string::npos) continue;
            ctx.pushId(static_cast<std::uint64_t>(i));
            ctx.beginRow({1, -22});
            if (loom::selectable(ctx, o.name, ed.selected == static_cast<int>(i))) ed.selected = static_cast<int>(i);
            if (loom::beginContextMenu(ctx, "row menu")) {
                ed.selected = static_cast<int>(i);
                if (loom::menuItem(ctx, "Duplicate")) toDuplicate = static_cast<int>(i);
                if (loom::menuItem(ctx, "Delete", "Del")) toDelete = static_cast<int>(i);
                loom::endContextMenu(ctx);
            }
            loom::checkbox(ctx, "##visible", o.visible);
            loom::tooltip(ctx, o.visible ? "Visible" : "Hidden");
            ctx.endRow();
            ctx.popId();
        }
        if (toDuplicate >= 0) duplicateSelected(ed, t);
        if (toDelete >= 0) deleteSelected(ed, t);
        loom::endTreeNode(ctx);
    }
    loom::endPanel(ctx);
}

void inspector(loom::Context& ctx, Editor& ed, loom::Rect rect) {
    const double t = ctx.time();
    loom::beginPanel(ctx, "Inspector", rect);
    if (loom::beginTabBar(ctx, "inspector tabs")) {
        if (loom::tabItem(ctx, "Object")) {
            if (ed.selected < 0) {
                loom::textDim(ctx, "Nothing selected.");
                loom::textWrapped(ctx, "Click an object in the viewport or the outliner.");
            } else {
                Object& o = ed.objects[static_cast<std::size_t>(ed.selected)];
                loom::inputText(ctx, "Name", o.name);
                loom::labelValue(ctx, "Type", kKindNames[static_cast<std::size_t>(o.kind)]);
                loom::checkbox(ctx, "Visible", o.visible);
                if (loom::collapsingHeader(ctx, "Transform", true)) {
                    loom::dragFloat(ctx, "X", o.pos[0], {.speed = 1.0f, .min = -5000, .max = 5000, .precision = 1});
                    loom::dragFloat(ctx, "Y", o.pos[1], {.speed = 1.0f, .min = -5000, .max = 5000, .precision = 1});
                    if (o.kind == Kind::Circle || o.kind == Kind::Light) {
                        if (loom::dragFloat(ctx, "Diameter", o.size[0], {.speed = 0.5f, .min = 4, .max = 2000, .precision = 1})) o.size[1] = o.size[0];
                    } else {
                        loom::dragFloat(ctx, "Width", o.size[0], {.speed = 0.5f, .min = 4, .max = 2000, .precision = 1});
                        loom::dragFloat(ctx, "Height", o.size[1], {.speed = 0.5f, .min = 4, .max = 2000, .precision = 1});
                    }
                }
                if (loom::collapsingHeader(ctx, "Appearance", true)) loom::colorEdit(ctx, "Color", o.color);
                ctx.spacing();
                ctx.beginRow({1, 1});
                if (loom::button(ctx, "Duplicate")) duplicateSelected(ed, t);
                if (loom::button(ctx, "Delete")) deleteSelected(ed, t);
                ctx.endRow();
            }
        }
        if (loom::tabItem(ctx, "Scene")) {
            loom::labelValue(ctx, "Objects", ctx.format("{}", ed.objects.size()));
            loom::separatorText(ctx, "Viewport");
            loom::checkbox(ctx, "Show grid", ed.grid);
            loom::checkbox(ctx, "Snap to grid", ed.snap);
            loom::sliderFloat(ctx, "Grid size", ed.gridSize, 10, 100, {.precision = 0});
            loom::sliderFloat(ctx, "Zoom", ed.zoom, 0.25f, 4.0f, {.precision = 2});
            loom::colorEdit(ctx, "Background", ed.background);
            if (loom::button(ctx, "Frame all")) {
                ed.camera[0] = ed.camera[1] = 0;
                ed.zoom = 1.0f;
            }
        }
        loom::endTabBar(ctx);
    }
    loom::endPanel(ctx);
}

void viewport(loom::Context& ctx, Editor& ed, loom::Rect rect) {
    loom::beginPanel(ctx, "##viewport-panel", rect, {.header = false});
    const loom::Rect r = ctx.allocate({0, ctx.availableRegion().height()});
    loom::DrawList& dl = ctx.drawList();
    const loom::Style& st = ctx.style();
    const float k = ed.zoom * ctx.scale(); // world unit → pixels
    const loom::Vec2 c = r.center();
    auto toScreen = [&](float x, float y) { return loom::Vec2{c.x + (x - ed.camera[0]) * k, c.y + (y - ed.camera[1]) * k}; };
    auto toWorld = [&](loom::Vec2 p) { return loom::Vec2{(p.x - c.x) / k + ed.camera[0], (p.y - c.y) / k + ed.camera[1]}; };
    auto screenRect = [&](const Object& o) {
        const loom::Vec2 p = toScreen(o.pos[0], o.pos[1]);
        const float hw = o.size[0] * 0.5f * k, hh = o.size[1] * 0.5f * k;
        return loom::Rect{{p.x - hw, p.y - hh}, {p.x + hw, p.y + hh}};
    };

    // --- Interaction ---
    struct Drag {
        loom::Vec2 grab;      ///< object position minus mouse (world)
        loom::Vec2 panStart;  ///< mouse at press (screen)
        float camStart[2];
    };
    Drag& drag = ctx.state<Drag>(ctx.makeId("viewport drag"));
    const loom::Vec2 mouse = ctx.input().mousePos;
    const loom::Interaction left = ctx.interact(ctx.makeId("viewport"), r);
    const loom::Interaction right = ctx.interact(ctx.makeId("viewport pan"), r, loom::InteractRightButton);

    int hovered = -1;
    for (int i = static_cast<int>(ed.objects.size()) - 1; i >= 0 && left.hovered; --i) {
        const Object& o = ed.objects[static_cast<std::size_t>(i)];
        if (o.visible && screenRect(o).contains(mouse)) {
            hovered = i;
            break;
        }
    }
    const bool panning = right.held || (ed.tool == 1 && left.held);
    if (left.pressed || right.pressed) {
        drag.panStart = mouse;
        drag.camStart[0] = ed.camera[0];
        drag.camStart[1] = ed.camera[1];
    }
    if (left.pressed && ed.tool == 0) {
        ed.selected = hovered;
        if (hovered >= 0) {
            const Object& o = ed.objects[static_cast<std::size_t>(hovered)];
            const loom::Vec2 w = toWorld(mouse);
            drag.grab = {o.pos[0] - w.x, o.pos[1] - w.y};
        }
    }
    if (left.held && ed.tool == 0 && ed.selected >= 0) {
        Object& o = ed.objects[static_cast<std::size_t>(ed.selected)];
        const loom::Vec2 w = toWorld(mouse);
        o.pos[0] = w.x + drag.grab.x;
        o.pos[1] = w.y + drag.grab.y;
        if (ed.snap) {
            o.pos[0] = std::round(o.pos[0] / ed.gridSize) * ed.gridSize;
            o.pos[1] = std::round(o.pos[1] / ed.gridSize) * ed.gridSize;
        }
    }
    if (panning) {
        ed.camera[0] = drag.camStart[0] - (mouse.x - drag.panStart.x) / k;
        ed.camera[1] = drag.camStart[1] - (mouse.y - drag.panStart.y) / k;
        ctx.setCursor(loom::Cursor::Hand);
    } else if (hovered >= 0 && ed.tool == 0) {
        ctx.setCursor(loom::Cursor::Hand);
    }
    if (ctx.isMouseOver(r) && ctx.input().wheel.y != 0.0f) { // zoom around the mouse
        const loom::Vec2 before = toWorld(mouse);
        ed.zoom = std::clamp(ed.zoom * std::pow(1.15f, ctx.input().wheel.y), 0.25f, 4.0f);
        const float nk = ed.zoom * ctx.scale();
        ed.camera[0] = before.x - (mouse.x - c.x) / nk;
        ed.camera[1] = before.y - (mouse.y - c.y) / nk;
    }

    // --- Drawing ---
    const float k2 = ed.zoom * ctx.scale();
    auto toScreen2 = [&](float x, float y) { return loom::Vec2{c.x + (x - ed.camera[0]) * k2, c.y + (y - ed.camera[1]) * k2}; };
    dl.pushClip(r);
    dl.rectFilled(r, toColor(ed.background), ctx.px(st.rounding));
    if (ed.grid) {
        const float step = ed.gridSize * k2;
        if (step >= 6.0f) {
            const loom::Color minor = st.text.fade(0.06f), axis = st.text.fade(0.22f);
            const loom::Vec2 origin = toScreen2(0, 0);
            const float x0 = origin.x - std::ceil((origin.x - r.min.x) / step) * step;
            const float y0 = origin.y - std::ceil((origin.y - r.min.y) / step) * step;
            for (float x = x0; x < r.max.x; x += step) dl.line({std::round(x) + 0.5f, r.min.y}, {std::round(x) + 0.5f, r.max.y}, minor);
            for (float y = y0; y < r.max.y; y += step) dl.line({r.min.x, std::round(y) + 0.5f}, {r.max.x, std::round(y) + 0.5f}, minor);
            dl.line({origin.x, r.min.y}, {origin.x, r.max.y}, axis);
            dl.line({r.min.x, origin.y}, {r.max.x, origin.y}, axis);
        }
    }
    for (std::size_t i = 0; i < ed.objects.size(); ++i) {
        const Object& o = ed.objects[i];
        if (!o.visible) continue;
        const loom::Vec2 p = toScreen2(o.pos[0], o.pos[1]);
        const float hw = o.size[0] * 0.5f * k2, hh = o.size[1] * 0.5f * k2;
        const loom::Rect sr{{p.x - hw, p.y - hh}, {p.x + hw, p.y + hh}};
        const loom::Color col = toColor(o.color);
        const bool sel = static_cast<int>(i) == ed.selected;
        const bool hot = static_cast<int>(i) == hovered && !sel;
        switch (o.kind) {
        case Kind::Box:
            dl.rectFilled(sr, col, ctx.px(4) * ed.zoom);
            break;
        case Kind::Circle:
            dl.circleFilled(p, hw, col);
            break;
        case Kind::Light:
            dl.circleFilled(p, hw * 0.55f, col);
            for (int a = 0; a < 8; ++a) {
                const float ang = static_cast<float>(a) * 0.785398f;
                const loom::Vec2 d{std::cos(ang), std::sin(ang)};
                dl.line(p + d * (hw * 0.75f), p + d * hw, col, ctx.px(2));
            }
            break;
        case Kind::Camera: {
            const loom::Rect body{{sr.min.x, sr.min.y}, {sr.max.x - hw * 0.5f, sr.max.y}};
            dl.rectFilled(body, col, ctx.px(3) * ed.zoom);
            dl.triangleFilled({body.max.x, p.y}, {sr.max.x, sr.min.y}, {sr.max.x, sr.max.y}, col);
            break;
        }
        }
        if (sel || hot) {
            const loom::Rect outline = sr.expand(ctx.px(3));
            dl.rect(outline, sel ? st.accent : st.text.fade(0.5f), ctx.px(4), ctx.px(sel ? 2.0f : 1.0f));
        }
        if (k2 >= 0.6f) dl.text(ctx.font(), {sr.min.x, sr.max.y + ctx.px(4)}, sel ? st.text : st.textDim, o.name);
    }
    // Overlay: zoom and hint.
    dl.text(ctx.font(), {r.min.x + ctx.px(8), r.min.y + ctx.px(6)}, st.textDim, ctx.format("Zoom {:.0f}%", ed.zoom * 100.0f));
    dl.popClip();
    loom::endPanel(ctx);
}

void console(loom::Context& ctx, Editor& ed, loom::Rect rect) {
    loom::beginPanel(ctx, "Console", rect);
    ctx.beginRow({1, -70});
    loom::inputText(ctx, "##log filter", ed.logFilter, {.hint = "Filter log..."});
    if (loom::button(ctx, "Clear")) ed.log.clear();
    ctx.endRow();
    loom::beginChild(ctx, "log lines");
    for (const LogLine& l : ed.log) {
        if (!ed.logFilter.empty() && l.text.find(ed.logFilter) == std::string::npos) continue;
        const std::string_view line = ctx.format("[{:7.2f}s]  {}", l.time, l.text);
        if (l.warning) loom::textColored(ctx, loom::Color::hex(0xE8B04B), line);
        else loom::text(ctx, line);
    }
    loom::endChild(ctx);
    loom::endPanel(ctx);
}

void statusBar(loom::Context& ctx, Editor& ed, loom::Rect rect, float fps) {
    loom::beginPanel(ctx, "##status", rect, {.background = ctx.style().titleBg, .header = false});
    ctx.beginRow({1, -150, -150, -80});
    loom::textDim(ctx, ed.status);
    loom::textDim(ctx, ctx.format("{} objects", ed.objects.size()));
    loom::textDim(ctx, ed.selected >= 0 ? std::string_view(ed.objects[static_cast<std::size_t>(ed.selected)].name) : std::string_view("No selection"));
    loom::textDim(ctx, ctx.format("{:.0f} fps", fps));
    ctx.endRow();
    loom::endPanel(ctx);
}

void aboutWindow(loom::Context& ctx, Editor& ed) {
    if (!ed.showAbout) return;
    const loom::Vec2 d = ctx.displaySize();
    const float w = ctx.px(360), h = ctx.px(200);
    if (!ctx.beginWindow("About", {.initialRect = loom::Rect::xywh((d.x - w) * 0.5f, (d.y - h) * 0.5f, w, h), .open = &ed.showAbout}))
        return;
    loom::text(ctx, "Loom editor shell");
    loom::textWrapped(ctx, "An example application layout: menu bar, toolbar, splitter-resizable panels, "
                         "an interactive viewport, inspector, console and status bar.");
    if (loom::button(ctx, "Close")) ed.showAbout = false;
    ctx.endWindow();
}

/// The whole UI for one frame.
void buildUi(loom::Context& ctx, Editor& ed, float fps) {
    if (ed.lightTheme != ed.appliedLight) {
        ctx.style() = ed.lightTheme ? loom::lightStyle() : loom::Style{};
        ed.appliedLight = ed.lightTheme;
    }
    const loom::Vec2 d = ctx.displaySize();
    const float gap = ctx.px(5);
    const float barH = ctx.frameHeight() + ctx.px(6);
    const float toolH = ctx.frameHeight() + ctx.px(10);

    ctx.setNextWindowRect({{0, 0}, d});
    if (!ctx.beginWindow("##root", {.flags = loom::WindowNoTitleBar | loom::WindowNoMove | loom::WindowNoResize | loom::WindowNoScrollbar |
                                             loom::WindowNoBackground | loom::WindowNoBringToFront | loom::WindowNoCollapse}))
        return;
    ctx.drawList().rectFilled({{0, 0}, d}, ctx.style().titleBg); // shows through the gaps between panels

    const loom::Rect menuRect{{0, 0}, {d.x, barH}};
    const loom::Rect toolRect{{0, barH}, {d.x, barH + toolH}};
    const loom::Rect statusRect{{0, d.y - toolH}, d}; // panels pad 4 px: needs at least frameHeight + 8
    const loom::Rect area{{gap, toolRect.max.y + gap}, {d.x - gap, statusRect.min.y - gap}};

    // Defaults on the first frame (and after "Reset layout"); keep sizes valid as the window changes.
    if (ed.leftW <= 0) ed.leftW = ctx.px(250);
    if (ed.rightW <= 0) ed.rightW = ctx.px(310);
    if (ed.bottomH <= 0) ed.bottomH = ctx.px(170);
    const float minSide = ctx.px(160), minCenter = ctx.px(200);
    ed.leftW = std::clamp(ed.leftW, minSide, std::max(minSide, area.width() * 0.35f));
    ed.rightW = std::clamp(ed.rightW, minSide, std::max(minSide, area.width() * 0.4f));
    ed.bottomH = std::clamp(ed.bottomH, ctx.px(90), std::max(ctx.px(90), area.height() * 0.55f));

    float x0 = area.min.x, x1 = area.max.x;
    const loom::Rect leftRect{{x0, area.min.y}, {x0 + ed.leftW, area.max.y}};
    if (ed.showOutliner) x0 = leftRect.max.x + gap;
    const loom::Rect rightRect{{x1 - ed.rightW, area.min.y}, {x1, area.max.y}};
    if (ed.showInspector) x1 = rightRect.min.x - gap;
    if (x1 - x0 < minCenter) x1 = x0 + minCenter;
    float yMid = area.max.y;
    const loom::Rect bottomRect{{x0, area.max.y - ed.bottomH}, {x1, area.max.y}};
    if (ed.showConsole) yMid = bottomRect.min.y - gap;
    const loom::Rect centerRect{{x0, area.min.y}, {x1, yMid}};

    // Content first, then splitters (so they win hover in the gaps), then the menu bar (its
    // popups are separate layers and always on top).
    toolbar(ctx, ed, toolRect);
    if (ed.showOutliner) outliner(ctx, ed, leftRect);
    viewport(ctx, ed, centerRect);
    if (ed.showInspector) inspector(ctx, ed, rightRect);
    if (ed.showConsole) console(ctx, ed, bottomRect);
    statusBar(ctx, ed, statusRect, fps);

    if (ed.showOutliner)
        loom::splitter(ctx, "split left", {{leftRect.max.x, area.min.y}, {leftRect.max.x + gap, area.max.y}}, loom::Axis::X, ed.leftW, minSide,
                     area.width() * 0.35f);
    if (ed.showInspector)
        loom::splitter(ctx, "split right", {{rightRect.min.x - gap, area.min.y}, {rightRect.min.x, area.max.y}}, loom::Axis::X, ed.rightW,
                     minSide, area.width() * 0.4f, true);
    if (ed.showConsole)
        loom::splitter(ctx, "split bottom", {{x0, bottomRect.min.y - gap}, {x1, bottomRect.min.y}}, loom::Axis::Y, ed.bottomH, ctx.px(90),
                     area.height() * 0.55f, true);
    menuBar(ctx, ed, menuRect);
    ctx.endWindow();

    aboutWindow(ctx, ed);

    // Keyboard shortcuts only when no text field has focus.
    if (ctx.focusId() == 0)
        for (const loom::KeyEvent& k : ctx.input().keys)
            if (k.key == loom::Key::Delete) deleteSelected(ed, ctx.time());
}

} // namespace

int main(int argc, char** argv) {
    float scale = 0.0f;
    bool light = false;
    const char* capture = nullptr;
    int captureFrames = 5;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--scale" && i + 1 < argc) scale = std::strtof(argv[++i], nullptr);
        else if (a == "--light") light = true;
        else if (a == "--capture" && i + 1 < argc) capture = argv[++i];
        else if (a == "--frames" && i + 1 < argc) captureFrames = std::atoi(argv[++i]);
        else std::fprintf(stderr, "unknown argument: %s\n", a.c_str());
    }

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }
    SDL_Window* window = SDL_CreateWindow("Loom Editor", 1440, 900, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    SDL_Renderer* sdl = window ? SDL_CreateRenderer(window, nullptr) : nullptr;
    if (!sdl) {
        std::fprintf(stderr, "window/renderer creation failed: %s\n", SDL_GetError());
        return 1;
    }
    SDL_SetRenderVSync(sdl, 1);
    SDL_SetWindowMinimumSize(window, 800, 500);

    int status = 0;
    {
        loom::sdl3::Platform platform(window);
        loom::sdl3::Renderer renderer(sdl);
        loom::FontAtlas atlas;
        atlas.setScale(scale > 0.0f ? scale : platform.displayScale());
        loom::Font* font = atlas.addFontFromFile(std::filesystem::path(SDL_GetBasePath()) / "fonts" / "Inter-Regular.ttf", 15.0f);
        if (!font) {
            std::fprintf(stderr, "font: %s\n", atlas.lastError().c_str());
            status = 1;
        } else {
            loom::Context ctx(atlas, *font);
            ctx.setScale(atlas.scale());
            platform.installClipboard(ctx);

            Editor ed;
            ed.lightTheme = light;
            newScene(ed, 0.0);

            int frame = 0;
            double last = 0.0;
            float fps = 0.0f;
            while (!ed.quit) {
                SDL_Event e;
                while (SDL_PollEvent(&e)) {
                    if (e.type == SDL_EVENT_QUIT || e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) ed.quit = true;
                    platform.processEvent(e);
                }
                platform.newFrame();
                const double now = platform.input().time;
                if (last > 0.0) fps = fps * 0.95f + 0.05f * static_cast<float>(1.0 / std::max(1e-6, now - last));
                last = now;

                ctx.beginFrame(platform.input(), platform.displaySize());
                buildUi(ctx, ed, fps);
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
                    ed.quit = true;
                }
                SDL_RenderPresent(sdl);
            }
        }
    }
    SDL_DestroyRenderer(sdl);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return status;
}
