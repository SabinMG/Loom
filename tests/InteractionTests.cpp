// Phase 2 interaction: drag and drop, multi-line text input, keyboard navigation.

#include <array>
#include <string>
#include <vector>

#include "Harness.hpp"

using namespace loom;

// ---- Drag and drop ------------------------------------------------------------------------------

namespace {
struct DragScene {
    Rect source, target;
    int delivered = -1;
    bool dragging = false, clicked = false;
    std::string acceptType = "number";
    void operator()(Context& c) {
        if (selectable(c, "Item")) clicked = true;
        source = c.lastItemRect();
        if (c.beginDragSource()) {
            c.setDragPayload("number", 42);
            text(c, "Dragging 42");
            c.endDragSource();
        }
        c.spacing(40);
        button(c, "Target");
        target = c.lastItemRect();
        if (c.beginDropTarget()) {
            if (const DragPayload* p = c.acceptDragPayload(acceptType)) delivered = p->as<int>();
            c.endDropTarget();
        }
        dragging = c.dragPayload() != nullptr;
    }
};
} // namespace

TEST_CASE("dragging an item onto a target delivers its payload") {
    Harness h;
    DragScene s;
    auto body = [&](Context& c) { s(c); };
    h.windowFrame(body);
    h.moveTo(s.source.center());
    h.press();
    h.windowFrame(body);
    CHECK_FALSE(s.dragging);
    h.moveTo(s.source.center() + Vec2{0, 12});
    h.windowFrame(body);
    CHECK(s.dragging);
    const std::size_t lists = h.windowFrame(body).lists.size();
    CHECK(lists == 2); // the window and the drag preview
    h.moveTo(s.target.center());
    h.windowFrame(body);
    CHECK(s.delivered == -1); // hovering only
    h.release();
    h.windowFrame(body);
    CHECK(s.delivered == 42);
    CHECK_FALSE(s.clicked);
    h.windowFrame(body);
    CHECK_FALSE(s.dragging);
}

TEST_CASE("a target ignores payloads of another type") {
    Harness h;
    DragScene s;
    s.acceptType = "file";
    auto body = [&](Context& c) { s(c); };
    h.windowFrame(body);
    h.moveTo(s.source.center());
    h.press();
    h.windowFrame(body);
    h.moveTo(s.target.center());
    h.windowFrame(body);
    h.windowFrame(body);
    h.release();
    h.windowFrame(body);
    CHECK(s.delivered == -1);
}

TEST_CASE("a small movement is a click, not a drag") {
    Harness h;
    DragScene s;
    auto body = [&](Context& c) { s(c); };
    h.windowFrame(body);
    h.moveTo(s.source.center());
    h.press();
    h.windowFrame(body);
    h.moveTo(s.source.center() + Vec2{2, 1});
    h.windowFrame(body);
    CHECK_FALSE(s.dragging);
    h.release();
    h.windowFrame(body);
    CHECK(s.clicked);
}

TEST_CASE("Escape cancels a drag") {
    Harness h;
    DragScene s;
    auto body = [&](Context& c) { s(c); };
    h.windowFrame(body);
    h.moveTo(s.source.center());
    h.press();
    h.windowFrame(body);
    h.moveTo(s.target.center());
    h.windowFrame(body);
    REQUIRE(s.dragging);
    h.key(Key::Escape);
    h.windowFrame(body);
    CHECK_FALSE(s.dragging);
    h.windowFrame(body);
    CHECK_FALSE(s.dragging); // does not restart while the button is still held
    h.release();
    h.windowFrame(body);
    CHECK(s.delivered == -1);
}

TEST_CASE("payload calls outside their scopes are reported") {
    Harness h;
    std::vector<std::string> errors;
    h.ctx->setErrorHandler([&](std::string_view m) { errors.emplace_back(m); });
    h.windowFrame([](Context& c) {
        c.setDragPayload("x", 1);
        button(c, "b");
        (void)c.acceptDragPayload("x");
    });
    CHECK(errors.size() == 2);
}

// ---- Multi-line text input ----------------------------------------------------------------------

namespace {
struct EditorScene {
    std::string text;
    Rect frame;
    InputTextMultilineOptions opt;
    bool active = false;
    void operator()(Context& c) {
        inputTextMultiline(c, "##notes", text, opt);
        frame = c.lastItemRect();
        active = c.isItemActive();
    }
};
void focusEditor(Harness& h, EditorScene& s) {
    auto body = [&](Context& c) { s(c); };
    h.windowFrame(body);
    h.moveTo(s.frame.min + Vec2{4, 6});
    h.press();
    h.release();
    h.windowFrame(body);
}
} // namespace

TEST_CASE("multi-line editor inserts line breaks and moves between lines") {
    Harness h;
    EditorScene s;
    auto body = [&](Context& c) { s(c); };
    focusEditor(h, s);
    REQUIRE(s.active);
    h.type("ab");
    h.windowFrame(body);
    h.key(Key::Enter);
    h.windowFrame(body);
    h.type("cd");
    h.windowFrame(body);
    CHECK(s.text == "ab\ncd");
    h.key(Key::Up);
    h.windowFrame(body);
    h.type("X");
    h.windowFrame(body);
    CHECK(s.text == "abX\ncd");
    h.input.mods.ctrl = true;
    h.key(Key::End);
    h.windowFrame(body);
    h.input.mods.ctrl = false;
    h.type("!");
    h.windowFrame(body);
    CHECK(s.text == "abX\ncd!");
    h.key(Key::Home);
    h.windowFrame(body);
    h.type(">");
    h.windowFrame(body);
    CHECK(s.text == "abX\n>cd!");
}

TEST_CASE("Escape leaves the multi-line editor and keeps the text") {
    Harness h;
    EditorScene s;
    auto body = [&](Context& c) { s(c); };
    focusEditor(h, s);
    h.type("keep");
    h.windowFrame(body);
    h.key(Key::Escape);
    h.windowFrame(body);
    CHECK_FALSE(s.active);
    CHECK(s.text == "keep");
}

TEST_CASE("a read-only multi-line field cannot be edited") {
    Harness h;
    EditorScene s;
    s.text = "fixed";
    s.opt.readOnly = true;
    auto body = [&](Context& c) { s(c); };
    focusEditor(h, s);
    h.type("x");
    h.key(Key::Backspace);
    h.key(Key::Enter);
    h.windowFrame(body);
    CHECK(s.text == "fixed");
}

TEST_CASE("paste keeps line breaks in the multi-line editor") {
    Harness h;
    std::string clip = "one\r\ntwo";
    h.ctx->setClipboardHandlers([&] { return clip; }, [&](std::string_view t) { clip = t; });
    EditorScene s;
    auto body = [&](Context& c) { s(c); };
    focusEditor(h, s);
    h.input.mods.shortcut = true;
    h.key(Key::V);
    h.windowFrame(body);
    h.input.mods.shortcut = false;
    CHECK(s.text == "one\ntwo");
}

// ---- Keyboard navigation ------------------------------------------------------------------------

namespace {
struct NavScene {
    Id a = 0, b = 0, c = 0, field = 0;
    int clicksA = 0;
    bool disableB = false;
    std::string name;
    void operator()(Context& ctx) {
        if (button(ctx, "A")) ++clicksA;
        a = ctx.lastItemId();
        button(ctx, "B", {.enabled = !disableB});
        b = ctx.lastItemId();
        button(ctx, "C");
        c = ctx.lastItemId();
        inputText(ctx, "Name", name);
        field = ctx.lastItemId();
    }
};
} // namespace

TEST_CASE("Tab and Shift+Tab move the focus ring through the window") {
    Harness h;
    NavScene s;
    auto body = [&](Context& c) { s(c); };
    h.windowFrame(body);
    CHECK(h.ctx->navId() == 0);
    h.key(Key::Tab);
    h.windowFrame(body);
    CHECK(h.ctx->navId() == s.a);
    CHECK(h.ctx->isNavVisible());
    CHECK(h.ctx->output().wantKeyboard);
    h.key(Key::Tab);
    h.windowFrame(body);
    CHECK(h.ctx->navId() == s.b);
    h.input.mods.shift = true;
    h.key(Key::Tab);
    h.windowFrame(body);
    CHECK(h.ctx->navId() == s.a);
    h.key(Key::Tab);
    h.windowFrame(body);
    CHECK(h.ctx->navId() == s.field); // wraps to the last item
    h.input.mods.shift = false;
}

TEST_CASE("Space activates the focused item and disabled items are skipped") {
    Harness h;
    NavScene s;
    s.disableB = true;
    auto body = [&](Context& c) { s(c); };
    h.windowFrame(body);
    h.key(Key::Tab);
    h.windowFrame(body);
    h.key(Key::Space);
    h.windowFrame(body);
    CHECK(s.clicksA == 1);
    h.key(Key::Down); // Down works like Tab
    h.windowFrame(body);
    CHECK(h.ctx->navId() == s.c);
}

TEST_CASE("Tab into a text field edits it, Tab out keeps the text") {
    Harness h;
    NavScene s;
    s.name = "old";
    auto body = [&](Context& c) { s(c); };
    h.windowFrame(body);
    h.input.mods.shift = true;
    h.key(Key::Tab); // previous from nothing = last item = the field
    h.windowFrame(body);
    h.input.mods.shift = false;
    h.windowFrame(body); // the field sees navEntered and starts editing (text selected)
    CHECK(h.ctx->focusId() == s.field);
    h.type("new");
    h.windowFrame(body);
    CHECK(s.name == "new");
    h.key(Key::Tab);
    h.windowFrame(body);
    CHECK(h.ctx->focusId() == 0);
    CHECK(s.name == "new");
    CHECK(h.ctx->navId() == s.a); // wrapped around
}

TEST_CASE("Left and Right step a focused slider") {
    Harness h;
    float v = 0.5f;
    auto body = [&](Context& c) { sliderFloat(c, "##v", v, 0.0f, 10.0f); };
    h.windowFrame(body);
    h.key(Key::Tab);
    h.windowFrame(body);
    h.key(Key::Right);
    h.windowFrame(body);
    CHECK(v == doctest::Approx(0.6f));
    h.key(Key::Left);
    h.key(Key::Left);
    h.windowFrame(body);
    CHECK(v == doctest::Approx(0.4f).epsilon(0.02));
}

TEST_CASE("a combo can be opened and picked with the keyboard") {
    Harness h;
    int current = 0;
    Id comboId = 0;
    const std::array<std::string_view, 3> items{"One", "Two", "Three"};
    auto body = [&](Context& c) {
        combo(c, "Pick", current, items);
        comboId = c.lastItemId();
    };
    h.windowFrame(body);
    h.key(Key::Tab);
    h.windowFrame(body);
    h.key(Key::Space);
    h.windowFrame(body); // opens
    h.windowFrame(body); // popup measured and shown
    h.key(Key::Down);
    h.windowFrame(body); // ring on "One"
    h.key(Key::Down);
    h.windowFrame(body); // "Two"
    h.key(Key::Enter);
    h.windowFrame(body);
    CHECK(current == 1);
    h.windowFrame(body);
    CHECK(h.ctx->navId() == comboId); // back on the combo
}

TEST_CASE("a mouse press hides the ring") {
    Harness h;
    NavScene s;
    auto body = [&](Context& c) { s(c); };
    h.windowFrame(body);
    h.key(Key::Tab);
    h.windowFrame(body);
    REQUIRE(h.ctx->isNavVisible());
    h.moveTo({390, 590});
    h.press();
    h.release();
    h.windowFrame(body);
    CHECK_FALSE(h.ctx->isNavVisible());
}
