// Docking: dock spaces, split trees, tab bars, drop targets and layout persistence.
//
// Frame flow: dockSpace() lays out the tree from which windows were visible last frame, draws
// the splitters and applies a drop released this frame. beginWindow() of a docked window takes
// its leaf's content rectangle. At endFrame the tab bars are drawn with this frame's titles, and
// tab clicks, reordering, closing and dragging tabs out are handled (they take effect next frame).

#include <algorithm>
#include <cstdlib>
#include <format>
#include <string>

#include "ContextImpl.hpp"

namespace loom {

using Impl = Context::Impl;

namespace {

constexpr int kZoneCentre = 0;

DockNode* findIn(DockNode* n, Id id) {
    if (!n) return nullptr;
    if (n->id == id) return n;
    for (auto& c : n->child)
        if (DockNode* f = findIn(c.get(), id)) return f;
    return nullptr;
}

DockNode* findNode(const Impl& s, Id id, DockSpaceState** space = nullptr) {
    for (const auto& [key, sp] : s.dockSpaces)
        if (DockNode* n = findIn(sp->root.get(), id)) {
            if (space) *space = sp.get();
            return n;
        }
    return nullptr;
}

Id newNodeId(const Impl& s, Id parent, Id salt) {
    Id id = hashBytes(&salt, sizeof salt, parent);
    while (findNode(s, id)) id = hashBytes(&salt, sizeof salt, id);
    return id;
}

void retarget(Impl& s, DockNode& n, DockSpaceState* sp) {
    for (Id w : n.windows) {
        DockTab& t = s.dockTabs[w];
        t.node = &n;
        t.space = sp;
    }
}

/// Moves `from`'s content (tabs or children) into `to`.
void adopt(Impl& s, DockNode& to, DockNode& from, DockSpaceState* sp) {
    to.windows = std::move(from.windows);
    to.selected = from.selected;
    to.vertical = from.vertical;
    to.ratio = from.ratio;
    to.child[0] = std::move(from.child[0]);
    to.child[1] = std::move(from.child[1]);
    for (auto& c : to.child)
        if (c) c->parent = &to;
    retarget(s, to, sp);
}

DockSplit splitNode(Impl& s, DockSpaceState* sp, DockNode& node, DockSide side, float ratio) {
    auto fresh = std::make_unique<DockNode>();
    fresh->id = newNodeId(s, node.id, 0x51DE);
    auto rest = std::make_unique<DockNode>();
    rest->id = newNodeId(s, node.id ^ fresh->id, 0x7E57);
    adopt(s, *rest, node, sp);
    fresh->parent = rest->parent = &node;
    const bool first = side == DockSide::Left || side == DockSide::Top;
    node.vertical = side == DockSide::Top || side == DockSide::Bottom;
    node.ratio = first ? ratio : 1.0f - ratio;
    node.windows.clear();
    node.selected = 0;
    const DockSplit result{fresh->id, rest->id};
    node.child[first ? 0 : 1] = std::move(fresh);
    node.child[first ? 1 : 0] = std::move(rest);
    return result;
}

DockNode* firstLeaf(DockNode* n) {
    while (!n->leaf()) n = n->child[0].get();
    return n;
}

/// Docks `window` into `nodeId` of `sp`: zone 0 adds a tab, zones 1-4 split off a new node.
void dockInto(Impl& s, Id window, Id spaceId, Id nodeId, int zone, float ratio) {
    if (auto t = s.dockTabs.find(window); t != s.dockTabs.end()) {
        if (t->second.node->id == nodeId && zone == kZoneCentre) {
            t->second.node->selected = window;
            return;
        }
        dock::removeWindow(s, window);
    }
    auto spIt = s.dockSpaces.find(spaceId);
    if (spIt == s.dockSpaces.end()) return;
    DockSpaceState* sp = spIt->second.get();
    DockNode* node = findIn(sp->root.get(), nodeId);
    if (!node) node = sp->root.get(); // collapsed by the removal above
    DockNode* leaf = nullptr;
    if (zone == kZoneCentre) {
        leaf = firstLeaf(node);
    } else {
        constexpr DockSide sides[] = {DockSide::Left, DockSide::Right, DockSide::Top, DockSide::Bottom};
        leaf = findIn(node, splitNode(s, sp, *node, sides[zone - 1], ratio).side);
    }
    leaf->windows.push_back(window);
    leaf->selected = window;
    DockTab& t = s.dockTabs[window];
    t.node = leaf;
    t.space = sp;
    t.fresh = true;
    s.dockDrop = s.dockDropLast = {};
}

bool tabVisible(const Impl& s, Id window) {
    auto t = s.dockTabs.find(window);
    if (t == s.dockTabs.end()) return false;
    if (t->second.fresh) return true;
    auto w = s.windows.find(window);
    return w != s.windows.end() && w->second->lastFrame + 1 >= s.frame;
}

bool anyVisible(const Impl& s, const DockNode& n) {
    if (n.leaf()) return std::any_of(n.windows.begin(), n.windows.end(), [&](Id w) { return tabVisible(s, w); });
    return anyVisible(s, *n.child[0]) || anyVisible(s, *n.child[1]);
}

void hide(DockNode& n) {
    n.visible = false;
    n.rect = {};
    for (auto& c : n.child)
        if (c) hide(*c);
}

float gap(const Impl& s) { return s.px(4.0f); }
float tabBarHeight(const Impl& s) { return s.titleHeight(); }

void layout(Impl& s, DockNode& n, Rect r) {
    n.rect = r;
    n.visible = true;
    if (n.leaf()) {
        if (!tabVisible(s, n.selected)) {
            auto it = std::find_if(n.windows.begin(), n.windows.end(), [&](Id w) { return tabVisible(s, w); });
            if (it != n.windows.end()) n.selected = *it;
        }
        return;
    }
    const bool a = anyVisible(s, *n.child[0]), b = anyVisible(s, *n.child[1]);
    if (a && b) {
        const float g = gap(s);
        if (n.vertical) {
            const float y = std::round(r.min.y + (r.height() - g) * n.ratio);
            layout(s, *n.child[0], {r.min, {r.max.x, y}});
            layout(s, *n.child[1], {{r.min.x, y + g}, r.max});
        } else {
            const float x = std::round(r.min.x + (r.width() - g) * n.ratio);
            layout(s, *n.child[0], {r.min, {x, r.max.y}});
            layout(s, *n.child[1], {{x + g, r.min.y}, r.max});
        }
    } else if (a || b) {
        layout(s, *n.child[a ? 0 : 1], r);
        hide(*n.child[a ? 1 : 0]);
    } else {
        hide(*n.child[0]);
        hide(*n.child[1]);
    }
}

/// Splitters between visible siblings: drag to move the boundary.
void splitters(Context& ctx, Impl& s, DockNode& n) {
    if (n.leaf() || !n.visible) return;
    DockNode& a = *n.child[0];
    DockNode& b = *n.child[1];
    if (a.visible && b.visible) {
        const Rect bar = n.vertical ? Rect{{n.rect.min.x, a.rect.max.y}, {n.rect.max.x, b.rect.min.y}}
                                    : Rect{{a.rect.max.x, n.rect.min.y}, {b.rect.min.x, n.rect.max.y}};
        const float grow = s.px(2.0f);
        const Interaction in = ctx.interact(ctx.makeId(n.id), n.vertical ? bar.expand(0, grow) : bar.expand(grow, 0), InteractNoNav);
        if (in.held) {
            const float size = (n.vertical ? n.rect.height() : n.rect.width()) - gap(s);
            const float pos = (n.vertical ? s.mouse.y - n.rect.min.y : s.mouse.x - n.rect.min.x) - gap(s) * 0.5f;
            const float minShare = size > 0.0f ? std::min(0.45f, s.px(60.0f) / size) : 0.45f;
            n.ratio = std::clamp(size > 0.0f ? pos / size : 0.5f, minShare, 1.0f - minShare);
            layout(s, n, n.rect);
        }
        if (in.hovered || in.held) {
            ctx.setCursor(n.vertical ? Cursor::ResizeV : Cursor::ResizeH);
            const Rect now = n.vertical ? Rect{{n.rect.min.x, a.rect.max.y}, {n.rect.max.x, b.rect.min.y}}
                                        : Rect{{a.rect.max.x, n.rect.min.y}, {b.rect.min.x, n.rect.max.y}};
            ctx.drawList().rectFilled(now, s.style.accent.fade(in.held ? 1.0f : 0.6f));
        }
    }
    splitters(ctx, s, a);
    splitters(ctx, s, b);
}

/// Tab bar backgrounds (tabs come at endFrame) and the empty-space hint.
void drawNodes(Context& ctx, Impl& s, const DockNode& n, bool root) {
    if (!n.visible) return;
    if (!n.leaf()) {
        drawNodes(ctx, s, *n.child[0], false);
        drawNodes(ctx, s, *n.child[1], false);
        return;
    }
    DrawList& list = ctx.drawList();
    if (anyVisible(s, n)) {
        list.rectFilled({n.rect.min, {n.rect.max.x, n.rect.min.y + tabBarHeight(s)}}, s.style.titleBg);
    } else if (root) {
        list.rectFilled(n.rect, s.style.windowBg.fade(0.35f));
        list.textInRect(s.font(), n.rect, s.style.textDim, "Drag a window here to dock it", Align::Center);
    }
}

void beginHost(Context& ctx, Impl& s, DockSpaceState& sp) {
    (void)ctx;
    WindowState& host = *sp.host;
    s.windowStack.push_back(&host);
    s.idStack.push_back(sp.id);
    host.list.pushClip(sp.rect);
    pushLayout(s, &host, 0, sp.rect, sp.rect, 0.0f, false);
}

void endHost(Impl& s) {
    s.layouts.pop_back();
    s.windowStack.back()->list.popClip();
    s.idStack.pop_back();
    s.windowStack.pop_back();
}

void closeGlyph(DrawList& list, const Impl& s, Rect r, bool hovered) {
    const Vec2 c = r.center();
    const float a = std::round(s.font().lineHeight() * 0.18f);
    if (hovered) list.circleFilled(c, a * 2.0f, s.style.buttonHover);
    const Color col = hovered ? s.style.text : s.style.textDim;
    list.line({c.x - a, c.y - a}, {c.x + a, c.y + a}, col, s.px(1.5f));
    list.line({c.x + a, c.y - a}, {c.x - a, c.y + a}, col, s.px(1.5f));
}

struct TabEvents {
    Id undock = 0;
    Vec2 grab;
    DockNode* swapNode = nullptr;
    Id swapA = 0, swapB = 0;
};

void tabBars(Context& ctx, Impl& s, DockNode& n, TabEvents& ev) {
    if (!n.visible) return;
    if (!n.leaf()) {
        tabBars(ctx, s, *n.child[0], ev);
        tabBars(ctx, s, *n.child[1], ev);
        return;
    }
    std::vector<Id> shown; // submitted this frame, in tab order
    for (Id w : n.windows)
        if (auto it = s.windows.find(w); it != s.windows.end() && it->second->lastFrame == s.frame) shown.push_back(w);
    if (shown.empty()) return;

    const Style& st = s.style;
    const float barH = tabBarHeight(s);
    const Rect bar{n.rect.min, {n.rect.max.x, n.rect.min.y + barH}};
    const float pad = s.px(st.framePadding.x);
    const float closeW = s.font().lineHeight();
    const float spacing = s.px(2.0f);
    std::vector<float> widths;
    float total = 0.0f;
    for (Id w : shown) {
        const float width = s.font().measure(Context::displayText(s.windows[w]->title)) + pad * 2.0f + (s.dockTabs[w].closable ? closeW : 0.0f);
        widths.push_back(width);
        total += width + spacing;
    }
    const float avail = bar.width() - spacing * 2.0f;
    if (total > avail)
        for (float& w : widths) w = std::max(s.px(40.0f), w * avail / total);

    std::vector<Rect> rects;
    float x = bar.min.x + spacing;
    for (float w : widths) {
        rects.push_back({{x, bar.min.y + s.px(3.0f)}, {x + w, bar.max.y}});
        x += w + spacing;
    }

    DrawList& list = ctx.drawList();
    list.pushClip(bar);
    for (std::size_t i = 0; i < shown.size(); ++i) {
        const Id w = shown[i];
        DockTab& tab = s.dockTabs[w];
        const Rect tr = rects[i];
        Rect closeRect;
        Interaction closeHit;
        if (tab.closable) { // claimed first, so it wins over the tab
            closeRect = Rect::xywh(tr.max.x - closeW - pad * 0.5f, tr.center().y - closeW * 0.5f, closeW, closeW);
            closeHit = ctx.interact(ctx.makeId(w ^ 0xC105E), closeRect, InteractNoNav);
            if (closeHit.clicked) tab.closeRequested = true;
        }
        const Interaction in = ctx.interact(ctx.makeId(w), tr, InteractNoNav);
        if (in.pressed) {
            n.selected = w;
            s.tabDrag = {w, s.mouse.x - tr.min.x};
        }
        if (in.held && s.tabDrag.window == w) {
            if (s.mouse.y < bar.min.y - barH * 0.75f || s.mouse.y > bar.max.y + barH * 0.75f) {
                ev.undock = w;
                ev.grab = {s.tabDrag.grabX, s.mouse.y - tr.min.y};
            } else if (i > 0 && s.mouse.x < rects[i - 1].center().x) {
                ev.swapNode = &n;
                ev.swapA = w;
                ev.swapB = shown[i - 1];
            } else if (i + 1 < shown.size() && s.mouse.x > rects[i + 1].center().x) {
                ev.swapNode = &n;
                ev.swapA = w;
                ev.swapB = shown[i + 1];
            }
        }
        const bool selected = n.selected == w;
        const float rounding = s.px(st.rounding);
        if (selected) {
            list.rectFilled(tr, st.windowBg, rounding, CornerTop);
            list.rectFilled({tr.min, {tr.max.x, tr.min.y + s.px(2.0f)}}, st.accent, rounding, CornerTop);
        } else if (in.hovered || in.held) {
            list.rectFilled(tr, st.buttonHover, rounding, CornerTop);
        }
        const Rect textRect{{tr.min.x + pad, tr.min.y}, {tr.max.x - pad - (tab.closable ? closeW : 0.0f), tr.max.y}};
        list.textInRect(s.font(), textRect, selected ? st.text : st.textDim, Context::displayText(s.windows[w]->title));
        if (tab.closable && (selected || in.hovered || closeHit.hovered)) closeGlyph(list, s, closeRect, closeHit.hovered);
    }
    list.popClip();
}

void undockByTab(Impl& s, Id window, Vec2 grab) {
    dock::removeWindow(s, window);
    auto it = s.windows.find(window);
    if (it == s.windows.end()) return;
    WindowState& w = *it->second;
    Vec2 size = w.floatRect.size();
    if (size.x < s.px(120.0f) || size.y < s.px(80.0f)) size = {s.px(320.0f), s.px(260.0f)};
    const float grabX = std::min(grab.x, size.x - s.px(24.0f));
    w.rect = Rect::xywh(s.mouse.x - grabX, s.mouse.y - std::min(grab.y, s.titleHeight() * 0.5f), size.x, size.y);
    w.dragOffset = s.mouse - w.rect.min;
    // Carry on as a title-bar drag of the floating window (same id beginWindow uses).
    constexpr std::string_view title = "#title";
    s.active = hashBytes(title.data(), title.size(), window);
    s.activeButton = MouseButton::Left;
    s.activeSeen = true;
    if (auto o = std::find(s.order.begin(), s.order.end(), &w); o != s.order.end()) std::rotate(o, o + 1, s.order.end());
    s.tabDrag = {};
}

void writeNode(std::string& out, const DockNode& n, Id parent, int slot) {
    out += std::format("node {:x} {:x} {} {} {} {:x}\n", n.id, parent, slot, n.leaf() ? '-' : (n.vertical ? 'v' : 'h'), n.ratio, n.selected);
    for (Id w : n.windows) out += std::format("win {:x} {:x}\n", w, n.id);
    for (int i = 0; i < 2; ++i)
        if (n.child[static_cast<std::size_t>(i)]) writeNode(out, *n.child[static_cast<std::size_t>(i)], n.id, i);
}

bool parseHex(std::string_view text, Id& out) {
    if (text.empty() || text.size() > 16) return false;
    out = 0;
    for (char c : text) {
        int d = 0;
        if (c >= '0' && c <= '9') d = c - '0';
        else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
        else return false;
        out = (out << 4) | static_cast<Id>(d);
    }
    return true;
}

std::vector<std::string_view> splitWords(std::string_view line) {
    std::vector<std::string_view> words;
    std::size_t i = 0;
    while (i < line.size()) {
        while (i < line.size() && line[i] == ' ') ++i;
        const std::size_t start = i;
        while (i < line.size() && line[i] != ' ') ++i;
        if (i > start) words.push_back(line.substr(start, i - start));
    }
    return words;
}

} // namespace

// ---- Internal hooks --------------------------------------------------------------------------------

namespace dock {

Rect contentRect(const Impl& s, const DockNode& leaf) {
    return {{leaf.rect.min.x, std::min(leaf.rect.max.y, leaf.rect.min.y + tabBarHeight(s))}, leaf.rect.max};
}

void placeAbove(Impl& s, WindowState* w, WindowState* host) {
    if (auto it = std::find(s.order.begin(), s.order.end(), w); it != s.order.end()) s.order.erase(it);
    auto h = std::find(s.order.begin(), s.order.end(), host);
    s.order.insert(h == s.order.end() ? s.order.begin() : h + 1, w);
}

void removeWindow(Impl& s, Id window) {
    auto it = s.dockTabs.find(window);
    if (it == s.dockTabs.end()) return;
    DockNode* node = it->second.node;
    DockSpaceState* sp = it->second.space;
    s.dockTabs.erase(it);
    std::erase(node->windows, window);
    if (node->selected == window) node->selected = node->windows.empty() ? 0 : node->windows.front();
    if (auto w = s.windows.find(window); w != s.windows.end()) {
        w->second->docked = false;
        if (w->second->floatRect.width() > 0.0f) w->second->rect = w->second->floatRect;
    }
    if (node->windows.empty() && node->parent) { // the sibling takes the parent's place
        DockNode* parent = node->parent;
        const std::size_t keep = parent->child[0].get() == node ? 1 : 0;
        std::unique_ptr<DockNode> sibling = std::move(parent->child[keep]);
        parent->child[0].reset();
        parent->child[1].reset();
        adopt(s, *parent, *sibling, sp);
    }
    s.dockDrop = s.dockDropLast = {};
}

void updateDragTarget(Impl& s, const WindowState& w) {
    for (auto& [id, spPtr] : s.dockSpaces) {
        DockSpaceState& sp = *spPtr;
        if (sp.lastFrame != s.frame || !sp.rect.contains(s.mouse)) continue;
        DockNode* root = sp.root.get();
        DockNode* target = root;
        while (!target->leaf()) {
            DockNode* next = nullptr;
            for (auto& c : target->child)
                if (c->visible && c->rect.contains(s.mouse)) next = c.get();
            if (!next) break;
            target = next;
        }
        const bool rootEmpty = !anyVisible(s, *root);
        if (rootEmpty) target = root;
        else if (!target->leaf()) return; // over a splitter

        struct Zone {
            DockNode* node;
            int zone;
            Rect rect;
            float ratio;
        };
        std::vector<Zone> zones;
        const float z = s.px(32.0f), g = s.px(6.0f);
        const Vec2 c = target->rect.center();
        const Rect centre = Rect::xywh(std::round(c.x - z * 0.5f), std::round(c.y - z * 0.5f), z, z);
        zones.push_back({target, kZoneCentre, centre, 0.5f});
        const float need = z * 3.0f + g * 4.0f;
        if (!rootEmpty && target->rect.width() > need && target->rect.height() > need) {
            zones.push_back({target, 1, centre.translate({-(z + g), 0}), 0.5f});
            zones.push_back({target, 2, centre.translate({z + g, 0}), 0.5f});
            zones.push_back({target, 3, centre.translate({0, -(z + g)}), 0.5f});
            zones.push_back({target, 4, centre.translate({0, z + g}), 0.5f});
        }
        if (!rootEmpty && target != root) { // the edges of the whole space
            const Rect r = sp.rect;
            const Vec2 rc = r.center();
            zones.push_back({root, 1, Rect::xywh(r.min.x + g, rc.y - z * 0.5f, z, z), 0.3f});
            zones.push_back({root, 2, Rect::xywh(r.max.x - g - z, rc.y - z * 0.5f, z, z), 0.3f});
            zones.push_back({root, 3, Rect::xywh(rc.x - z * 0.5f, r.min.y + g, z, z), 0.3f});
            zones.push_back({root, 4, Rect::xywh(rc.x - z * 0.5f, r.max.y - g - z, z, z), 0.3f});
        }

        const Style& st = s.style;
        DrawList& list = s.dockOverlay;
        const Zone* hit = nullptr;
        for (const Zone& zn : zones)
            if (zn.rect.contains(s.mouse)) hit = &zn;
        if (hit) {
            s.dockDrop = {w.id, sp.id, hit->node->id, hit->zone, hit->ratio};
            Rect p = hit->node->rect;
            const float rw = p.width() * hit->ratio, rh = p.height() * hit->ratio;
            if (hit->zone == 1) p.max.x = p.min.x + rw;
            if (hit->zone == 2) p.min.x = p.max.x - rw;
            if (hit->zone == 3) p.max.y = p.min.y + rh;
            if (hit->zone == 4) p.min.y = p.max.y - rh;
            list.rectFilled(p, st.accent.fade(0.22f));
            list.rect(p, st.accent, 0.0f, s.px(2.0f));
        }
        for (const Zone& zn : zones) {
            const bool over = &zn == hit;
            list.rectFilled(zn.rect, st.popupBg, s.px(4.0f));
            list.rect(zn.rect, over ? st.accent : st.border, s.px(4.0f), s.px(1.0f));
            Rect icon = zn.rect.expand(-s.px(6.0f));
            const float hw = icon.width() * 0.5f, hh = icon.height() * 0.5f;
            if (zn.zone == 1) icon.max.x -= hw;
            if (zn.zone == 2) icon.min.x += hw;
            if (zn.zone == 3) icon.max.y -= hh;
            if (zn.zone == 4) icon.min.y += hh;
            list.rectFilled(icon, st.accent.fade(over ? 1.0f : 0.55f), s.px(2.0f));
        }
        return;
    }
}

void finishFrame(Context& ctx, Impl& s) {
    TabEvents ev;
    for (auto& [id, sp] : s.dockSpaces) {
        if (sp->lastFrame != s.frame || !sp->host) continue;
        beginHost(ctx, s, *sp);
        tabBars(ctx, s, *sp->root, ev);
        endHost(s);
    }
    if (ev.swapNode) {
        auto& ws = ev.swapNode->windows;
        auto a = std::find(ws.begin(), ws.end(), ev.swapA), b = std::find(ws.begin(), ws.end(), ev.swapB);
        if (a != ws.end() && b != ws.end()) std::iter_swap(a, b);
    }
    if (ev.undock) undockByTab(s, ev.undock, ev.grab);
    if (!s.input.mouseDown[0]) s.tabDrag = {};
    for (auto& [w, t] : s.dockTabs) t.fresh = false;
}

} // namespace dock

// ---- Public API ------------------------------------------------------------------------------------

Id Context::dockSpace(std::string_view name, Rect rect) {
    Impl& s = *m;
    if (!s.inFrame || !s.windowStack.empty()) {
        reportError("dockSpace() must be called at top level, between beginFrame() and endFrame()");
        return 0;
    }
    const Id id = makeId(name);
    auto& slot = s.dockSpaces[id];
    if (!slot) {
        slot = std::make_unique<DockSpaceState>();
        slot->id = id;
        slot->root = std::make_unique<DockNode>();
        slot->root->id = id;
    }
    DockSpaceState& sp = *slot;
    if (!sp.host) {
        auto& ws = s.windows[id ^ kDockSalt];
        if (!ws) {
            ws = std::make_unique<WindowState>();
            ws->id = id ^ kDockSalt;
        }
        sp.host = ws.get();
    }
    WindowState& host = *sp.host;
    if (auto it = std::find(s.order.begin(), s.order.end(), &host); it != s.order.end()) s.order.erase(it);
    s.order.insert(s.order.begin(), &host); // behind every window
    host.flags = WindowNoTitleBar | WindowNoMove | WindowNoResize | WindowNoCollapse | WindowNoScrollbar | WindowNoBackground |
                 WindowNoBringToFront | WindowNoDocking;
    host.layer = Layer::Normal;
    host.hidden = false;
    host.collapsed = false;
    host.lastFrame = s.frame;
    host.rect = host.hitRect = rect;
    sp.rect = rect;
    sp.lastFrame = s.frame;

    // A window released over one of this space's drop targets.
    if (s.released[0] && s.dockDropLast.window != 0 && s.dockDropLast.space == id) {
        const DockDrop d = s.dockDropLast;
        dockInto(s, d.window, d.space, d.node, d.zone, d.ratio);
    }

    layout(s, *sp.root, rect);
    host.list.reset({{0, 0}, s.displaySize});
    beginHost(*this, s, sp);
    splitters(*this, s, *sp.root);
    drawNodes(*this, s, *sp.root, true);
    endHost(s);
    return id;
}

DockSplit Context::dockSplit(Id node, DockSide side, float ratio) {
    DockSpaceState* sp = nullptr;
    DockNode* n = findNode(*m, node, &sp);
    if (!n) {
        reportError("dockSplit(): no dock node with this id (call dockSpace() first)");
        return {};
    }
    return splitNode(*m, sp, *n, side, std::clamp(ratio, 0.05f, 0.95f));
}

void Context::dockWindow(std::string_view title, Id node) {
    DockSpaceState* sp = nullptr;
    if (!findNode(*m, node, &sp)) {
        reportError("dockWindow(): no dock node with this id (call dockSpace() first)");
        return;
    }
    dockInto(*m, hashBytes(title.data(), title.size(), m->idStack.front()), sp->id, node, kZoneCentre, 0.5f);
}

void Context::undockWindow(std::string_view title) {
    dock::removeWindow(*m, hashBytes(title.data(), title.size(), m->idStack.front()));
}

bool Context::isDockSpaceEmpty(Id dockSpace) const {
    return std::none_of(m->dockTabs.begin(), m->dockTabs.end(), [&](const auto& kv) { return kv.second.space && kv.second.space->id == dockSpace; });
}

bool Context::isWindowDocked() const { return m->current() && m->current()->docked; }

std::string Context::saveDockLayout() const {
    std::string out = "loom-dock 1\n";
    std::vector<const DockSpaceState*> spaces;
    for (const auto& [id, sp] : m->dockSpaces) spaces.push_back(sp.get());
    std::sort(spaces.begin(), spaces.end(), [](auto* a, auto* b) { return a->id < b->id; }); // stable output
    for (const DockSpaceState* sp : spaces) {
        out += std::format("space {:x}\n", sp->id);
        writeNode(out, *sp->root, 0, 0);
    }
    return out;
}

bool Context::loadDockLayout(std::string_view text) {
    Impl& s = *m;
    std::unordered_map<Id, std::unique_ptr<DockSpaceState>> spaces;
    std::vector<std::pair<Id, Id>> wins; // window, node
    DockSpaceState* current = nullptr;
    bool header = false;
    while (!text.empty()) {
        const std::size_t nl = text.find('\n');
        const std::string_view line = text.substr(0, nl);
        text = nl == std::string_view::npos ? std::string_view{} : text.substr(nl + 1);
        const auto w = splitWords(line);
        if (w.empty()) continue;
        if (!header) {
            if (w.size() != 2 || w[0] != "loom-dock" || w[1] != "1") return false;
            header = true;
        } else if (w[0] == "space" && w.size() == 2) {
            Id id = 0;
            if (!parseHex(w[1], id) || spaces.contains(id)) return false;
            auto sp = std::make_unique<DockSpaceState>();
            sp->id = id;
            current = sp.get();
            spaces[id] = std::move(sp);
        } else if (w[0] == "node" && w.size() == 7 && current) {
            Id id = 0, parent = 0, selected = 0;
            if (!parseHex(w[1], id) || !parseHex(w[2], parent) || !parseHex(w[6], selected)) return false;
            if (w[3] != "0" && w[3] != "1") return false;
            if (w[4] != "-" && w[4] != "h" && w[4] != "v") return false;
            const std::string ratioText(w[5]);
            char* end = nullptr;
            const float ratio = std::strtof(ratioText.c_str(), &end);
            if (end == ratioText.c_str() || !(ratio > 0.0f && ratio < 1.0f)) return false;
            auto node = std::make_unique<DockNode>();
            node->id = id;
            node->vertical = w[4] == "v";
            node->ratio = ratio;
            node->selected = selected;
            if (parent == 0) {
                if (current->root || id != current->id) return false;
                current->root = std::move(node);
            } else {
                DockNode* p = findIn(current->root.get(), parent);
                const std::size_t slot = w[3] == "1" ? 1 : 0;
                if (!p || p->child[slot] || !p->windows.empty()) return false;
                node->parent = p;
                p->child[slot] = std::move(node);
            }
        } else if (w[0] == "win" && w.size() == 3 && current) {
            Id win = 0, node = 0;
            if (!parseHex(w[1], win) || !parseHex(w[2], node)) return false;
            DockNode* n = findIn(current->root.get(), node);
            if (!n || !n->leaf()) return false;
            if (std::any_of(wins.begin(), wins.end(), [&](const auto& p) { return p.first == win; })) return false;
            n->windows.push_back(win);
            wins.emplace_back(win, node);
        } else {
            return false;
        }
    }
    if (!header) return false;
    for (auto& [id, sp] : spaces) { // every split has both children; every space has a root
        if (!sp->root) return false;
        std::vector<const DockNode*> stack{sp->root.get()};
        while (!stack.empty()) {
            const DockNode* n = stack.back();
            stack.pop_back();
            if (static_cast<bool>(n->child[0]) != static_cast<bool>(n->child[1])) return false;
            for (auto& c : n->child)
                if (c) stack.push_back(c.get());
        }
    }

    // Valid: replace the current layout.
    for (auto& [win, t] : s.dockTabs)
        if (auto it = s.windows.find(win); it != s.windows.end()) it->second->docked = false;
    s.dockTabs.clear();
    for (auto& [id, sp] : spaces)
        if (auto it = s.windows.find(id ^ kDockSalt); it != s.windows.end()) sp->host = it->second.get();
    s.dockSpaces = std::move(spaces);
    for (auto& [id, sp] : s.dockSpaces) {
        std::vector<DockNode*> stack{sp->root.get()};
        while (!stack.empty()) {
            DockNode* n = stack.back();
            stack.pop_back();
            retarget(s, *n, sp.get());
            for (Id win : n->windows) s.dockTabs[win].fresh = true;
            for (auto& c : n->child)
                if (c) stack.push_back(c.get());
        }
    }
    s.dockDrop = s.dockDropLast = {};
    return true;
}

} // namespace loom
