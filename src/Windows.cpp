// Windows, scroll regions, popups and tooltips: the containers that own draw lists and layout.

#include <algorithm>
#include <string>
#include <cmath>

#include "ContextImpl.hpp"

namespace loom {

namespace {

void drawShadow(const Context::Impl& s, DrawList& list, Rect r, float rounding) {
    const float step = s.px(2.0f);
    for (int i = 1; i <= 3; ++i) {
        const float d = step * static_cast<float>(i);
        list.rectFilled(r.expand(d).translate({0, step}), s.style.shadow.fade(0.35f / static_cast<float>(i)), rounding + d);
    }
}

/// Vertical scrollbar: drag the thumb, or press the track to jump. Returns true while dragging.
void scrollbar(Context& ctx, Context::Impl& s, Id id, Rect track, float& scroll, float content, float view) {
    if (content <= view || track.height() <= 0.0f) return;
    const float maxScroll = content - view;
    // Minimum thumb length, unless the track itself is shorter (tiny windows).
    const float thumbH = std::clamp(track.height() * view / content, std::min(s.px(18.0f), track.height()), track.height());
    auto thumbAt = [&](float sc) {
        const float y = track.min.y + (track.height() - thumbH) * (sc / maxScroll);
        return Rect{{track.min.x, y}, {track.max.x, y + thumbH}};
    };
    Rect thumb = thumbAt(scroll);
    float& grab = ctx.state<float>(id);
    const Interaction r = ctx.interact(id, track, InteractNoNav);
    if (r.pressed) grab = thumb.contains(s.mouse) ? s.mouse.y - thumb.min.y : thumbH * 0.5f;
    if (r.held) {
        const float t = (s.mouse.y - grab - track.min.y) / std::max(1.0f, track.height() - thumbH);
        scroll = std::clamp(t, 0.0f, 1.0f) * maxScroll;
        thumb = thumbAt(scroll);
    }
    DrawList& list = ctx.drawList();
    const float radius = track.width() * 0.5f;
    list.rectFilled(track, s.style.frame.fade(0.6f), radius);
    list.rectFilled(thumb.expand(-s.px(1.0f)), (r.hovered || r.held) ? s.style.scrollbarHover : s.style.scrollbar, radius);
}

Rect scrollbarTrack(const Context::Impl& s, Rect body) {
    const float inset = s.px(3.0f);
    const float w = s.px(s.style.scrollbarWidth);
    return {{body.max.x - inset - w, body.min.y + inset}, {body.max.x - inset, body.max.y - inset}};
}

/// Applies the mouse wheel to the innermost hovered scrollable frame.
void applyWheel(Context::Impl& s, const LayoutFrame& f, float& scroll, float content) {
    if (s.wheelConsumed || s.input.wheel.y == 0.0f || content <= f.viewHeight) return;
    if (s.current() != s.hoveredWindow || !f.region.contains(s.mouse)) return;
    scroll -= s.input.wheel.y * s.frameHeight() * 3.0f;
    s.wheelConsumed = true;
}

/// Sets up the body of a window-like container: clip, optional scrollbar, layout frame.
void beginBody(Context::Impl& s, WindowState& w, Rect body, Vec2 pad) {
    Rect inner = body.expand(-pad.x, -pad.y);
    w.hasScrollbar = !(w.flags & WindowNoScrollbar) && w.contentHeight > inner.height();
    if (w.hasScrollbar) inner.max.x = std::min(inner.max.x, scrollbarTrack(s, body).min.x - s.px(4.0f));
    w.scrollY = std::clamp(w.scrollY, 0.0f, std::max(0.0f, w.contentHeight - inner.height()));
    w.clip = body;
    w.list.pushClip(body);
    pushLayout(s, &w, 0, body.intersect(w.list.clip()), inner, w.scrollY, w.hasScrollbar);
}

/// Measures the content, handles wheel + scrollbar and pops everything beginBody pushed.
void endBody(Context& ctx, Context::Impl& s) {
    LayoutFrame& f = s.layout();
    WindowState& w = *f.window;
    w.contentHeight = measuredHeight(s, f);
    w.contentWidth = std::ceil(f.maxRight - f.x0);
    if (!(w.flags & WindowNoScrollbar)) {
        applyWheel(s, f, w.scrollY, w.contentHeight);
        if (w.hasScrollbar) scrollbar(ctx, s, ctx.makeId("#vscroll"), scrollbarTrack(s, w.clip), w.scrollY, w.contentHeight, f.viewHeight);
    }
    w.scrollY = std::clamp(w.scrollY, 0.0f, std::max(0.0f, w.contentHeight - f.viewHeight));
    w.list.popClip();
    s.layouts.pop_back();
    s.windowStack.pop_back();
    s.idStack.pop_back();
}

WindowState& windowFor(Context::Impl& s, Id key) {
    auto& slot = s.windows[key];
    if (!slot) {
        slot = std::make_unique<WindowState>();
        slot->id = key;
    }
    return *slot;
}

/// Keeps a window fully inside the display: shrinks it if it is bigger (down to `minSize`),
/// then moves it. Runs every frame, so windows follow when the host window is resized.
void keepInsideDisplay(const Context::Impl& s, Rect& r, Vec2 minSize) {
    const Vec2 d = s.displaySize;
    const float w = std::max(std::min(r.width(), d.x), std::min(minSize.x, r.width()));
    const float h = std::max(std::min(r.height(), d.y), std::min(minSize.y, r.height()));
    const float x = std::clamp(r.min.x, 0.0f, std::max(0.0f, d.x - w));
    const float y = std::clamp(r.min.y, 0.0f, std::max(0.0f, d.y - h));
    r = Rect::xywh(x, y, w, h);
}

void clampToDisplay(const Context::Impl& s, Rect& r) {
    const Vec2 size = r.size();
    const float x = std::clamp(r.min.x, 0.0f, std::max(0.0f, s.displaySize.x - size.x));
    const float y = std::clamp(r.min.y, 0.0f, std::max(0.0f, s.displaySize.y - size.y));
    r = Rect::xywh(x, y, size.x, size.y);
}

} // namespace

// ---- Windows ------------------------------------------------------------------------------------

void Context::setNextWindowRect(Rect rect) {
    m->hasNextRect = true;
    m->nextRect = rect;
}

bool Context::beginWindow(std::string_view title, const WindowOptions& opt) {
    Impl& s = *m;
    if (!s.inFrame) {
        reportError("beginWindow() outside beginFrame()/endFrame()");
        return false;
    }
    const Id id = makeId(title);
    const bool created = !s.windows.contains(id);
    WindowState& w = windowFor(s, id);
    if (created) {
        w.rect = w.floatRect = opt.initialRect;
        s.order.push_back(&w);
    }
    const bool forced = s.hasNextRect;
    if (forced) w.rect = s.nextRect;
    s.hasNextRect = false;
    if (opt.open && !*opt.open) return false;
    if (w.lastFrame == s.frame) {
        reportError(std::string("two windows titled \"") + std::string(title) + "\" in one frame (add \"##suffix\" to tell them apart)");
        return false;
    }
    w.title.assign(title);

    // --- Docked: the window fills its dock node's content area ---
    if (auto tab = s.dockTabs.find(id); tab != s.dockTabs.end()) {
        if (opt.flags & WindowNoDocking) {
            dock::removeWindow(s, id);
        } else {
            DockTab& t = tab->second;
            t.closable = opt.open != nullptr;
            if (t.closeRequested && opt.open) { // its tab's close button: closed from this frame on
                t.closeRequested = false;
                *opt.open = false;
                DockNode& node = *t.node;
                if (node.selected == id) { // the neighbouring tab takes over now
                    auto it = std::find(node.windows.begin(), node.windows.end(), id);
                    const std::size_t at = static_cast<std::size_t>(it - node.windows.begin());
                    node.selected = node.windows.size() < 2 ? 0 : node.windows[at + 1 < node.windows.size() ? at + 1 : at - 1];
                }
                w.hidden = true;
                return false;
            }
            t.closeRequested = false;
            w.lastFrame = s.frame;
            w.docked = true;
            DockNode& node = *t.node;
            if (!t.space || t.space->lastFrame != s.frame || !node.visible || node.selected != id) {
                w.hidden = true; // another tab is selected, or its dock space was not submitted
                return false;
            }
            w.flags = opt.flags | WindowNoTitleBar | WindowNoMove | WindowNoResize | WindowNoCollapse | WindowNoBringToFront;
            w.layer = Layer::Normal;
            w.hidden = false;
            w.collapsed = false;
            w.rect = w.hitRect = dock::contentRect(s, node);
            dock::placeAbove(s, &w, t.space->host);
            s.windowStack.push_back(&w);
            s.idStack.push_back(id);
            w.list.reset({{0, 0}, s.displaySize});
            s.applyDisabledAlpha();
            if (!(w.flags & WindowNoBackground)) w.list.rectFilled(w.rect, s.style.windowBg);
            beginBody(s, w, w.rect, {s.px(s.style.windowPadding.x), s.px(s.style.windowPadding.y)});
            pushScope(ScopeKind::Window, displayText(title));
            return true;
        }
    }
    w.docked = false;

    w.flags = opt.flags;
    w.layer = Layer::Normal;
    w.hidden = false;
    w.lastFrame = s.frame;
    const Style& st = s.style;
    const bool hasTitle = !(w.flags & WindowNoTitleBar);
    const float titleH = hasTitle ? s.titleHeight() : 0.0f;
    const Vec2 pad{s.px(st.windowPadding.x), s.px(st.windowPadding.y)};
    const float rounding = s.px(st.windowRounding);

    if ((w.flags & WindowAutoSize) && w.contentWidth > 0.0f) {
        w.rect.max.x = w.rect.min.x + w.contentWidth + pad.x * 2.0f;
        w.rect.max.y = w.rect.min.y + titleH + w.contentHeight + pad.y * 2.0f;
    }
    const float minSize = s.px(st.minWindowSize);
    if (!forced) {
        w.rect.max.x = std::max(w.rect.max.x, w.rect.min.x + minSize);
        w.rect.max.y = std::max(w.rect.max.y, w.rect.min.y + titleH + pad.y * 2.0f);
        keepInsideDisplay(s, w.rect, {minSize, titleH + pad.y * 2.0f});
    }

    s.windowStack.push_back(&w);
    s.idStack.push_back(id);
    w.list.reset({{0, 0}, s.displaySize});
    s.applyDisabledAlpha();

    // --- Title bar controls (claimed before the content, so they win overlaps) ---
    const Rect titleRect{w.rect.min, {w.rect.max.x, w.rect.min.y + titleH}};
    bool toggleCollapse = false;
    Rect collapseRect, closeRect;
    Interaction collapseHit, closeHit;
    if (hasTitle) {
        if (!(w.flags & WindowNoCollapse)) {
            collapseRect = Rect::xywh(titleRect.min.x + s.px(4.0f), titleRect.min.y, titleH - s.px(4.0f), titleH);
            collapseHit = interact(makeId("#collapse"), collapseRect, InteractNoNav);
            toggleCollapse |= collapseHit.clicked;
        }
        if (opt.open) {
            closeRect = Rect::xywh(titleRect.max.x - titleH, titleRect.min.y, titleH, titleH);
            closeHit = interact(makeId("#close"), closeRect, InteractNoNav);
            if (closeHit.clicked) *opt.open = false;
        }
        const Interaction drag = interact(makeId("#title"), titleRect, InteractNoNav);
        if (drag.pressed) w.dragOffset = s.mouse - w.rect.min;
        if (drag.doubleClicked && !(w.flags & WindowNoCollapse)) toggleCollapse = true;
        if (drag.held && !(w.flags & WindowNoMove) && !forced) {
            const Vec2 size = w.rect.size();
            Vec2 pos = s.mouse - w.dragOffset;
            pos.x = std::clamp(pos.x, 0.0f, std::max(0.0f, s.displaySize.x - size.x));
            pos.y = std::clamp(pos.y, 0.0f, std::max(0.0f, s.displaySize.y - size.y));
            w.rect = Rect::xywh(pos.x, pos.y, size.x, size.y);
        }
        if (drag.held && !(w.flags & WindowNoDocking) && !forced) dock::updateDragTarget(s, w);
    }
    if (toggleCollapse) w.collapsed = !w.collapsed;

    // --- Resize grip (bottom-right) ---
    Interaction grip;
    Rect gripRect;
    const bool resizable = !(w.flags & (WindowNoResize | WindowAutoSize)) && !w.collapsed && !forced;
    if (resizable) {
        const float g = s.px(14.0f);
        gripRect = {w.rect.max - Vec2{g, g}, w.rect.max};
        grip = interact(makeId("#resize"), gripRect, InteractNoNav);
        if (grip.pressed) w.dragOffset = w.rect.max - s.mouse;
        if (grip.held) {
            w.rect.max = s.mouse + w.dragOffset;
            w.rect.max.x = std::max(w.rect.max.x, w.rect.min.x + minSize);
            w.rect.max.y = std::max(w.rect.max.y, w.rect.min.y + titleH + minSize * 0.5f);
            w.rect.max.x = std::min(w.rect.max.x, std::max(s.displaySize.x, w.rect.min.x + minSize));
            w.rect.max.y = std::min(w.rect.max.y, std::max(s.displaySize.y, w.rect.min.y + titleH + minSize * 0.5f));
        }
        if (grip.hovered || grip.held) setCursor(Cursor::ResizeNWSE);
    }

    if (!forced && !w.collapsed) w.floatRect = w.rect;

    // --- Frame drawing ---
    DrawList& list = w.list;
    const Rect frameRect = w.collapsed ? titleRect : w.rect;
    w.hitRect = frameRect;
    const bool front = !s.order.empty() && s.order.back() == &w;
    if (!(w.flags & WindowNoBackground)) {
        drawShadow(s, list, frameRect, rounding);
        list.rectFilled(frameRect, st.windowBg, rounding);
    }
    if (hasTitle) {
        list.rectFilled(titleRect, front ? st.titleBgActive : st.titleBg, rounding, w.collapsed ? CornerAll : CornerTop);
        float textX = titleRect.min.x + pad.x;
        if (!(w.flags & WindowNoCollapse)) {
            const Vec2 c = collapseRect.center();
            const float a = std::round(font().lineHeight() * 0.22f);
            const Color col = collapseHit.hovered ? st.text : st.textDim;
            if (w.collapsed) list.triangleFilled({c.x - a * 0.6f, c.y - a}, {c.x + a, c.y}, {c.x - a * 0.6f, c.y + a}, col);
            else list.triangleFilled({c.x - a, c.y - a * 0.6f}, {c.x + a, c.y - a * 0.6f}, {c.x, c.y + a}, col);
            textX = collapseRect.max.x + s.px(2.0f);
        }
        const float textRight = opt.open ? closeRect.min.x : titleRect.max.x - pad.x;
        list.textInRect(font(), {{textX, titleRect.min.y}, {textRight, titleRect.max.y}}, st.text, displayText(title));
        if (opt.open) {
            const Vec2 c = closeRect.center();
            const float a = std::round(font().lineHeight() * 0.22f);
            if (closeHit.hovered) list.circleFilled(c, a * 2.0f, st.buttonHover);
            const Color col = closeHit.hovered ? st.text : st.textDim;
            list.line({c.x - a, c.y - a}, {c.x + a, c.y + a}, col, s.px(1.5f));
            list.line({c.x + a, c.y - a}, {c.x - a, c.y + a}, col, s.px(1.5f));
        }
    }
    if (!(w.flags & WindowNoBackground)) list.rect(frameRect, st.border, rounding, s.px(st.borderWidth));
    if (resizable) {
        const Color col = (grip.hovered || grip.held) ? st.accent : st.border;
        const Vec2 br = w.rect.max - Vec2{s.px(3.0f), s.px(3.0f)};
        const float g = s.px(10.0f);
        list.triangleFilled(br, {br.x, br.y - g}, {br.x - g, br.y}, col);
    }

    if (w.collapsed) {
        s.windowStack.pop_back();
        s.idStack.pop_back();
        return false;
    }
    beginBody(s, w, {{w.rect.min.x, titleRect.max.y}, w.rect.max}, pad);
    pushScope(ScopeKind::Window, displayText(title));
    return true;
}

void Context::endWindow() {
    if (!popScope(ScopeKind::Window)) return;
    endBody(*this, *m);
}

bool Context::isWindowHovered() const { return m->current() && m->current() == m->hoveredWindow; }
bool Context::isAnyWindowHovered() const { return m->hoveredWindow != nullptr; }

// ---- Scroll regions -------------------------------------------------------------------------------

bool Context::beginScrollRegion(Id id, Rect rect) {
    Impl& s = *m;
    pushScope(ScopeKind::ScrollRegion);
    if (!s.current()) {
        reportError("beginScrollRegion() outside a window");
        return true;
    }
    ScrollState& st = state<ScrollState>(id);
    const float pad = s.px(4.0f);
    Rect inner = rect.expand(-pad);
    const bool bar = st.contentHeight > inner.height();
    if (bar) inner.max.x = std::min(inner.max.x, scrollbarTrack(s, rect).min.x - s.px(3.0f));
    st.scrollY = std::clamp(st.scrollY, 0.0f, std::max(0.0f, st.contentHeight - inner.height()));
    DrawList& list = s.current()->list;
    list.pushClip(rect);
    pushLayout(s, s.current(), id, list.clip(), inner, st.scrollY, bar);
    return true;
}

void Context::endScrollRegion() {
    Impl& s = *m;
    if (!popScope(ScopeKind::ScrollRegion) || s.layouts.empty() || s.layout().scrollId == 0) return;
    LayoutFrame& f = s.layout();
    ScrollState& st = state<ScrollState>(f.scrollId);
    st.contentHeight = measuredHeight(s, f);
    applyWheel(s, f, st.scrollY, st.contentHeight);
    if (f.hasScrollbar) {
        const Rect track = scrollbarTrack(s, {{f.region.min.x, f.region.min.y}, {f.region.max.x, f.region.max.y}});
        scrollbar(*this, s, f.scrollId ^ 0x5c5c, track, st.scrollY, st.contentHeight, f.viewHeight);
    }
    st.scrollY = std::clamp(st.scrollY, 0.0f, std::max(0.0f, st.contentHeight - f.viewHeight));
    s.current()->list.popClip();
    s.layouts.pop_back();
}

// ---- Popups -----------------------------------------------------------------------------------------

void Context::openPopup(Id id) {
    openPopupAt(id, m->lastItem != 0 ? m->lastItemRect : Rect{m->mouse, m->mouse});
}

void Context::openPopupAt(Id id, Rect anchor) {
    Impl& s = *m;
    std::size_t depth = 0;
    if (!s.popupBuildStack.empty()) { // opened from inside a popup: keep the chain up to it
        const Id parent = s.popupBuildStack.back();
        for (std::size_t i = 0; i < s.popups.size(); ++i)
            if (s.popups[i].id == parent) depth = i + 1;
    }
    if (depth < s.popups.size() && s.popups[depth].id == id) return; // already open here
    s.popups.resize(depth);
    s.popups.push_back({id, anchor, s.frame, true});
}

bool Context::isPopupOpen(Id id) const {
    return std::any_of(m->popups.begin(), m->popups.end(), [id](const PopupEntry& p) { return p.id == id; });
}

bool Context::beginPopup(Id id, const PopupOptions& opt) {
    Impl& s = *m;
    auto entry = std::find_if(s.popups.begin(), s.popups.end(), [id](const PopupEntry& p) { return p.id == id; });
    if (entry == s.popups.end()) return false;
    entry->seen = true;
    const Rect anchor = entry->anchor;

    WindowState& w = windowFor(s, id ^ kPopupSalt);
    // A popup not shown last frame is laid out once invisibly to measure its size.
    w.hidden = w.lastFrame + 1 != s.frame;
    w.lastFrame = s.frame;
    w.layer = Layer::Popup;
    w.flags = WindowNoTitleBar | WindowNoMove | WindowNoResize | WindowAutoSize;
    w.collapsed = false;

    const Vec2 pad{s.px(4.0f), s.px(4.0f)};
    const float minW = opt.minWidth > 0.0f ? opt.minWidth : (anchor.width() > 1.0f ? anchor.width() : s.px(160.0f));
    const float width = std::max(minW, w.contentWidth + pad.x * 2.0f);
    const float height = std::min(w.contentHeight + pad.y * 2.0f, s.displaySize.y - s.px(8.0f));
    Rect r = Rect::xywh(anchor.min.x, anchor.max.y + s.px(2.0f), width, height);
    if (r.max.y > s.displaySize.y && anchor.min.y - height - s.px(2.0f) >= 0.0f)
        r = Rect::xywh(anchor.min.x, anchor.min.y - height - s.px(2.0f), width, height);
    clampToDisplay(s, r);
    w.rect = r;
    w.hitRect = r;

    s.windowStack.push_back(&w);
    s.idStack.push_back(id);
    s.popupBuildStack.push_back(id);
    w.list.reset({{0, 0}, s.displaySize});
    s.applyDisabledAlpha();
    const float rounding = s.px(s.style.rounding);
    drawShadow(s, w.list, r, rounding);
    w.list.rectFilled(r, s.style.popupBg, rounding);
    w.list.rect(r, s.style.border, rounding, s.px(s.style.borderWidth));
    beginBody(s, w, r, pad);
    pushScope(ScopeKind::Popup);
    return true;
}

void Context::endPopup() {
    if (!popScope(ScopeKind::Popup)) return;
    endBody(*this, *m);
    m->popupBuildStack.pop_back();
}

bool Context::beginModal(Id id, std::string_view title, const ModalOptions& opt) {
    Impl& s = *m;
    auto entry = std::find_if(s.popups.begin(), s.popups.end(), [id](const PopupEntry& p) { return p.id == id; });
    if (entry == s.popups.end()) return false;
    if (opt.open && !*opt.open) {
        s.popups.erase(entry, s.popups.end());
        return false;
    }
    entry->seen = true;
    entry->modal = true;
    entry->closeOnEscape = opt.closeOnEscape;

    WindowState& w = windowFor(s, id ^ kPopupSalt);
    w.hidden = w.lastFrame + 1 != s.frame; // measuring pass, as for popups
    if (w.hidden) s.focus = 0;             // typing goes to the dialog, not to a field behind it
    w.lastFrame = s.frame;
    w.layer = Layer::Popup;
    w.flags = WindowNoTitleBar | WindowNoMove | WindowNoResize | WindowAutoSize;
    w.collapsed = false;

    const Style& st = s.style;
    const std::string_view shown = displayText(title);
    const float titleH = s.titleHeight();
    const Vec2 pad{s.px(st.windowPadding.x), s.px(st.windowPadding.y)};
    const float titleW = s.font().measure(shown) + pad.x * 2.0f + (opt.open ? titleH : 0.0f);
    const float width = std::min(std::max({opt.minWidth, w.contentWidth + pad.x * 2.0f, titleW, s.px(200.0f)}), s.displaySize.x - s.px(16.0f));
    const float height = std::min(titleH + w.contentHeight + pad.y * 2.0f, s.displaySize.y - s.px(16.0f));
    const Rect r = Rect::xywh(std::round((s.displaySize.x - width) * 0.5f), std::round((s.displaySize.y - height) * 0.5f), width, height);
    w.rect = r;
    w.hitRect = r;

    s.windowStack.push_back(&w);
    s.idStack.push_back(id);
    s.popupBuildStack.push_back(id);
    w.list.reset({{0, 0}, s.displaySize});
    s.applyDisabledAlpha();
    DrawList& list = w.list;
    list.rectFilled({{0, 0}, s.displaySize}, st.modalDim);
    const float rounding = s.px(st.windowRounding);
    drawShadow(s, list, r, rounding);
    list.rectFilled(r, st.popupBg, rounding);
    const Rect titleRect{r.min, {r.max.x, r.min.y + titleH}};
    list.rectFilled(titleRect, st.titleBgActive, rounding, CornerTop);
    Rect textRect{{titleRect.min.x + pad.x, titleRect.min.y}, {titleRect.max.x - pad.x, titleRect.max.y}};
    if (opt.open) {
        const Rect closeRect = Rect::xywh(titleRect.max.x - titleH, titleRect.min.y, titleH, titleH);
        const Interaction closeHit = interact(makeId("#close"), closeRect, InteractNoNav);
        if (closeHit.clicked) {
            *opt.open = false;
            closeCurrentPopup();
        }
        const Vec2 c = closeRect.center();
        const float a = std::round(s.font().lineHeight() * 0.22f);
        if (closeHit.hovered) list.circleFilled(c, a * 2.0f, st.buttonHover);
        const Color col = closeHit.hovered ? st.text : st.textDim;
        list.line({c.x - a, c.y - a}, {c.x + a, c.y + a}, col, s.px(1.5f));
        list.line({c.x + a, c.y - a}, {c.x - a, c.y + a}, col, s.px(1.5f));
        textRect.max.x = closeRect.min.x;
    }
    list.textInRect(s.font(), textRect, st.text, shown);
    list.rect(r, st.border, rounding, s.px(st.borderWidth));
    beginBody(s, w, {{r.min.x, titleRect.max.y}, r.max}, pad);
    pushScope(ScopeKind::Modal, shown);
    return true;
}

void Context::endModal() {
    if (!popScope(ScopeKind::Modal)) return;
    endBody(*this, *m);
    m->popupBuildStack.pop_back();
}

void Context::closeCurrentPopup() {
    Impl& s = *m;
    if (s.popupBuildStack.empty()) return;
    const Id id = s.popupBuildStack.back();
    for (std::size_t i = 0; i < s.popups.size(); ++i)
        if (s.popups[i].id == id) {
            s.popups.resize(i);
            break;
        }
}

void Context::closeAllPopups() { m->popups.clear(); }

bool Context::wasPopupClosedByThisPress(Id id) const {
    return std::find(m->closedByPress.begin(), m->closedByPress.end(), id) != m->closedByPress.end();
}

// ---- Tooltip ------------------------------------------------------------------------------------------

bool Context::beginTooltip() {
    Impl& s = *m;
    const bool sameOwner = s.tooltipOwner == s.lastItem;
    s.tooltipOwner = s.lastItem;
    beginOverlay(kTooltipId);
    if (!sameOwner) m->windows[kTooltipId]->hidden = true; // new owner: measure first
    pushScope(ScopeKind::Tooltip);
    return true;
}

void Context::beginOverlay(Id key) {
    Impl& s = *m;
    WindowState& w = windowFor(s, key);
    w.hidden = w.lastFrame + 1 != s.frame;
    w.lastFrame = s.frame;
    w.layer = Layer::Tooltip;
    w.flags = WindowNoTitleBar | WindowNoMove | WindowNoResize | WindowAutoSize | WindowNoScrollbar;
    const Vec2 pad{s.px(8.0f), s.px(5.0f)};
    const Vec2 size{w.contentWidth + pad.x * 2.0f, w.contentHeight + pad.y * 2.0f};
    Rect r = Rect::xywh(s.mouse.x + s.px(14.0f), s.mouse.y + s.px(18.0f), size.x, size.y);
    if (r.max.y > s.displaySize.y) r = r.translate({0, -(size.y + s.px(24.0f))});
    clampToDisplay(s, r);
    w.rect = r;
    w.hitRect = {}; // overlays never take the mouse

    s.windowStack.push_back(&w);
    s.idStack.push_back(key);
    w.list.reset({{0, 0}, s.displaySize});
    s.applyDisabledAlpha();
    const float rounding = s.px(s.style.rounding);
    drawShadow(s, w.list, r, rounding);
    w.list.rectFilled(r, s.style.popupBg, rounding);
    w.list.rect(r, s.style.border, rounding, s.px(s.style.borderWidth));
    beginBody(s, w, r, pad);
}

void Context::endOverlay() { endBody(*this, *m); }

void Context::endTooltip() {
    if (!popScope(ScopeKind::Tooltip)) return;
    endOverlay();
}

} // namespace loom
