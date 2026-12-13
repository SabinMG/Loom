#pragma once

// RAII scope objects: each one calls the matching end*() when it goes out of scope, and only
// if begin*() returned true. They test as bool, so the open/closed check reads naturally:
//
//     if (loom::scoped::Window w{ctx, "Settings"}) {
//         loom::scoped::Disabled off{ctx, !canEdit};
//         loom::dragFloat(ctx, "Speed", speed);
//         if (loom::scoped::TreeNode node{ctx, "Advanced"}) {
//             loom::checkbox(ctx, "Wireframe", wireframe);
//         }
//     }
//
// They cannot be copied or moved. Everything they do is also available as plain begin/end calls.

#include <initializer_list>
#include <span>
#include <string_view>

#include "loom/Context.hpp"
#include "loom/Widgets.hpp"

namespace loom::scoped {

/// Base: remembers whether the scope opened and closes it on destruction.
class Scope {
public:
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;
    ~Scope() {
        if (m_open) m_end(*m_ctx);
    }
    /// True when the scope is open (its contents should be submitted).
    explicit operator bool() const noexcept { return m_open; }

protected:
    using EndFn = void (*)(Context&);
    Scope(Context& ctx, bool open, EndFn end) noexcept : m_ctx(&ctx), m_end(end), m_open(open) {}

private:
    Context* m_ctx;
    EndFn m_end;
    bool m_open;
};

// --- Context containers ---------------------------------------------------------------------

class Window : public Scope {
public:
    [[nodiscard]] Window(Context& ctx, std::string_view title, const WindowOptions& options = {})
        : Scope(ctx, ctx.beginWindow(title, options), [](Context& c) { c.endWindow(); }) {}
};

class Popup : public Scope {
public:
    [[nodiscard]] Popup(Context& ctx, Id id, const PopupOptions& options = {})
        : Scope(ctx, ctx.beginPopup(id, options), [](Context& c) { c.endPopup(); }) {}
};

class Tooltip : public Scope {
public:
    [[nodiscard]] explicit Tooltip(Context& ctx) : Scope(ctx, ctx.beginTooltip(), [](Context& c) { c.endTooltip(); }) {}
};

class ScrollRegion : public Scope {
public:
    [[nodiscard]] ScrollRegion(Context& ctx, Id id, Rect rect)
        : Scope(ctx, ctx.beginScrollRegion(id, rect), [](Context& c) { c.endScrollRegion(); }) {}
};

class Row : public Scope {
public:
    [[nodiscard]] Row(Context& ctx, std::initializer_list<float> weights)
        : Scope(ctx, ctx.beginRow(weights), [](Context& c) { c.endRow(); }) {}
    [[nodiscard]] Row(Context& ctx, std::span<const float> weights)
        : Scope(ctx, ctx.beginRow(weights), [](Context& c) { c.endRow(); }) {}
};

class Disabled : public Scope {
public:
    [[nodiscard]] explicit Disabled(Context& ctx, bool disabled = true)
        : Scope(ctx, ctx.beginDisabled(disabled), [](Context& c) { c.endDisabled(); }) {}
};

class PushId : public Scope {
public:
    [[nodiscard]] PushId(Context& ctx, std::string_view label) : Scope(ctx, (ctx.pushId(label), true), pop) {}
    [[nodiscard]] PushId(Context& ctx, std::uint64_t value) : Scope(ctx, (ctx.pushId(value), true), pop) {}
    [[nodiscard]] PushId(Context& ctx, const void* pointer) : Scope(ctx, (ctx.pushId(pointer), true), pop) {}

private:
    static void pop(Context& c) { c.popId(); }
};

class PushStyle : public Scope {
public:
    [[nodiscard]] explicit PushStyle(Context& ctx) : Scope(ctx, (ctx.pushStyle(), true), pop) {}
    template <class T>
    [[nodiscard]] PushStyle(Context& ctx, T loom::Style::*field, const T& value) : Scope(ctx, (ctx.pushStyle(field, value), true), pop) {}

private:
    static void pop(Context& c) { c.popStyle(); }
};

class PushFont : public Scope {
public:
    [[nodiscard]] PushFont(Context& ctx, Font& font) : Scope(ctx, (ctx.pushFont(font), true), [](Context& c) { c.popFont(); }) {}
};

class DragSource : public Scope {
public:
    [[nodiscard]] explicit DragSource(Context& ctx) : Scope(ctx, ctx.beginDragSource(), [](Context& c) { c.endDragSource(); }) {}
};

class DropTarget : public Scope {
public:
    [[nodiscard]] explicit DropTarget(Context& ctx) : Scope(ctx, ctx.beginDropTarget(), [](Context& c) { c.endDropTarget(); }) {}
};

class Modal : public Scope {
public:
    [[nodiscard]] Modal(Context& ctx, Id id, std::string_view title, const ModalOptions& options = {})
        : Scope(ctx, ctx.beginModal(id, title, options), [](Context& c) { c.endModal(); }) {}
};

class Column : public Scope {
public:
    [[nodiscard]] Column(Context& ctx, float x0, float x1) : Scope(ctx, (ctx.pushColumn(x0, x1), true), [](Context& c) { c.popColumn(); }) {}
};

// --- Widget containers ----------------------------------------------------------------------

class Child : public Scope {
public:
    [[nodiscard]] Child(Context& ctx, std::string_view id, float heightLogical = 0.0f)
        : Scope(ctx, beginChild(ctx, id, heightLogical), [](Context& c) { endChild(c); }) {}
};

class Panel : public Scope {
public:
    [[nodiscard]] Panel(Context& ctx, std::string_view title, Rect rect, const PanelOptions& options = {})
        : Scope(ctx, beginPanel(ctx, title, rect, options), [](Context& c) { endPanel(c); }) {}
};

class TabBar : public Scope {
public:
    [[nodiscard]] TabBar(Context& ctx, std::string_view id)
        : Scope(ctx, beginTabBar(ctx, id), [](Context& c) { endTabBar(c); }) {}
};

class TreeNode : public Scope {
public:
    [[nodiscard]] TreeNode(Context& ctx, std::string_view label, bool defaultOpen = false)
        : Scope(ctx, beginTreeNode(ctx, label, defaultOpen), [](Context& c) { endTreeNode(c); }) {}
};

class ContextMenu : public Scope {
public:
    [[nodiscard]] ContextMenu(Context& ctx, std::string_view id)
        : Scope(ctx, beginContextMenu(ctx, id), [](Context& c) { endContextMenu(c); }) {}
};

class MenuBar : public Scope {
public:
    [[nodiscard]] MenuBar(Context& ctx, Rect rect)
        : Scope(ctx, beginMenuBar(ctx, rect), [](Context& c) { endMenuBar(c); }) {}
};

class Table : public Scope {
public:
    [[nodiscard]] Table(Context& ctx, std::string_view id, std::span<const TableColumn> columns, const TableOptions& options = {})
        : Scope(ctx, beginTable(ctx, id, columns, options), [](Context& c) { endTable(c); }) {}
};

class Menu : public Scope {
public:
    [[nodiscard]] Menu(Context& ctx, std::string_view label)
        : Scope(ctx, beginMenu(ctx, label), [](Context& c) { endMenu(c); }) {}
};

} // namespace loom::scoped
