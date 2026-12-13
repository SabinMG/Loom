#include "Harness.hpp"

using namespace loom;

namespace {
/// Clicks the centre of whatever `body` reports as its last item.
template <class Body>
void clickLastItem(Harness& h, Body& body, Rect& rect) {
    h.windowFrame(body);
    h.moveTo(rect.center());
    h.press();
    h.release();
    h.windowFrame(body);
}
} // namespace

TEST_CASE("button reports a click once") {
    Harness h;
    Rect r;
    int clicks = 0;
    auto body = [&](Context& c) {
        if (button(c, "OK")) ++clicks;
        r = c.lastItemRect();
    };
    clickLastItem(h, body, r);
    CHECK(clicks == 1);
    h.windowFrame(body);
    CHECK(clicks == 1);
}

TEST_CASE("disabled button never clicks") {
    Harness h;
    Rect r;
    int clicks = 0;
    auto body = [&](Context& c) {
        if (button(c, "No", {.enabled = false})) ++clicks;
        r = c.lastItemRect();
    };
    clickLastItem(h, body, r);
    CHECK(clicks == 0);
}

TEST_CASE("checkbox, radio and toggle change their values") {
    Harness h;
    bool check = false, sw = false;
    int radio = 0;
    Rect rc, rr, rs;
    auto body = [&](Context& c) {
        checkbox(c, "Check", check);
        rc = c.lastItemRect();
        radioButton(c, "Two", radio, 2);
        rr = c.lastItemRect();
        toggleSwitch(c, "Switch", sw);
        rs = c.lastItemRect();
    };
    clickLastItem(h, body, rc);
    CHECK(check);
    clickLastItem(h, body, rr);
    CHECK(radio == 2);
    clickLastItem(h, body, rs);
    CHECK(sw);
}

TEST_CASE("slider follows the mouse and clamps") {
    Harness h;
    float v = 0.0f;
    Rect r;
    auto body = [&](Context& c) {
        sliderFloat(c, "##s", v, 0.0f, 10.0f);
        r = c.lastItemRect();
    };
    h.windowFrame(body);
    h.moveTo({r.min.x + 1, r.center().y});
    h.press();
    h.windowFrame(body);
    CHECK(v == doctest::Approx(0.0f));
    h.moveTo({r.center().x, r.center().y});
    h.windowFrame(body);
    CHECK(v == doctest::Approx(5.0f).epsilon(0.05));
    h.moveTo({r.max.x + 500, r.center().y});
    h.windowFrame(body);
    CHECK(v == doctest::Approx(10.0f));
    h.release();
    h.windowFrame(body);

    int iv = 3;
    auto ibody = [&](Context& c) {
        sliderInt(c, "##i", iv, 0, 4);
        r = c.lastItemRect();
    };
    h.windowFrame(ibody);
    h.moveTo({r.min.x - 50, r.center().y});
    h.windowFrame(ibody);
    CHECK(iv == 3); // hover alone changes nothing
}

TEST_CASE("dragFloat changes by speed per logical pixel") {
    Harness h;
    float v = 1.0f;
    Rect r;
    auto body = [&](Context& c) {
        dragFloat(c, "##d", v, {.speed = 0.5f});
        r = c.lastItemRect();
    };
    h.windowFrame(body);
    h.moveTo(r.center());
    h.press();
    h.windowFrame(body);
    h.moveTo(r.center() + Vec2{10, 0});
    h.windowFrame(body);
    CHECK(v == doctest::Approx(6.0f));
    h.release();
    h.windowFrame(body);
}

TEST_CASE("inputText: typing, editing keys, submit and cancel") {
    Harness h;
    std::string value = "abc";
    Rect r;
    bool submitted = false;
    auto body = [&](Context& c) {
        inputText(c, "##t", value);
        submitted = inputTextSubmitted(c);
        r = c.lastItemRect();
    };
    h.windowFrame(body);
    h.moveTo({r.max.x - 2, r.center().y}); // click at the end
    h.press();
    h.release();
    h.windowFrame(body);
    CHECK(h.ctx->focusId() != 0);
    CHECK(h.ctx->output().wantTextInput);

    h.type("de");
    h.windowFrame(body);
    CHECK(value == "abcde");
    h.key(Key::Backspace);
    h.key(Key::Left);
    h.type("X");
    h.windowFrame(body);
    CHECK(value == "abcXd");

    h.input.mods.ctrl = h.input.mods.shortcut = true; // modifiers are state: held during the frame
    h.key(Key::A); // select all
    h.key(Key::C);
    h.type("new");
    h.windowFrame(body);
    h.input.mods.ctrl = h.input.mods.shortcut = false;
    CHECK(value == "new");
    CHECK(h.ctx->clipboardText() == "abcXd");

    h.key(Key::Enter);
    h.windowFrame(body);
    CHECK(submitted);
    CHECK(h.ctx->focusId() == 0);

    // Escape restores the value from when editing began.
    h.moveTo({r.max.x - 2, r.center().y});
    h.press();
    h.release();
    h.windowFrame(body);
    h.type("zzz");
    h.windowFrame(body);
    CHECK(value == "newzzz");
    h.key(Key::Escape);
    h.windowFrame(body);
    CHECK(value == "new");
    CHECK_FALSE(submitted);
}

TEST_CASE("inputText handles UTF-8 and word deletion") {
    Harness h;
    std::string value;
    Rect r;
    auto body = [&](Context& c) {
        inputText(c, "##u", value, {.maxLength = 64});
        r = c.lastItemRect();
    };
    h.windowFrame(body);
    h.moveTo(r.center());
    h.press();
    h.release();
    h.windowFrame(body);
    h.type("héllo wörld");
    h.windowFrame(body);
    CHECK(value == "héllo wörld");
    h.input.mods.ctrl = true;
    h.key(Key::Backspace);
    h.windowFrame(body);
    h.input.mods.ctrl = false;
    CHECK(value == "héllo ");
    h.key(Key::Backspace);
    h.key(Key::Backspace);
    h.windowFrame(body);
    CHECK(value == "héll");
}

TEST_CASE("inputText honours maxLength on code point boundaries") {
    Harness h;
    std::string value;
    Rect r;
    auto body = [&](Context& c) {
        inputText(c, "##m", value, {.maxLength = 4});
        r = c.lastItemRect();
    };
    h.windowFrame(body);
    h.moveTo(r.center());
    h.press();
    h.release();
    h.windowFrame(body);
    h.type("abcé"); // é is 2 bytes: only "abc" fits in 4
    h.windowFrame(body);
    CHECK(value == "abc");
}

TEST_CASE("combo selects an item from its popup") {
    Harness h;
    int cur = 0;
    const std::string_view items[] = {"Alpha", "Beta", "Gamma"};
    Rect r;
    auto body = [&](Context& c) {
        combo(c, "##c", cur, items);
        r = c.lastItemRect();
    };
    clickLastItem(h, body, r);
    h.windowFrame(body); // popup measured, now shown below the combo
    const float rowH = h.ctx->frameHeight() + h.ctx->px(h.ctx->style().itemSpacing.y);
    // Items start a few pixels below the combo; click the middle of the third row.
    h.moveTo({r.center().x, r.max.y + h.ctx->px(6.0f) + rowH * 2.0f + h.ctx->frameHeight() * 0.5f});
    h.press();
    h.release();
    h.windowFrame(body);
    CHECK(cur == 2);
    CHECK(h.windowFrame(body).lists.size() == 1); // popup closed: only the window is drawn
}

TEST_CASE("collapsing header and tree node remember their state") {
    Harness h;
    bool header = false, node = false;
    Rect rh, rn;
    auto body = [&](Context& c) {
        header = collapsingHeader(c, "Header");
        rh = c.lastItemRect();
        node = beginTreeNode(c, "Node", true);
        rn = c.lastItemRect();
        if (node) endTreeNode(c);
    };
    h.windowFrame(body);
    CHECK_FALSE(header);
    CHECK(node);
    clickLastItem(h, body, rh);
    h.windowFrame(body);
    CHECK(header);
    clickLastItem(h, body, rn);
    h.windowFrame(body);
    CHECK_FALSE(node);
}

TEST_CASE("tabs: first tab selected by default, click switches") {
    Harness h;
    bool a = false, b = false;
    Rect rb;
    auto body = [&](Context& c) {
        if (beginTabBar(c, "tabs")) {
            a = tabItem(c, "A");
            b = tabItem(c, "B");
            rb = c.lastItemRect();
            endTabBar(c);
        }
    };
    h.windowFrame(body);
    CHECK(a);
    CHECK_FALSE(b);
    clickLastItem(h, body, rb);
    h.windowFrame(body);
    CHECK_FALSE(a);
    CHECK(b);
}

TEST_CASE("listBox scrolls and selects") {
    Harness h;
    int cur = -1;
    std::vector<std::string> names;
    for (int i = 0; i < 20; ++i) names.push_back("Item " + std::to_string(i));
    std::vector<std::string_view> items(names.begin(), names.end());
    Rect box;
    auto body = [&](Context& c) {
        listBox(c, "##l", cur, items, 3);
        box = c.lastItemRect();
    };
    h.windowFrame(body);
    h.windowFrame(body); // content height known: scrollbar appears
    h.moveTo({box.min.x + 20, box.min.y + h.ctx->px(4.0f) + h.ctx->frameHeight() * 0.5f});
    h.press();
    h.release();
    h.windowFrame(body);
    CHECK(cur == 0);
    h.input.wheel = {0, -10}; // scroll to the bottom
    h.windowFrame(body);
    h.press();
    h.release();
    h.windowFrame(body);
    CHECK(cur > 3);
}

TEST_CASE("tooltip appears only after the hover delay") {
    Harness h;
    Rect r;
    auto body = [&](Context& c) {
        button(c, "Hover");
        r = c.lastItemRect();
        tooltip(c, "Help");
    };
    h.windowFrame(body);
    h.moveTo(r.center());
    const DrawData& early = h.windowFrame(body);
    CHECK(early.lists.size() == 1);
    for (int i = 0; i < 40; ++i) h.windowFrame(body); // ~0.66 s
    const DrawData& late = h.windowFrame(body);
    CHECK(late.lists.size() == 2);
}

TEST_CASE("context menu opens on right click and menu items close it") {
    Harness h;
    Rect r;
    int picked = 0;
    bool menuOpen = false;
    auto body = [&](Context& c) {
        button(c, "Target");
        r = c.lastItemRect();
        menuOpen = false;
        if (beginContextMenu(c, "menu")) {
            menuOpen = true;
            if (menuItem(c, "Pick", "Ctrl+P")) ++picked;
            endContextMenu(c);
        }
    };
    h.windowFrame(body);
    h.moveTo(r.center());
    h.press(MouseButton::Right);
    h.release(MouseButton::Right);
    h.windowFrame(body);
    CHECK(menuOpen);
    h.windowFrame(body);
    // The menu opens at the mouse; its first item is just below-right of it.
    h.moveTo(r.center() + Vec2{20, h.ctx->px(4.0f) + h.ctx->frameHeight() * 0.5f + 2});
    h.press();
    h.release();
    h.windowFrame(body);
    CHECK(picked == 1);
    h.windowFrame(body);
    CHECK_FALSE(menuOpen);
}

TEST_CASE("every widget draws without breaking the stacks") {
    Harness h;
    bool b = true;
    int i = 1;
    float f = 0.5f, rgb[3] = {1, 0, 0}, a = 1;
    std::string s = "text";
    const std::string_view items[] = {"x", "y"};
    for (int frame = 0; frame < 3; ++frame)
        h.windowFrame([&](Context& c) {
            text(c, "line1\nline2");
            textDim(c, "dim");
            textWrapped(c, "a b c d e f g h i j k l m n o p q r s t u v w x y z aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa");
            labelValue(c, "k", "v");
            separator(c);
            separatorText(c, "sep");
            selectable(c, "sel", true);
            segmented(c, "seg", items, i);
            dragInt(c, "di", i);
            progressBar(c, f);
            colorEdit(c, "col", rgb, &a);
            inputText(c, "pw", s, {.password = true});
            beginChild(c, "child", 60);
            for (int k = 0; k < 10; ++k) checkbox(c, c.format("c{}", k), b);
            endChild(c);
            image(c, 1234, {32, 32});
        });
    const DrawData& d = h.windowFrame([](Context&) {});
    CHECK(d.lists.size() == 1);
}


TEST_CASE("after a combo, the last item is the combo even while its popup is open") {
    Harness h;
    int cur = 0;
    const std::string_view items[] = {"A", "B"};
    Rect first, later;
    auto body = [&](Context& c) {
        combo(c, "##c", cur, items);
        later = c.lastItemRect();
    };
    h.windowFrame(body);
    first = later;
    h.moveTo(first.center());
    h.press();
    h.release();
    h.windowFrame(body);
    h.windowFrame(body);
    CHECK(later == first);
}

TEST_CASE("menu bar: press opens a menu, hovering another header switches, items fire") {
    Harness h;
    int quit = 0, about = 0;
    bool fileOpen = false, helpOpen = false;
    const Rect bar = Rect::xywh(0, 0, 400, 28);
    auto body = [&](Context& c) {
        beginMenuBar(c, bar);
        fileOpen = beginMenu(c, "File");
        if (fileOpen) {
            if (menuItem(c, "Quit")) ++quit;
            endMenu(c);
        }
        helpOpen = beginMenu(c, "Help");
        if (helpOpen) {
            if (menuItem(c, "About")) ++about;
            endMenu(c);
        }
        endMenuBar(c);
    };
    const Rect win = Rect::xywh(0, 0, 800, 600);
    h.windowFrame(body, win);
    h.moveTo({15, 14}); // over "File"
    h.press();
    h.release();
    h.windowFrame(body, win);
    CHECK(fileOpen);
    h.windowFrame(body, win);
    h.moveTo({60, 14}); // over "Help": switches without clicking
    h.windowFrame(body, win);
    h.windowFrame(body, win);
    CHECK(helpOpen);
    CHECK_FALSE(fileOpen);
    // First item sits just below the bar.
    h.moveTo({70, 28 + 2 + 4 + h.ctx->frameHeight() * 0.5f});
    h.press();
    h.release();
    h.windowFrame(body, win);
    CHECK(about == 1);
    h.windowFrame(body, win);
    CHECK_FALSE(helpOpen);
    CHECK(quit == 0);
}

TEST_CASE("splitter drags a size and clamps it") {
    Harness h;
    float size = 100.0f, sizeInv = 100.0f;
    const Rect bar = Rect::xywh(100, 0, 6, 300), barInv = Rect::xywh(300, 0, 6, 300);
    auto body = [&](Context& c) {
        splitter(c, "s", bar, Axis::X, size, 50.0f, 150.0f);
        splitter(c, "t", barInv, Axis::X, sizeInv, 50.0f, 150.0f, true);
    };
    h.windowFrame(body);
    h.moveTo({103, 50});
    h.press();
    h.windowFrame(body);
    h.moveTo({133, 50});
    h.windowFrame(body);
    CHECK(size == doctest::Approx(130.0f));
    h.moveTo({500, 50});
    h.windowFrame(body);
    CHECK(size == doctest::Approx(150.0f));
    h.release();
    h.windowFrame(body);
    h.moveTo({303, 50});
    h.press();
    h.windowFrame(body);
    h.moveTo({283, 50}); // dragging left grows an inverted (right-hand) panel
    h.windowFrame(body);
    CHECK(sizeInv == doctest::Approx(120.0f));
    h.release();
    h.windowFrame(body);
}
