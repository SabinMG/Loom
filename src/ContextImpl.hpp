#pragma once

#include <array>
#include <cmath>
#include <functional>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "Memory.hpp"
#include "loom/Context.hpp"

namespace loom {

inline constexpr Id kTooltipId = 0x7007'7175'0000'0001ull; ///< the single tooltip window
inline constexpr Id kDragPreviewId = 0x7007'7175'0000'0002ull; ///< the drag-and-drop preview
inline constexpr Id kPopupSalt = 0x9090'0000'0000'0000ull; ///< popup window key = popup id ^ salt
inline constexpr Id kDockSalt = 0xD0C0'0000'0000'0000ull;  ///< dock space host window key = space id ^ salt

/// FNV-1a over bytes, seeded (the ID hash).
Id hashBytes(const void* data, std::size_t size, Id seed);

enum class Layer : std::uint8_t { Normal, Popup, Tooltip };

/// Retained per-window data. Owned by the context (stable address), reused every frame.
struct WindowState {
    Id id = 0;
    Rect rect;                 ///< whole window, physical pixels
    Rect hitRect;              ///< what was drawn (title only while collapsed); used for hover
    Rect clip;                 ///< this frame's content clip (body)
    float scrollY = 0.0f;
    float contentHeight = 0.0f; ///< measured last frame (unscrolled)
    float contentWidth = 0.0f;  ///< measured last frame (auto-size)
    std::uint32_t flags = 0;
    Layer layer = Layer::Normal;
    bool collapsed = false;
    bool hasScrollbar = false;
    bool hidden = false;          ///< built but not submitted (popup/tooltip measuring pass)
    std::uint64_t lastFrame = 0;  ///< frame it was last begun
    Vec2 dragOffset;
    bool docked = false;          ///< shown in a dock node this frame
    Rect floatRect;               ///< rectangle to return to when undocked
    std::string title;            ///< as last passed to beginWindow (tab label)
    DrawList list;
};

/// A node of a dock space's tree: a split with two children, or a leaf holding tabbed windows.
struct DockNode {
    Id id = 0;
    DockNode* parent = nullptr;
    std::array<std::unique_ptr<DockNode>, 2> child;
    bool vertical = false;   ///< split: children stacked top (0) and bottom (1); else left and right
    float ratio = 0.5f;      ///< share of child 0
    std::vector<Id> windows; ///< leaf: windows in tab order
    Id selected = 0;
    Rect rect;               ///< this frame; empty while hidden
    bool visible = false;    ///< has a visible window (or is the root)
    [[nodiscard]] bool leaf() const { return !child[0]; }
};

struct DockSpaceState {
    Id id = 0;
    std::unique_ptr<DockNode> root;
    Rect rect;
    WindowState* host = nullptr; ///< background window that owns the splitters and tab bars
    std::uint64_t lastFrame = 0;
};

/// Per docked window.
struct DockTab {
    DockNode* node = nullptr;
    DockSpaceState* space = nullptr;
    bool closable = false;       ///< beginWindow() was given an `open` flag
    bool closeRequested = false; ///< its tab's close button was clicked
    bool fresh = false;          ///< just docked: counts as visible until it is submitted
};

/// Drop target under a window being dragged by its title.
struct DockDrop {
    Id window = 0;
    Id space = 0;
    Id node = 0;
    int zone = -1; ///< 0 centre, 1 left, 2 right, 3 top, 4 bottom
    float ratio = 0.5f;
};

/// One level of layout: a window body or a scroll region.
struct LayoutFrame {
    WindowState* window = nullptr;
    Id scrollId = 0;              ///< 0 = the window itself
    Rect region;                  ///< visible rectangle (for clipping/hover/scrollbar)
    float x0 = 0.0f, x1 = 0.0f;   ///< column extents (before indent)
    float indent = 0.0f;
    float cursorY = 0.0f;
    float contentTop = 0.0f;      ///< y of the first item when unscrolled
    float maxRight = 0.0f;        ///< widest reported content (absolute x)
    float scrollY = 0.0f;
    float viewHeight = 0.0f;
    bool hasScrollbar = false;
    // Row state.
    static constexpr int kMaxColumns = 16;
    std::array<float, kMaxColumns> colX{};
    std::array<float, kMaxColumns> colW{};
    int columns = 0;              ///< 0 = not in a row
    int col = 0;
    float rowY = 0.0f;
    float rowHeight = 0.0f;
    bool rowUsed = false;
};

struct ScrollState {
    float scrollY = 0.0f;
    float contentHeight = 0.0f;
};

struct PopupEntry {
    Id id = 0;
    Rect anchor;
    std::uint64_t openFrame = 0;
    bool seen = false;
    bool modal = false;
    bool closeOnEscape = true;
};

struct ColumnSave {
    float x0, x1, indent;
};

struct ScopeEntry {
    ScopeKind kind;
    std::string_view name; ///< copied into the frame arena
};

struct Context::Impl {
    FontAtlas* atlas = nullptr;
    std::vector<Font*> fontStack;
    Style style;
    std::vector<Style> styleStack;
    float scale = 1.0f;
    std::function<std::string()> getClipboard;
    std::function<void(std::string_view)> setClipboard;
    std::string fallbackClipboard;

    // Frame.
    Input input;
    Vec2 displaySize;
    std::uint64_t frame = 0;
    bool inFrame = false;
    FrameOutput output;
    DrawData drawData;
    detail::FrameArena arena;
    std::array<bool, kMouseButtonCount> pressed{};   ///< press event this frame
    std::array<bool, kMouseButtonCount> released{};  ///< release event this frame
    std::array<int, kMouseButtonCount> clicks{};
    Vec2 mouse;
    bool wheelConsumed = false;

    // IDs.
    std::vector<Id> idStack;

    // Windows.
    std::unordered_map<Id, std::unique_ptr<WindowState>> windows;
    std::vector<WindowState*> order;       ///< normal windows, back to front
    std::vector<WindowState*> windowStack; ///< being built
    std::vector<LayoutFrame> layouts;
    WindowState* hoveredWindow = nullptr;  ///< decided at beginFrame from last frame's rects
    bool hasNextRect = false;
    Rect nextRect;

    // Interaction.
    Id hot = 0;
    Id active = 0;
    MouseButton activeButton = MouseButton::Left;
    bool activeSeen = false;
    Id focus = 0;
    bool focusSeen = false;
    Id lastItem = 0;
    Rect lastItemRect;
    bool lastItemHovered = false;
    Id hoverItem = 0;
    double hoverStart = 0.0;
    bool hoverSeen = false;

    // Popups.
    std::vector<PopupEntry> popups;  ///< open popups, bottom to top
    std::vector<Id> popupBuildStack; ///< popups being built this frame
    std::vector<Id> closedByPress;   ///< closed by the held press (cleared on release)
    Id tooltipOwner = 0;

    // Errors and scopes.
    ErrorHandler errorHandler;
    std::vector<ScopeEntry> scopes;
    std::vector<ColumnSave> columnStack;
    std::vector<bool> disabledStack;
    int disabledCount = 0; ///< entries in disabledStack that are true

    // Keyboard navigation.
    Id navId = 0;
    bool navVisible = false;
    WindowState* navWindow = nullptr;  ///< Tab cycles through this window's items
    Id navReturnId = 0;                ///< item to go back to when the popup navWindow closes
    WindowState* navReturnWindow = nullptr;
    int navRequest = 0;                ///< +1 next, -1 previous (this frame)
    bool navFoundCurrent = false;
    Id navPrev = 0, navFirst = 0, navLast = 0, navResult = 0;
    Id navEntered = 0;                 ///< item the ring moved to; told once via Interaction::navEntered
    bool navActivate = false;          ///< Space / Enter this frame
    int navStep = 0;                   ///< Left / Right this frame

    // Drag and drop.
    Vec2 pressPos;                ///< where the left button last went down
    struct Drag {
        bool active = false;
        Id source = 0;
        std::string type;
        std::vector<std::byte> data;
    } drag;
    bool dragSourceSeen = false;  ///< the source called beginDragSource() this frame
    Id dragCancelled = 0;         ///< source whose drag Escape cancelled (until the button is up)
    Rect dropTargetRect;
    DragPayload payloadView;

    // Docking.
    std::unordered_map<Id, std::unique_ptr<DockSpaceState>> dockSpaces;
    std::unordered_map<Id, DockTab> dockTabs; ///< docked windows
    DockDrop dockDrop, dockDropLast;          ///< target this frame / last frame (applied on release)
    DrawList dockOverlay;                     ///< drop targets, drawn above everything
    struct TabDrag {
        Id window = 0;
        float grabX = 0.0f;
    } tabDrag;

    // Item state (edit sessions for isItemDeactivatedAfterEdit).
    Id activePrevFrame = 0, focusPrevFrame = 0; ///< as they were at beginFrame
    Id activatedThisFrame = 0;                  ///< became active or focused during this frame
    Id sessionId = 0;                           ///< item whose edits are being tracked
    bool sessionEdited = false;
    Id editedId = 0;                            ///< changed this frame
    std::uint64_t editedFrame = 0;

    // Retained widget state.
    struct StateEntry {
        std::unique_ptr<StateSlot> slot;
        const void* tag = nullptr;
        std::uint64_t lastFrame = 0;
    };
    std::unordered_map<Id, StateEntry> states;

    [[nodiscard]] Font& font() const { return *fontStack.back(); }
    [[nodiscard]] float px(float v) const { return std::round(v * scale); }
    [[nodiscard]] LayoutFrame& layout() { return layouts.back(); }
    [[nodiscard]] WindowState* current() const { return windowStack.empty() ? nullptr : windowStack.back(); }
    [[nodiscard]] float titleHeight() const { return font().lineHeight() + px(6) * 2; }
    [[nodiscard]] float frameHeight() const { return font().lineHeight() + px(style.framePadding.y) * 2; }
    [[nodiscard]] bool disabled() const { return disabledCount > 0; }
    /// Reports API misuse through the handler (the default prints and, in debug, aborts).
    void error(std::string_view message) const;
    /// Fades what the current list draws from now on to match the disabled state.
    void applyDisabledAlpha() {
        if (WindowState* w = current()) w->list.setAlphaScale(disabled() ? style.disabledAlpha : 1.0f);
    }
};

inline void pushLayout(Context::Impl& m, WindowState* w, Id scrollId, Rect region, Rect inner, float scrollY, bool scrollbar) {
    LayoutFrame f;
    f.window = w;
    f.scrollId = scrollId;
    f.region = region;
    f.x0 = inner.min.x;
    f.x1 = inner.max.x;
    f.contentTop = inner.min.y;
    f.cursorY = inner.min.y - scrollY;
    f.maxRight = inner.min.x;
    f.scrollY = scrollY;
    f.viewHeight = inner.height();
    f.hasScrollbar = scrollbar;
    m.layouts.push_back(f);
}

namespace dock {
/// Content rectangle of a leaf (below its tab bar).
Rect contentRect(const Context::Impl& s, const DockNode& leaf);
/// Keeps a docked window just above its dock space's host in the draw order.
void placeAbove(Context::Impl& s, WindowState* w, WindowState* host);
/// Takes a window out of its node (collapsing the node if it empties) and floats it again.
void removeWindow(Context::Impl& s, Id window);
/// While a floating window is dragged by its title: drop targets under the mouse.
void updateDragTarget(Context::Impl& s, const WindowState& w);
/// At endFrame: tab bars (with this frame's titles), tab dragging and closing.
void finishFrame(Context& ctx, Context::Impl& s);
} // namespace dock

/// Unscrolled height of what was laid out in the frame.
inline float measuredHeight(const Context::Impl& m, const LayoutFrame& f) {
    const float bottom = f.cursorY - m.px(m.style.itemSpacing.y);
    return std::max(0.0f, bottom + f.scrollY - f.contentTop);
}

} // namespace loom
