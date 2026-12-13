#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
#include <functional>
#include <initializer_list>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include "loom/DrawList.hpp"
#include "loom/Font.hpp"
#include "loom/Input.hpp"
#include "loom/Style.hpp"

namespace loom {

/// Widget identity: a hash of a label (or number) combined with the current ID stack.
/// Text after "##" in a label is part of the ID but not displayed: "Delete##row3", "##search".
using Id = std::uint64_t;

enum WindowFlags : std::uint32_t {
    WindowFlagsNone = 0,
    WindowNoTitleBar = 1u << 0,
    WindowNoMove = 1u << 1,
    WindowNoResize = 1u << 2,
    WindowNoCollapse = 1u << 3,
    WindowNoScrollbar = 1u << 4,
    WindowNoBackground = 1u << 5,
    WindowNoBringToFront = 1u << 6, ///< clicking it does not raise it (background panels)
    WindowAutoSize = 1u << 7,       ///< size follows the content
    WindowNoDocking = 1u << 8,      ///< never docks, and dragging it shows no dock targets
};

/// Where dockSplit() puts the new node.
enum class DockSide : std::uint8_t { Left, Right, Top, Bottom };

/// Result of Context::dockSplit().
struct DockSplit {
    Id side = 0; ///< the new node on the requested side
    Id rest = 0; ///< the remainder, holding what the split node held
};

struct WindowOptions {
    Rect initialRect = Rect::xywh(40, 40, 320, 300); ///< physical pixels; used the first time only
    std::uint32_t flags = WindowFlagsNone;
    bool* open = nullptr; ///< when set, a close button in the title bar writes false here
};

struct PopupOptions {
    float minWidth = 0.0f; ///< physical pixels; 0 = the opener's width (or a default)
};

struct ModalOptions {
    bool* open = nullptr;       ///< when set, a close button in the title bar writes false here
    bool closeOnEscape = true;
    float minWidth = 0.0f;      ///< physical pixels
};

enum InteractFlags : std::uint32_t {
    InteractNone = 0,
    InteractPressOnDown = 1u << 0, ///< `clicked` fires on press instead of release
    InteractRightButton = 1u << 1, ///< react to the right mouse button instead of the left
    InteractNoNav = 1u << 2,       ///< not a keyboard-navigation stop (window chrome, splitters, grips)
};

/// Kinds of begin/end scope, for error messages and custom containers (see Context::pushScope).
enum class ScopeKind : std::uint8_t {
    Window, Popup, Modal, Tooltip, ScrollRegion, Row, Column, Disabled, DragSource, DropTarget, Style, // Context
    Child, Panel, TabBar, TreeNode, Menu, MenuBar, ContextMenu, Table, // standard widgets
    Custom, // application containers
};

/// Receives API-misuse reports (mismatched begin/end, calls outside a frame, ...).
using ErrorHandler = std::function<void(std::string_view message)>;

/// Data carried by a drag-and-drop operation (see Context::beginDragSource).
struct DragPayload {
    std::string_view type;         ///< what it is, e.g. "asset" or "row"; targets accept by type
    std::span<const std::byte> data;
    Id source = 0;                 ///< the item being dragged
    bool delivered = false;        ///< released over the target this frame
    /// The data as a trivially copyable T (zero-filled when the payload is shorter).
    template <class T>
        requires std::is_trivially_copyable_v<T>
    [[nodiscard]] T as() const {
        T value{};
        std::memcpy(&value, data.data(), std::min(sizeof(T), data.size()));
        return value;
    }
};

/// Result of Context::interact(), the building block of every widget.
struct Interaction {
    bool hovered = false;       ///< mouse is over it and nothing is on top
    bool held = false;          ///< pressed on it and the button is still down (it is "active")
    bool pressed = false;       ///< pressed this frame
    bool clicked = false;       ///< released over it after pressing on it
    bool doubleClicked = false;
    bool rightClicked = false;  ///< right button released over it (always reported)
    // Keyboard navigation (Tab / Shift+Tab / Up / Down move it; see Context).
    bool navFocused = false;    ///< it has the keyboard focus ring
    bool navEntered = false;    ///< the ring moved onto it this frame (text fields start editing)
    bool navActivated = false;  ///< Space or Enter pressed on it (`clicked` is set too)
    int navStep = 0;            ///< -1 / +1 for Left / Right while it has the ring (sliders, drags)
};

/// The immediate-mode UI. Application code describes the UI every frame:
///
/// begin/end rule: every begin*() returns bool; call the matching end*() only when it returned
/// true. Containers that can stay closed (windows, popups, menus, tree nodes) are [[nodiscard]];
/// the ones that always open (rows, children, panels, tab bars, ...) always return true, so
/// their end*() is always called. Mismatches are reported (see setErrorHandler). The scope
/// objects in loom/Scopes.hpp call end*() automatically.
///
///     ctx.beginFrame(input, displaySize);
///     if (ctx.beginWindow("Settings")) {
///         loom::checkbox(ctx, "VSync", vsync);
///         if (loom::button(ctx, "Apply")) apply();
///         ctx.endWindow();
///     }
///     const loom::DrawData& draw = ctx.endFrame();  // hand to the host renderer
///
/// Keyboard navigation: Tab and Shift+Tab (also Down and Up) move a focus ring between the
/// interactive items of the window in front (or the open popup); Space or Enter activates the
/// item, Left/Right step sliders and drag fields, Escape hides the ring. Text fields start
/// editing when the ring reaches them. Any mouse press hides the ring. Widgets get this through
/// interact(): see Interaction::nav*.
///
/// Interaction state (hot/active/focused widget, window positions, scroll offsets, open
/// headers, text being edited) is retained here, keyed by Id. The standard widgets in
/// Widgets.hpp are written only against this public API: custom widgets use the same calls.
class Context {
public:
    /// `atlas` and `font` must outlive the context.
    Context(FontAtlas& atlas, Font& font);
    ~Context();
    Context(const Context&) = delete;
    Context& operator=(const Context&) = delete;

    // --- Setup ------------------------------------------------------------------------------
    [[nodiscard]] Style& style() noexcept;
    [[nodiscard]] FontAtlas& atlas() noexcept;
    [[nodiscard]] Font& font() noexcept;
    void pushFont(Font& font);
    void popFont();
    /// Saves the whole style; popStyle() restores it. Change style() freely in between:
    ///     ctx.pushStyle(&loom::Style::accent, loom::Color::hex(0xD9534F));
    ///     loom::button(ctx, "Delete", {.primary = true});
    ///     ctx.popStyle();
    void pushStyle();
    template <class T>
    void pushStyle(T Style::*field, const T& value) {
        pushStyle();
        style().*field = value;
    }
    void popStyle();
    /// DPI scale; forwards to the atlas (fonts are re-rasterised) and scales every metric.
    void setScale(float scale);
    [[nodiscard]] float scale() const noexcept;
    /// Logical → physical pixels, rounded to whole pixels.
    [[nodiscard]] float px(float logical) const noexcept;
    void setClipboardHandlers(std::function<std::string()> get, std::function<void(std::string_view)> set);
    [[nodiscard]] std::string clipboardText() const;
    void setClipboardText(std::string_view text);

    // --- Errors ------------------------------------------------------------------------------
    /// Replaces the misuse handler. The default prints to stderr and, in debug builds (NDEBUG
    /// not defined), aborts like an assert. In release builds the context reports, recovers
    /// (ignores the bad call, unwinds open scopes at endFrame) and carries on.
    void setErrorHandler(ErrorHandler handler);
    /// Reports misuse through the handler. For custom widgets with their own checks.
    void reportError(std::string_view message);

    // --- Frame -------------------------------------------------------------------------------
    void beginFrame(const Input& input, Vec2 displaySize);
    /// Finishes the frame. The result stays valid until the next beginFrame().
    [[nodiscard]] const DrawData& endFrame();
    [[nodiscard]] const FrameOutput& output() const noexcept;
    [[nodiscard]] const Input& input() const noexcept;
    [[nodiscard]] Vec2 displaySize() const noexcept;
    [[nodiscard]] double time() const noexcept;
    [[nodiscard]] std::uint64_t frameIndex() const noexcept;

    // --- IDs ---------------------------------------------------------------------------------
    [[nodiscard]] Id makeId(std::string_view label) const;
    [[nodiscard]] Id makeId(std::uint64_t value) const;
    void pushId(std::string_view label);
    void pushId(std::uint64_t value);
    void pushId(const void* pointer) { pushId(static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(pointer))); }
    void popId();
    /// The visible part of a label (everything before "##").
    [[nodiscard]] static std::string_view displayText(std::string_view label);

    // --- Windows -----------------------------------------------------------------------------
    /// A movable, resizable, scrollable window. Call endWindow() only when it returns true
    /// (it returns false while the window is collapsed or closed).
    [[nodiscard]] bool beginWindow(std::string_view title, const WindowOptions& options = {});
    void endWindow();
    /// Forces the next window's rect (physical pixels) this frame, e.g. for docked panels.
    void setNextWindowRect(Rect rect);
    [[nodiscard]] bool isWindowHovered() const;
    /// True when the mouse is over any window or popup.
    [[nodiscard]] bool isAnyWindowHovered() const;

    // --- Layout -------------------------------------------------------------------------------
    /// Reserves the next slot. size.x <= 0 fills the width; size.y <= 0 uses frameHeight().
    Rect allocate(Vec2 size = {});
    /// Splits the width into columns. Weight > 0: share of the free width; < 0: fixed logical
    /// pixels. Items fill the columns left to right and wrap onto a new line. Always returns
    /// true (so endRow() is always called).
    bool beginRow(std::initializer_list<float> weights);
    bool beginRow(std::span<const float> weights);
    void endRow();
    void indent(float logical = -1.0f);   ///< -1 = style().indent
    void unindent(float logical = -1.0f);
    void spacing(float logical = -1.0f);  ///< vertical gap; -1 = style().itemSpacing.y
    /// What is left of the current column, down to the bottom of the visible area.
    [[nodiscard]] Rect availableRegion() const;
    /// Height of one line of framed widgets (font line + frame padding).
    [[nodiscard]] float frameHeight() const;
    /// Lets auto-sized windows and popups grow to fit content that wants `width` pixels
    /// (measured from the content's left edge).
    void reportContentWidth(float width);
    /// The visible part of the current layout area (window body or scroll region), physical pixels.
    [[nodiscard]] Rect visibleRegion() const;
    /// Top-left corner of the next item (physical pixels).
    [[nodiscard]] Vec2 cursor() const;
    /// Moves the layout cursor to `y` (physical pixels). Space skipped this way counts as content,
    /// so scroll ranges include it (ListClipper skips invisible rows like this).
    void setCursorY(float y);
    /// Narrows the layout column to [x0, x1) (physical pixels) until popColumn(); the indent
    /// starts at zero inside. Tables use it for their cells.
    void pushColumn(float x0, float x1);
    void popColumn();
    /// A clipped, wheel-scrollable sub-area at `rect` (physical pixels) with its own layout
    /// column. Always returns true. Used by beginChild() and listBox().
    bool beginScrollRegion(Id id, Rect rect);
    void endScrollRegion();

    // --- Disabled ------------------------------------------------------------------------------
    /// Widgets until endDisabled() ignore input and draw faded (Style::disabledAlpha).
    /// `disabled = false` makes the scope a no-op, so it can follow a condition. Nests.
    /// Always returns true.
    bool beginDisabled(bool disabled = true);
    void endDisabled();
    [[nodiscard]] bool isDisabled() const noexcept;

    // --- Item state (the last item) ------------------------------------------------------------
    /// Undo systems record an edit once it is finished:
    ///     loom::dragFloat(ctx, "X", x);
    ///     if (ctx.isItemActivated()) before = x;
    ///     if (ctx.isItemDeactivatedAfterEdit()) undo.record(before, x);
    /// "Active" means held with the mouse, or focused for typing (text fields).
    [[nodiscard]] bool isItemActive() const noexcept;
    [[nodiscard]] bool isItemActivated() const noexcept;   ///< became active this frame
    [[nodiscard]] bool isItemDeactivated() const noexcept; ///< stopped being active this frame
    /// Stopped being active this frame, and changed its value while active.
    [[nodiscard]] bool isItemDeactivatedAfterEdit() const noexcept;
    /// Changed its value this frame (also for one-shot widgets such as combo or checkbox).
    [[nodiscard]] bool isItemEdited() const noexcept;
    /// Widgets call this when they change their value (custom widgets too).
    void markItemEdited(Id id);

    // --- Scopes (for custom containers) ----------------------------------------------------------
    /// Records that a scope opened; `name` appears in error messages (copied).
    void pushScope(ScopeKind kind, std::string_view name = {});
    /// Closes the innermost scope. Reports and returns false if it is not of `kind`; the caller
    /// then skips its end work, so a mismatched end*() call is ignored.
    [[nodiscard]] bool popScope(ScopeKind kind);

    // --- Interaction (for custom widgets) -----------------------------------------------------
    /// Hit-tests `rect` for `id` and updates the hot/active state. Call once per widget per frame.
    Interaction interact(Id id, Rect rect, std::uint32_t flags = InteractNone);
    /// True when the mouse is over `rect` in the current window and nothing is on top of it.
    [[nodiscard]] bool isMouseOver(Rect rect) const;
    [[nodiscard]] Id hotId() const noexcept;
    [[nodiscard]] Id activeId() const noexcept;
    void setActive(Id id);   ///< captures the mouse for `id` until released (0 = none)
    [[nodiscard]] Id focusId() const noexcept;
    /// The item with the keyboard-navigation ring (0 = none), and whether the ring is shown.
    [[nodiscard]] Id navId() const noexcept;
    [[nodiscard]] bool isNavVisible() const noexcept;
    /// Moves the ring to `id` (shown); the item scrolls into view when it is next submitted.
    void setNavId(Id id);
    /// Scrolls the innermost scrolling area so `rect` becomes visible (next frame).
    void scrollIntoView(Rect rect);
    void setFocus(Id id);    ///< keyboard focus (text fields); 0 clears it
    /// Records the last item so isItemHovered(), tooltips and context menus can refer to it.
    void setLastItem(Id id, Rect rect, bool hovered);
    [[nodiscard]] Id lastItemId() const noexcept;
    [[nodiscard]] Rect lastItemRect() const noexcept;
    [[nodiscard]] bool isItemHovered() const noexcept;
    /// Seconds the last item has been hovered without interruption.
    [[nodiscard]] double itemHoverTime() const;
    void setCursor(Cursor cursor);
    /// The mouse wheel, if the mouse is over `rect` and nothing inner took it yet; taking it
    /// stops the enclosing window or scroll region from scrolling. Otherwise {0, 0}.
    [[nodiscard]] Vec2 takeMouseWheel(Rect rect);
    /// Asks the host for OS text input this frame; `caret` places the IME window.
    void requestTextInput(Rect caret);
    /// The current window's draw list (or the popup / tooltip being built).
    [[nodiscard]] DrawList& drawList();

    // --- Retained widget state -------------------------------------------------------------------
    /// State of type T for `id`, default-constructed on first use. Entries not touched for
    /// a while are freed. Asking for the same id with a different T replaces the entry.
    template <class T>
    T& state(Id id) {
        if (StateSlot* slot = findState(id, &kTypeTag<T>)) return static_cast<TypedState<T>*>(slot)->value;
        auto fresh = std::make_unique<TypedState<T>>();
        T& value = fresh->value;
        storeState(id, &kTypeTag<T>, std::move(fresh));
        return value;
    }

    /// std::format into per-frame memory. The view is valid until the next beginFrame().
    template <class... Args>
    std::string_view format(std::format_string<Args...> fmt, Args&&... args) {
        const auto size = std::formatted_size(fmt, std::forward<Args>(args)...);
        char* out = frameAlloc(size);
        std::format_to_n(out, static_cast<std::ptrdiff_t>(size), fmt, std::forward<Args>(args)...);
        return {out, size};
    }
    /// Per-frame scratch memory (reset at beginFrame).
    [[nodiscard]] char* frameAlloc(std::size_t bytes);

    // --- Drag and drop ---------------------------------------------------------------------------
    /// Makes the last item draggable:
    ///
    ///     loom::selectable(ctx, asset.name);
    ///     if (ctx.beginDragSource()) {             // dragging: draw the preview, set the data
    ///         ctx.setDragPayload("asset", asset.id);
    ///         loom::text(ctx, asset.name);
    ///         ctx.endDragSource();
    ///     }
    ///     loom::button(ctx, "Drop here");
    ///     if (ctx.beginDropTarget()) {
    ///         if (const loom::DragPayload* p = ctx.acceptDragPayload("asset")) use(p->as<AssetId>());
    ///         ctx.endDropTarget();
    ///     }
    ///
    /// A drag starts when the held item moves a few pixels. The preview is a tooltip-like box
    /// following the mouse. Escape cancels the drag. The payload is copied.
    [[nodiscard]] bool beginDragSource();
    void setDragPayload(std::string_view type, std::span<const std::byte> data);
    /// Copies any trivially copyable value (an id, an index, a small struct).
    template <class T>
        requires(std::is_trivially_copyable_v<T> && !std::is_convertible_v<const T&, std::span<const std::byte>>)
    void setDragPayload(std::string_view type, const T& value) {
        setDragPayload(type, std::span<const std::byte>(reinterpret_cast<const std::byte*>(&value), sizeof(T)));
    }
    void endDragSource();
    /// True while a payload is dragged over the last item. Call endDropTarget() then.
    [[nodiscard]] bool beginDropTarget();
    /// The payload, when it has type `type` and was released over the target this frame.
    /// While a payload of that type hovers the target, the target is highlighted.
    [[nodiscard]] const DragPayload* acceptDragPayload(std::string_view type);
    void endDropTarget();
    /// The payload being dragged right now, or null.
    [[nodiscard]] const DragPayload* dragPayload() const noexcept;

    // --- Popups & tooltips ----------------------------------------------------------------------
    /// Opens popup `id` below the last item (or at the mouse when there is no last item).
    void openPopup(Id id);
    /// Opens popup `id` below `anchor` (a zero-size rect = at that point, e.g. the mouse).
    void openPopupAt(Id id, Rect anchor);
    [[nodiscard]] bool isPopupOpen(Id id) const;
    /// Call endPopup() only when it returns true.
    [[nodiscard]] bool beginPopup(Id id, const PopupOptions& options = {});
    void endPopup();
    /// A modal dialog: centred, with a title bar, dimming and blocking everything below it until
    /// it closes. Open it with openPopup(id); close it with closeCurrentPopup() from inside, the
    /// optional close button or Escape. Call endModal() only when it returns true.
    [[nodiscard]] bool beginModal(Id id, std::string_view title, const ModalOptions& options = {});
    void endModal();
    /// Closes the popup being built (menu items call this when picked).
    void closeCurrentPopup();
    void closeAllPopups();
    /// True if `id` was closed by the mouse press that is still held. Openers use it so a click
    /// on the opener closes the popup instead of re-opening it.
    [[nodiscard]] bool wasPopupClosedByThisPress(Id id) const;
    /// A borderless auto-sized box near the mouse, above everything. Always returns true.
    bool beginTooltip();
    void endTooltip();

    // ---- Docking --------------------------------------------------------------------------------
    // A dock space divides a rectangle into a tree of splits. Each leaf is a tab group of
    // windows. Drag a window's title bar over a dock space to see drop targets (centre = add as a
    // tab, sides = split); drag a tab out of its tab bar to float the window again. Splitters
    // between nodes resize them.
    //
    //     const loom::Id dock = ctx.dockSpace("main", workArea);   // every frame, before the windows
    //     if (firstRun) {
    //         auto [left, rest] = ctx.dockSplit(dock, loom::DockSide::Left, 0.25f);
    //         ctx.dockWindow("Outliner", left);
    //         ctx.dockWindow("Viewport", rest);
    //     }
    //     if (ctx.beginWindow("Outliner")) { ...; ctx.endWindow(); }
    //
    // A docked window's beginWindow() returns false while another tab of its group is selected,
    // or when its dock space was not submitted this frame. Docked windows that are not submitted
    // keep their place and reappear there. Windows are identified by their title (top-level ID
    // scope), so layouts saved with saveDockLayout() survive restarts.

    /// Lays out a dock space in `rect` (physical pixels) and returns its id, which is also the
    /// id of its root node. Call at top level, before the windows docked into it.
    Id dockSpace(std::string_view name, Rect rect);
    /// Splits a node: the new node goes on `side` with `ratio` of the size (0..1).
    DockSplit dockSplit(Id node, DockSide side, float ratio = 0.5f);
    /// Docks the window with this title into `node` as a tab (it is selected).
    void dockWindow(std::string_view title, Id node);
    /// Floats a docked window again (at its last floating rectangle).
    void undockWindow(std::string_view title);
    /// True when the dock space has no windows docked in it (e.g. to build a default layout).
    [[nodiscard]] bool isDockSpaceEmpty(Id dockSpace) const;
    /// True inside a docked window.
    [[nodiscard]] bool isWindowDocked() const;
    /// Text form of every dock space's tree and docked windows.
    [[nodiscard]] std::string saveDockLayout() const;
    /// Replaces the dock layout with one from saveDockLayout(). False (and no change) if the text
    /// is not a layout.
    bool loadDockLayout(std::string_view text);

    struct Impl;

private:
    struct StateSlot {
        virtual ~StateSlot() = default;
    };
    template <class T>
    struct TypedState final : StateSlot {
        T value{};
    };
    template <class T>
    static constexpr char kTypeTag = 0;

    StateSlot* findState(Id id, const void* typeTag);
    void beginOverlay(Id key); ///< tooltip-like box at the mouse (tooltips, drag previews)
    void endOverlay();
    void storeState(Id id, const void* typeTag, std::unique_ptr<StateSlot> slot);

    std::unique_ptr<Impl> m;
};

} // namespace loom
