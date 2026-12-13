#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "ContextImpl.hpp"

namespace loom {

namespace {
constexpr std::uint64_t kFnvOffset = 0xcbf29ce484222325ull;
constexpr std::uint64_t kFnvPrime = 0x100000001b3ull;
} // namespace

Id hashBytes(const void* data, std::size_t size, Id seed) {
    std::uint64_t h = seed ^ kFnvOffset;
    const auto* p = static_cast<const unsigned char*>(data);
    for (std::size_t i = 0; i < size; ++i) {
        h ^= p[i];
        h *= kFnvPrime;
    }
    return h == 0 ? 1 : h; // 0 means "no id"
}

namespace {
constexpr std::uint64_t kStateGcInterval = 120; ///< frames between sweeps
constexpr std::uint64_t kStateMaxAge = 600;     ///< frames an unused state survives


int button(MouseButton b) { return static_cast<int>(b); }

struct ScopeNames {
    const char* begin;
    const char* end;
};
ScopeNames scopeNames(ScopeKind k) {
    switch (k) {
    case ScopeKind::Window: return {"beginWindow", "endWindow"};
    case ScopeKind::Popup: return {"beginPopup", "endPopup"};
    case ScopeKind::Modal: return {"beginModal", "endModal"};
    case ScopeKind::Column: return {"pushColumn", "popColumn"};
    case ScopeKind::DragSource: return {"beginDragSource", "endDragSource"};
    case ScopeKind::DropTarget: return {"beginDropTarget", "endDropTarget"};
    case ScopeKind::Table: return {"beginTable", "endTable"};
    case ScopeKind::Style: return {"pushStyle", "popStyle"};
    case ScopeKind::Tooltip: return {"beginTooltip", "endTooltip"};
    case ScopeKind::ScrollRegion: return {"beginScrollRegion", "endScrollRegion"};
    case ScopeKind::Row: return {"beginRow", "endRow"};
    case ScopeKind::Disabled: return {"beginDisabled", "endDisabled"};
    case ScopeKind::Child: return {"beginChild", "endChild"};
    case ScopeKind::Panel: return {"beginPanel", "endPanel"};
    case ScopeKind::TabBar: return {"beginTabBar", "endTabBar"};
    case ScopeKind::TreeNode: return {"beginTreeNode", "endTreeNode"};
    case ScopeKind::Menu: return {"beginMenu", "endMenu"};
    case ScopeKind::MenuBar: return {"beginMenuBar", "endMenuBar"};
    case ScopeKind::ContextMenu: return {"beginContextMenu", "endContextMenu"};
    case ScopeKind::Custom: break;
    }
    return {"begin (custom)", "end (custom)"};
}

std::string describe(const ScopeEntry& e) {
    std::string out = scopeNames(e.kind).begin;
    out += "(";
    if (!e.name.empty()) out.append("\"").append(e.name).append("\"");
    out += ")";
    return out;
}

void defaultErrorHandler(std::string_view message) {
    std::fprintf(stderr, "loom: %.*s\n", static_cast<int>(message.size()), message.data());
#ifndef NDEBUG
    std::abort(); // debug builds stop at the first misuse, like an assert
#endif
}
} // namespace

void Context::Impl::error(std::string_view message) const {
    if (errorHandler) errorHandler(message);
    else defaultErrorHandler(message);
}

// ---- Errors & scopes ---------------------------------------------------------------------------

void Context::setErrorHandler(ErrorHandler handler) { m->errorHandler = std::move(handler); }
void Context::reportError(std::string_view message) { m->error(message); }

void Context::pushScope(ScopeKind kind, std::string_view name) {
    char* copy = name.empty() ? nullptr : m->arena.allocate(name.size(), 1);
    if (copy) std::copy(name.begin(), name.end(), copy);
    m->scopes.push_back({kind, copy ? std::string_view(copy, name.size()) : std::string_view{}});
}

bool Context::popScope(ScopeKind kind) {
    if (m->scopes.empty()) {
        m->error(std::string(scopeNames(kind).end) + "() without a matching " + scopeNames(kind).begin + "()");
        return false;
    }
    const ScopeEntry& top = m->scopes.back();
    if (top.kind != kind) {
        m->error(std::string(scopeNames(kind).end) + "() does not match the innermost open scope, " + describe(top) +
                 "; close it with " + scopeNames(top.kind).end + "() first");
        return false;
    }
    m->scopes.pop_back();
    return true;
}

// ---- Disabled ----------------------------------------------------------------------------------

bool Context::beginDisabled(bool disabled) {
    m->disabledStack.push_back(disabled);
    if (disabled) ++m->disabledCount;
    m->applyDisabledAlpha();
    pushScope(ScopeKind::Disabled);
    return true;
}

void Context::endDisabled() {
    if (!popScope(ScopeKind::Disabled)) return;
    if (m->disabledStack.back()) --m->disabledCount;
    m->disabledStack.pop_back();
    m->applyDisabledAlpha();
}

bool Context::isDisabled() const noexcept { return m->disabled(); }

Vec2 Context::takeMouseWheel(Rect rect) {
    if (m->wheelConsumed || (m->input.wheel.x == 0.0f && m->input.wheel.y == 0.0f) || !isMouseOver(rect)) return {};
    m->wheelConsumed = true;
    return m->input.wheel;
}

// ---- Drag and drop ------------------------------------------------------------------------------

bool Context::beginDragSource() {
    Impl& s = *m;
    const Id id = s.lastItem;
    if (id == 0 || s.disabled() || !s.input.mouseDown[0] || s.dragCancelled == id) return false;
    if (!(s.drag.active && s.drag.source == id)) {
        if (s.active != id || s.drag.active) return false;
        const Vec2 d = s.mouse - s.pressPos;
        const float threshold = s.px(4.0f);
        if (d.x * d.x + d.y * d.y < threshold * threshold) return false;
        s.drag = {};
        s.drag.active = true;
        s.drag.source = id;
    }
    s.dragSourceSeen = true;
    beginOverlay(kDragPreviewId);
    pushScope(ScopeKind::DragSource);
    return true;
}

void Context::setDragPayload(std::string_view type, std::span<const std::byte> data) {
    Impl& s = *m;
    if (!s.drag.active || s.scopes.empty() || s.scopes.back().kind != ScopeKind::DragSource)
        return s.error("setDragPayload() outside beginDragSource()/endDragSource()");
    s.drag.type.assign(type);
    s.drag.data.assign(data.begin(), data.end());
}

void Context::endDragSource() {
    if (!popScope(ScopeKind::DragSource)) return;
    endOverlay();
}

bool Context::beginDropTarget() {
    Impl& s = *m;
    if (!s.drag.active || s.lastItem == 0 || s.lastItem == s.drag.source || !isMouseOver(s.lastItemRect)) return false;
    s.dropTargetRect = s.lastItemRect;
    pushScope(ScopeKind::DropTarget);
    return true;
}

const DragPayload* Context::acceptDragPayload(std::string_view type) {
    Impl& s = *m;
    if (s.scopes.empty() || s.scopes.back().kind != ScopeKind::DropTarget) {
        s.error("acceptDragPayload() outside beginDropTarget()/endDropTarget()");
        return nullptr;
    }
    if (!s.drag.active || s.drag.type != type) return nullptr;
    if (WindowState* w = s.current())
        w->list.rect(s.dropTargetRect.expand(s.px(1.0f)), s.style.accent, s.px(s.style.rounding), s.px(2.0f));
    if (!s.released[0]) return nullptr;
    s.payloadView = {s.drag.type, s.drag.data, s.drag.source, true};
    return &s.payloadView;
}

void Context::endDropTarget() { (void)popScope(ScopeKind::DropTarget); }

const DragPayload* Context::dragPayload() const noexcept {
    if (!m->drag.active) return nullptr;
    m->payloadView = {m->drag.type, m->drag.data, m->drag.source, false};
    return &m->payloadView;
}

// ---- Item state --------------------------------------------------------------------------------

namespace {
void beginEditSession(Context::Impl& s, Id id) {
    s.activatedThisFrame = id;
    s.sessionId = id;
    s.sessionEdited = false;
}
/// Tab-order bookkeeping: items register in submission order while a request is pending.
void navRegister(Context::Impl& s, Id id) {
    if (s.navRequest == 0 || s.current() != s.navWindow || id == 0) return;
    if (s.navFirst == 0) s.navFirst = id;
    s.navLast = id;
    if (s.navRequest > 0) {
        if (s.navFoundCurrent && s.navResult == 0) s.navResult = id;
        if (id == s.navId) s.navFoundCurrent = true;
    } else {
        if (id == s.navId && !s.navFoundCurrent) {
            s.navResult = s.navPrev;
            s.navFoundCurrent = true;
        }
        if (id != s.navId) s.navPrev = id;
    }
}

bool activeNow(const Context::Impl& s, Id id) { return id != 0 && (s.active == id || s.focus == id); }
bool activeBefore(const Context::Impl& s, Id id) {
    return id != 0 && (s.activePrevFrame == id || s.focusPrevFrame == id || s.activatedThisFrame == id);
}
} // namespace

bool Context::isItemActive() const noexcept { return activeNow(*m, m->lastItem); }
bool Context::isItemActivated() const noexcept {
    return activeNow(*m, m->lastItem) && m->activePrevFrame != m->lastItem && m->focusPrevFrame != m->lastItem;
}
bool Context::isItemDeactivated() const noexcept { return activeBefore(*m, m->lastItem) && !activeNow(*m, m->lastItem); }
bool Context::isItemDeactivatedAfterEdit() const noexcept {
    return isItemDeactivated() && m->sessionId == m->lastItem && m->sessionEdited;
}
bool Context::isItemEdited() const noexcept { return m->editedId == m->lastItem && m->editedFrame == m->frame && m->lastItem != 0; }

void Context::markItemEdited(Id id) {
    m->editedId = id;
    m->editedFrame = m->frame;
    if (m->sessionId != id) m->sessionId = id;
    m->sessionEdited = true;
}

// ---- Setup ---------------------------------------------------------------------------------------

Context::Context(FontAtlas& atlas, Font& font) : m(std::make_unique<Impl>()) {
    m->atlas = &atlas;
    m->fontStack.push_back(&font);
    m->scale = atlas.scale();
    m->idStack.push_back(0);
}

Context::~Context() = default;

Style& Context::style() noexcept { return m->style; }
FontAtlas& Context::atlas() noexcept { return *m->atlas; }
Font& Context::font() noexcept { return m->font(); }
void Context::pushFont(Font& font) { m->fontStack.push_back(&font); }
void Context::popFont() {
    if (m->fontStack.size() <= 1) return m->error("popFont() without a matching pushFont()");
    m->fontStack.pop_back();
}

void Context::pushStyle() {
    m->styleStack.push_back(m->style);
    pushScope(ScopeKind::Style);
}

void Context::popStyle() {
    if (!popScope(ScopeKind::Style) || m->styleStack.empty()) return;
    m->style = m->styleStack.back();
    m->styleStack.pop_back();
}

void Context::setScale(float scale) {
    if (scale <= 0.0f) return;
    m->scale = scale;
    m->atlas->setScale(scale);
}
float Context::scale() const noexcept { return m->scale; }
float Context::px(float logical) const noexcept { return m->px(logical); }

void Context::setClipboardHandlers(std::function<std::string()> get, std::function<void(std::string_view)> set) {
    m->getClipboard = std::move(get);
    m->setClipboard = std::move(set);
}
std::string Context::clipboardText() const { return m->getClipboard ? m->getClipboard() : m->fallbackClipboard; }
void Context::setClipboardText(std::string_view text) {
    if (m->setClipboard) m->setClipboard(text);
    else m->fallbackClipboard = std::string(text);
}

// ---- Frame -----------------------------------------------------------------------------------------

void Context::beginFrame(const Input& input, Vec2 displaySize) {
    if (m->inFrame) {
        m->error("beginFrame() called twice without endFrame()");
        (void)endFrame(); // recover: close the unfinished frame
    }
    m->inFrame = true;
    ++m->frame;
    m->input = input;
    m->displaySize = displaySize;
    m->mouse = input.mousePos;
    m->output = {};
    m->arena.reset();
    m->wheelConsumed = false;
    m->hot = 0;
    m->activeSeen = false;
    m->focusSeen = false;
    m->hoverSeen = false;
    m->lastItem = 0;
    m->lastItemHovered = false;
    m->activePrevFrame = m->active;
    m->focusPrevFrame = m->focus;
    m->activatedThisFrame = 0;
    m->dragSourceSeen = false;
    m->dockDropLast = m->dockDrop;
    m->dockDrop = {};
    m->dockOverlay.reset({{0, 0}, displaySize});

    m->pressed.fill(false);
    m->released.fill(false);
    for (const MouseButtonEvent& e : input.mouseEvents) {
        if (e.down) {
            m->pressed[static_cast<std::size_t>(button(e.button))] = true;
            m->clicks[static_cast<std::size_t>(button(e.button))] = e.clicks;
            if (e.button == MouseButton::Left) m->pressPos = input.mousePos;
        } else {
            m->released[static_cast<std::size_t>(button(e.button))] = true;
        }
    }

    // Hover is decided from last frame's rectangles, top layer first.
    auto shownLastFrame = [&](const WindowState* w) { return w->lastFrame + 1 == m->frame && !w->hidden; };
    m->hoveredWindow = nullptr;
    // A modal blocks everything below it: only it and the popups above it can be hovered.
    const bool modalOpen = std::any_of(m->popups.begin(), m->popups.end(), [](const PopupEntry& p) { return p.modal; });
    for (auto it = m->popups.rbegin(); it != m->popups.rend() && !m->hoveredWindow; ++it) {
        auto found = m->windows.find(it->id ^ kPopupSalt);
        if (found != m->windows.end() && shownLastFrame(found->second.get()) && found->second->hitRect.contains(m->mouse))
            m->hoveredWindow = found->second.get();
        if (it->modal) break;
    }
    for (auto it = m->order.rbegin(); it != m->order.rend() && !m->hoveredWindow && !modalOpen; ++it)
        if (shownLastFrame(*it) && (*it)->hitRect.contains(m->mouse)) m->hoveredWindow = *it;

    // A press outside the popups closes them (those above the clicked one).
    const bool anyPress = m->pressed[0] || m->pressed[1] || m->pressed[2];
    if (anyPress && !m->popups.empty()) {
        std::size_t keep = 0;
        for (std::size_t i = m->popups.size(); i-- > 0;) {
            auto found = m->windows.find(m->popups[i].id ^ kPopupSalt);
            if (found != m->windows.end() && found->second.get() == m->hoveredWindow) {
                keep = i + 1;
                break;
            }
        }
        for (std::size_t i = 0; i < m->popups.size(); ++i) // clicks outside never close a modal
            if (m->popups[i].modal) keep = std::max(keep, i + 1);
        for (std::size_t i = keep; i < m->popups.size(); ++i) m->closedByPress.push_back(m->popups[i].id);
        m->popups.resize(keep);
    }
    // Escape cancels a drag first, then closes the top popup.
    for (const KeyEvent& k : input.keys)
        if (k.key == Key::Escape && m->drag.active) {
            m->dragCancelled = m->drag.source;
            m->drag = {};
            m->input.keys.clear(); // consumed
            break;
        }
    for (const KeyEvent& k : m->input.keys)
        if (k.key == Key::Escape && !m->popups.empty() && m->focus == 0 &&
            (!m->popups.back().modal || m->popups.back().closeOnEscape))
            m->popups.pop_back();

    // Keyboard navigation requests. Keys go to a text field being edited, except Tab, which
    // leaves the field (its text is already written) and moves on.
    m->navRequest = 0;
    m->navActivate = false;
    m->navStep = 0;
    m->navFoundCurrent = false;
    m->navPrev = m->navFirst = m->navLast = m->navResult = 0;
    if (anyPress) m->navVisible = false;
    for (const KeyEvent& k : m->input.keys) {
        if (k.key == Key::Tab) m->navRequest = m->input.mods.shift ? -1 : 1;
        if (m->focus != 0) continue;
        if (k.key == Key::Down) m->navRequest = 1;
        else if (k.key == Key::Up) m->navRequest = -1;
        else if ((k.key == Key::Space || k.key == Key::Enter) && m->navVisible && m->navId != 0) m->navActivate = true;
        else if (k.key == Key::Left && m->navVisible) --m->navStep; // repeats within a frame add up
        else if (k.key == Key::Right && m->navVisible) ++m->navStep;
        else if (k.key == Key::Escape && m->navVisible && m->popups.empty()) m->navVisible = false;
    }
    if (m->navRequest != 0) {
        if (m->focus != 0) { // continue from the text field being left
            m->navId = m->focus;
            m->focus = 0;
        }
        auto alive = [&](const WindowState* w) { return w && w->lastFrame + 1 == m->frame && !w->hidden; };
        WindowState* topPopup = nullptr;
        if (!m->popups.empty())
            if (auto it = m->windows.find(m->popups.back().id ^ kPopupSalt); it != m->windows.end()) topPopup = it->second.get();
        if (topPopup && topPopup != m->navWindow) { // navigate inside the open popup; come back afterwards
            if (!m->navWindow || m->navWindow->layer == Layer::Normal) {
                m->navReturnWindow = m->navWindow;
                m->navReturnId = m->navId;
            }
            m->navWindow = topPopup;
            m->navId = 0;
        } else if (!topPopup && !alive(m->navWindow)) {
            m->navWindow = m->hoveredWindow && m->hoveredWindow->layer == Layer::Normal ? m->hoveredWindow
                         : (m->order.empty() ? nullptr : m->order.back());
            m->navId = 0;
        }
    }

    // Clicking a window raises it.
    if (anyPress && m->hoveredWindow && m->hoveredWindow->layer == Layer::Normal &&
        !(m->hoveredWindow->flags & WindowNoBringToFront)) {
        auto it = std::find(m->order.begin(), m->order.end(), m->hoveredWindow);
        if (it != m->order.end()) std::rotate(it, it + 1, m->order.end());
    }

    for (PopupEntry& p : m->popups) p.seen = false;
}

const DrawData& Context::endFrame() {
    if (!m->inFrame) {
        m->error("endFrame() without beginFrame()");
        return m->drawData;
    }
    // Scopes left open: report each, then unwind the layout so the frame can still be drawn.
    for (auto it = m->scopes.rbegin(); it != m->scopes.rend(); ++it)
        m->error(describe(*it) + " is missing its " + scopeNames(it->kind).end + "() call at endFrame()");
    if (!m->scopes.empty()) {
        m->scopes.clear();
        while (!m->layouts.empty()) {
            LayoutFrame& f = m->layout();
            f.columns = 0;
            if (f.scrollId != 0) {
                f.window->list.popClip();
                m->layouts.pop_back();
                continue;
            }
            f.window->list.popClip();
            m->layouts.pop_back();
            if (!m->windowStack.empty()) m->windowStack.pop_back();
        }
        m->windowStack.clear();
        m->popupBuildStack.clear();
        m->columnStack.clear();
        if (!m->styleStack.empty()) { // back to the style from before the first push
            m->style = m->styleStack.front();
            m->styleStack.clear();
        }
        m->idStack.resize(1);
    }
    if (m->idStack.size() != 1) {
        m->error("pushId() without a matching popId() at endFrame()");
        m->idStack.resize(1);
    }
    m->disabledStack.clear();
    m->disabledCount = 0;
    dock::finishFrame(*this, *m); // tab bars, with this frame's titles
    m->inFrame = false;

    // Popups whose owner stopped drawing them are closed.
    std::erase_if(m->popups, [&](const PopupEntry& p) { return !p.seen && p.openFrame != m->frame; });

    // Draw order: normal windows back to front, popups bottom to top, tooltip.
    DrawData& dd = m->drawData;
    dd.lists.clear();
    dd.displaySize = m->displaySize;
    dd.atlas = m->atlas;
    auto submit = [&](WindowState* w) {
        if (w->lastFrame != m->frame || w->hidden) return;
        w->list.finish(*m->atlas);
        dd.lists.push_back(&w->list);
    };
    for (WindowState* w : m->order) submit(w);
    for (const PopupEntry& p : m->popups)
        if (auto it = m->windows.find(p.id ^ kPopupSalt); it != m->windows.end()) submit(it->second.get());
    if (auto it = m->windows.find(kTooltipId); it != m->windows.end()) submit(it->second.get());
    if (auto it = m->windows.find(kDragPreviewId); it != m->windows.end()) submit(it->second.get());
    if (!m->dockOverlay.emptyGeometry()) {
        m->dockOverlay.finish(*m->atlas);
        dd.lists.push_back(&m->dockOverlay);
    }

    // Keyboard navigation: apply this frame's Tab / arrow request.
    if (m->navRequest != 0) {
        const Id target = m->navResult ? m->navResult : (m->navRequest > 0 ? m->navFirst : m->navLast);
        if (target != 0) {
            m->navId = target;
            m->navVisible = true;
            m->navEntered = target;
        }
    }
    if (m->navWindow && m->navWindow->lastFrame != m->frame) { // its window closed (e.g. a popup)
        m->navWindow = m->navReturnWindow;
        m->navId = m->navReturnId;
        m->navReturnWindow = nullptr;
        m->navReturnId = 0;
    }

    // A drag ends when the button is up (targets saw the release this frame) or its source vanished.
    if (m->drag.active && (!m->input.mouseDown[0] || !m->dragSourceSeen)) m->drag = {};
    if (!m->input.mouseDown[0]) m->dragCancelled = 0;

    // Release the mouse capture if the active widget vanished or the button is up.
    if (m->active != 0 && (!m->activeSeen || !m->input.mouseDown[button(m->activeButton)])) m->active = 0;
    if (m->focus != 0 && !m->focusSeen) m->focus = 0;
    if (!m->hoverSeen) m->hoverItem = 0;
    // Popups closed by a press stay recorded until every button is up (openers check it on release).
    if (std::none_of(std::begin(m->input.mouseDown), std::end(m->input.mouseDown), [](bool d) { return d; }))
        m->closedByPress.clear();

    const bool modalOpen = std::any_of(m->popups.begin(), m->popups.end(), [](const PopupEntry& p) { return p.modal; });
    m->output.wantMouse = m->hoveredWindow != nullptr || m->active != 0 || modalOpen;
    m->output.wantKeyboard = m->focus != 0 || (m->navVisible && m->navId != 0);

    if (m->frame % kStateGcInterval == 0)
        std::erase_if(m->states, [&](const auto& kv) { return kv.second.lastFrame + kStateMaxAge < m->frame; });
    return dd;
}

const FrameOutput& Context::output() const noexcept { return m->output; }
const Input& Context::input() const noexcept { return m->input; }
Vec2 Context::displaySize() const noexcept { return m->displaySize; }
double Context::time() const noexcept { return m->input.time; }
std::uint64_t Context::frameIndex() const noexcept { return m->frame; }
char* Context::frameAlloc(std::size_t bytes) { return m->arena.allocate(bytes, 1); }

// ---- IDs -------------------------------------------------------------------------------------------

Id Context::makeId(std::string_view label) const { return hashBytes(label.data(), label.size(), m->idStack.back()); }
Id Context::makeId(std::uint64_t value) const { return hashBytes(&value, sizeof value, m->idStack.back()); }
void Context::pushId(std::string_view label) { m->idStack.push_back(makeId(label)); }
void Context::pushId(std::uint64_t value) { m->idStack.push_back(makeId(value)); }
void Context::popId() {
    if (m->idStack.size() <= 1) return m->error("popId() without a matching pushId()");
    m->idStack.pop_back();
}
std::string_view Context::displayText(std::string_view label) {
    const auto pos = label.find("##");
    return pos == std::string_view::npos ? label : label.substr(0, pos);
}

// ---- State ---------------------------------------------------------------------------------------------

Context::StateSlot* Context::findState(Id id, const void* typeTag) {
    auto it = m->states.find(id);
    if (it == m->states.end() || it->second.tag != typeTag) return nullptr;
    it->second.lastFrame = m->frame;
    return it->second.slot.get();
}

void Context::storeState(Id id, const void* typeTag, std::unique_ptr<StateSlot> slot) {
    m->states[id] = {std::move(slot), typeTag, m->frame};
}

// ---- Layout -------------------------------------------------------------------------------------------


Rect Context::allocate(Vec2 size) {
    if (m->layouts.empty()) {
        m->error("a widget was submitted outside a window (allocate() needs beginWindow/beginPopup/...)");
        return {};
    }
    LayoutFrame& f = m->layout();
    const float h = size.y > 0.0f ? size.y : m->frameHeight();
    const float gapY = m->px(m->style.itemSpacing.y);
    if (f.columns > 0) {
        if (f.col == f.columns) { // wrap onto a new line
            f.rowY += f.rowHeight + gapY;
            f.rowHeight = 0.0f;
            f.col = 0;
        }
        const Rect r = Rect::xywh(f.colX[static_cast<std::size_t>(f.col)], f.rowY, f.colW[static_cast<std::size_t>(f.col)], h);
        f.rowHeight = std::max(f.rowHeight, h);
        f.rowUsed = true;
        ++f.col;
        return r;
    }
    const float x = f.x0 + f.indent;
    const float avail = std::max(0.0f, f.x1 - x);
    const float w = size.x > 0.0f ? std::min(size.x, avail) : avail;
    const Rect r = Rect::xywh(x, f.cursorY, w, h);
    if (size.x > 0.0f) f.maxRight = std::max(f.maxRight, x + size.x);
    f.cursorY += h + gapY;
    return r;
}

bool Context::beginRow(std::initializer_list<float> weights) { return beginRow(std::span<const float>(weights.begin(), weights.size())); }

bool Context::beginRow(std::span<const float> weights) {
    pushScope(ScopeKind::Row); // pushed even on misuse so the caller's endRow() still matches
    if (m->layouts.empty()) {
        m->error("beginRow() outside a window");
        return true;
    }
    LayoutFrame& f = m->layout();
    if (f.columns != 0) m->error("beginRow() inside a row: rows do not nest (call endRow() first)");
    const int n = std::clamp(static_cast<int>(weights.size()), 1, LayoutFrame::kMaxColumns);
    const float gapX = m->px(m->style.itemSpacing.x);
    const float x = f.x0 + f.indent;
    const float total = std::max(0.0f, f.x1 - x - gapX * static_cast<float>(n - 1));
    float fixed = 0.0f, shares = 0.0f;
    for (int i = 0; i < n; ++i) {
        const float wgt = weights.empty() ? 1.0f : weights[static_cast<std::size_t>(i)];
        if (wgt < 0.0f) fixed += m->px(-wgt);
        else shares += wgt;
    }
    const float free = std::max(0.0f, total - fixed);
    float cx = x;
    for (int i = 0; i < n; ++i) {
        const float wgt = weights.empty() ? 1.0f : weights[static_cast<std::size_t>(i)];
        float w = wgt < 0.0f ? m->px(-wgt) : (shares > 0.0f ? std::floor(free * wgt / shares) : 0.0f);
        if (i == n - 1 && wgt >= 0.0f) w = std::max(0.0f, f.x1 - cx); // absorb rounding
        f.colX[static_cast<std::size_t>(i)] = cx;
        f.colW[static_cast<std::size_t>(i)] = w;
        cx += w + gapX;
    }
    f.columns = n;
    f.col = 0;
    f.rowY = f.cursorY;
    f.rowHeight = 0.0f;
    f.rowUsed = false;
    return true;
}

void Context::endRow() {
    if (!popScope(ScopeKind::Row) || m->layouts.empty()) return;
    LayoutFrame& f = m->layout();
    if (f.columns == 0) return;
    if (f.rowUsed) f.cursorY = f.rowY + f.rowHeight + m->px(m->style.itemSpacing.y);
    f.maxRight = std::max(f.maxRight, f.x1);
    f.columns = 0;
}

namespace {
/// The current layout frame, or null (reported) outside a window.
LayoutFrame* layoutOrReport(Context::Impl& s, const char* what) {
    if (!s.layouts.empty()) return &s.layout();
    s.error(std::string(what) + " outside a window");
    return nullptr;
}
} // namespace

void Context::indent(float logical) {
    if (LayoutFrame* f = layoutOrReport(*m, "indent()")) f->indent += m->px(logical < 0.0f ? m->style.indent : logical);
}
void Context::unindent(float logical) {
    if (LayoutFrame* f = layoutOrReport(*m, "unindent()"))
        f->indent = std::max(0.0f, f->indent - m->px(logical < 0.0f ? m->style.indent : logical));
}
void Context::spacing(float logical) {
    if (LayoutFrame* f = layoutOrReport(*m, "spacing()")) f->cursorY += m->px(logical < 0.0f ? m->style.itemSpacing.y : logical);
}

Rect Context::visibleRegion() const { return m->layouts.empty() ? Rect{} : m->layouts.back().region; }

Vec2 Context::cursor() const {
    if (m->layouts.empty()) return {};
    const LayoutFrame& f = m->layouts.back();
    return {f.x0 + f.indent, f.cursorY};
}

void Context::setCursorY(float y) {
    if (LayoutFrame* f = layoutOrReport(*m, "setCursorY()")) f->cursorY = y;
}

void Context::pushColumn(float x0, float x1) {
    LayoutFrame* f = layoutOrReport(*m, "pushColumn()");
    pushScope(ScopeKind::Column);
    if (!f) {
        m->columnStack.push_back({0, 0, 0});
        return;
    }
    m->columnStack.push_back({f->x0, f->x1, f->indent});
    f->x0 = x0;
    f->x1 = std::max(x0, x1);
    f->indent = 0.0f;
}

void Context::popColumn() {
    if (!popScope(ScopeKind::Column) || m->columnStack.empty()) return;
    const ColumnSave saved = m->columnStack.back();
    m->columnStack.pop_back();
    if (m->layouts.empty()) return;
    LayoutFrame& f = m->layout();
    f.x0 = saved.x0;
    f.x1 = saved.x1;
    f.indent = saved.indent;
}

Rect Context::availableRegion() const {
    if (m->layouts.empty()) return {};
    const LayoutFrame& f = m->layouts.back();
    const float bottom = f.contentTop + f.viewHeight; // inner (padded) bottom of the visible area
    return {{f.x0 + f.indent, f.cursorY}, {f.x1, std::max(f.cursorY, bottom)}};
}

float Context::frameHeight() const { return m->frameHeight(); }

void Context::reportContentWidth(float width) {
    if (m->layouts.empty()) return; // the widget's allocate() already reported it
    LayoutFrame& f = m->layout();
    f.maxRight = std::max(f.maxRight, f.x0 + f.indent + width);
}

// ---- Interaction ----------------------------------------------------------------------------------------

bool Context::isMouseOver(Rect rect) const {
    const WindowState* w = m->current();
    if (!w || w != m->hoveredWindow) return false;
    return rect.contains(m->mouse) && w->list.clip().contains(m->mouse);
}

Interaction Context::interact(Id id, Rect rect, std::uint32_t flags) {
    Interaction r;
    if (m->disabled()) return r; // disabled items ignore the mouse (and never become active)
    const MouseButton btn = (flags & InteractRightButton) ? MouseButton::Right : MouseButton::Left;
    const auto b = static_cast<std::size_t>(button(btn));
    const bool over = isMouseOver(rect);
    r.hovered = over && (m->active == 0 || m->active == id);
    if (r.hovered) m->hot = id;

    if (!(flags & InteractNoNav)) {
        navRegister(*m, id);
        if (m->navId == id) {
            r.navFocused = m->navVisible;
            if (m->navEntered == id) {
                r.navEntered = true;
                m->navEntered = 0;
                scrollIntoView(rect);
            }
            if (m->navVisible && m->navActivate) {
                r.navActivated = r.clicked = true;
                m->navActivate = false;
            }
            if (m->navVisible) r.navStep = m->navStep;
            if (r.navFocused && m->current()) {
                const float g = m->px(2.0f);
                m->current()->list.rect(rect.expand(g), m->style.accent, m->px(m->style.rounding) + g, m->px(2.0f));
            }
        }
    }

    if (r.hovered && m->active == 0 && m->pressed[b]) {
        if (!(flags & InteractNoNav)) { // the mouse moves the (hidden) ring too
            m->navId = id;
            m->navWindow = m->current();
        }
        m->active = id;
        m->activeButton = btn;
        if (m->focus != id) beginEditSession(*m, id);
        r.pressed = true;
        r.doubleClicked = m->clicks[b] >= 2;
        if (flags & InteractPressOnDown) r.clicked = true;
    }
    if (m->active == id) {
        m->activeSeen = true;
        if (!m->input.mouseDown[b]) { // released (possibly within this same frame)
            if (!(flags & InteractPressOnDown) && over) r.clicked = true;
            m->active = 0;
        } else {
            r.held = true;
        }
    }
    if (over && m->released[static_cast<std::size_t>(button(MouseButton::Right))] && (m->active == 0 || m->active == id))
        r.rightClicked = true;
    return r;
}

Id Context::hotId() const noexcept { return m->hot; }
Id Context::navId() const noexcept { return m->navId; }
bool Context::isNavVisible() const noexcept { return m->navVisible; }
void Context::setNavId(Id id) {
    m->navId = id;
    m->navVisible = id != 0;
    m->navEntered = id;
    if (WindowState* w = m->current()) m->navWindow = w;
}

void Context::scrollIntoView(Rect rect) {
    if (m->layouts.empty()) return;
    const LayoutFrame& f = m->layout();
    float delta = 0.0f;
    if (rect.min.y < f.region.min.y) delta = rect.min.y - f.region.min.y;
    else if (rect.max.y > f.region.max.y) delta = rect.max.y - f.region.max.y;
    if (delta == 0.0f) return;
    if (f.scrollId == 0) f.window->scrollY += delta; // clamped when the body is laid out
    else state<ScrollState>(f.scrollId).scrollY += delta;
}
Id Context::activeId() const noexcept { return m->active; }
void Context::setActive(Id id) {
    if (id != 0 && id != m->active && id != m->focus) beginEditSession(*m, id);
    m->active = id;
    m->activeSeen = id != 0;
}
Id Context::focusId() const noexcept { return m->focus; }
void Context::setFocus(Id id) {
    if (id != 0 && id != m->focus && id != m->active) beginEditSession(*m, id);
    m->focus = id;
    m->focusSeen = id != 0;
}

void Context::setLastItem(Id id, Rect rect, bool hovered) {
    m->lastItem = id;
    m->lastItemRect = rect;
    m->lastItemHovered = hovered;
    if (id == m->focus) m->focusSeen = true;
    if (hovered) {
        m->hoverSeen = true;
        if (m->hoverItem != id) {
            m->hoverItem = id;
            m->hoverStart = m->input.time;
        }
    }
}
Id Context::lastItemId() const noexcept { return m->lastItem; }
Rect Context::lastItemRect() const noexcept { return m->lastItemRect; }
bool Context::isItemHovered() const noexcept { return m->lastItemHovered; }
double Context::itemHoverTime() const {
    if (!m->lastItemHovered || m->hoverItem != m->lastItem) return 0.0;
    return m->input.time - m->hoverStart;
}
void Context::setCursor(Cursor cursor) { m->output.cursor = cursor; }
void Context::requestTextInput(Rect caret) {
    m->output.wantTextInput = true;
    m->output.textInputRect = caret;
}

DrawList& Context::drawList() {
    if (!m->current()) {
        m->error("drawList() outside a window");
        static DrawList discard; // somewhere harmless to draw into
        discard.reset({{0, 0}, {0, 0}});
        return discard;
    }
    return m->current()->list;
}

} // namespace loom
