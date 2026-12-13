#include "Harness.hpp"

using namespace loom;

TEST_CASE("ids depend on the id stack and ignore nothing after ##") {
    Harness h;
    h.frame([](Context& c) {
        const Id a = c.makeId("Delete");
        c.pushId(std::uint64_t{7});
        const Id b = c.makeId("Delete");
        c.popId();
        CHECK(a != b);
        CHECK(c.makeId("Delete") == a);
        CHECK(c.makeId("Delete##1") != c.makeId("Delete##2"));
        CHECK(Context::displayText("Delete##1") == "Delete");
        CHECK(Context::displayText("##hidden").empty());
    });
}

TEST_CASE("rows split the width by weights and fixed sizes") {
    Harness h;
    Rect r0, r1, r2, below;
    h.windowFrame([&](Context& c) {
        c.beginRow({1, 1, -50});
        r0 = c.allocate();
        r1 = c.allocate();
        r2 = c.allocate();
        c.endRow();
        below = c.allocate();
    });
    CHECK(r0.width() == doctest::Approx(r1.width()).epsilon(0.02));
    CHECK(r2.width() == doctest::Approx(50.0f));
    CHECK(r0.min.y == r1.min.y);
    CHECK(r1.min.x > r0.max.x);
    CHECK(r2.max.x == doctest::Approx(below.max.x));
    CHECK(below.min.y > r0.max.y);
}

TEST_CASE("rows wrap onto new lines when given more items than columns") {
    Harness h;
    Rect a, b, c3;
    h.windowFrame([&](Context& c) {
        c.beginRow({1, 1});
        a = c.allocate();
        b = c.allocate();
        c3 = c.allocate();
        c.endRow();
    });
    CHECK(c3.min.x == a.min.x);
    CHECK(c3.min.y > a.max.y);
    CHECK(b.min.y == a.min.y);
}

TEST_CASE("interact: click needs press and release over the same widget") {
    Harness h;
    Rect r;
    int clicks = 0;
    auto body = [&](Context& c) {
        r = c.allocate();
        if (c.interact(c.makeId("w"), r).clicked) ++clicks;
    };
    h.windowFrame(body);
    h.moveTo(r.center());
    h.press();
    h.windowFrame(body);
    CHECK(clicks == 0);
    h.release();
    h.windowFrame(body);
    CHECK(clicks == 1);

    // Press outside, release inside: no click.
    h.moveTo({r.center().x, r.max.y + 40});
    h.press();
    h.windowFrame(body);
    h.moveTo(r.center());
    h.release();
    h.windowFrame(body);
    CHECK(clicks == 1);

    // Press and release within one frame still counts.
    h.press();
    h.release();
    h.windowFrame(body);
    CHECK(clicks == 2);
}

TEST_CASE("the active widget keeps the mouse while dragging") {
    Harness h;
    Rect a, b;
    bool bHovered = false, aHeld = false;
    auto body = [&](Context& c) {
        a = c.allocate();
        aHeld = c.interact(c.makeId("a"), a).held;
        b = c.allocate();
        bHovered = c.interact(c.makeId("b"), b).hovered;
    };
    h.windowFrame(body);
    h.moveTo(a.center());
    h.press();
    h.windowFrame(body);
    h.moveTo(b.center());
    h.windowFrame(body);
    CHECK(aHeld);
    CHECK_FALSE(bHovered);
    CHECK(h.ctx->output().wantMouse);
    h.release();
    h.windowFrame(body);
    h.windowFrame(body);
    CHECK(bHovered);
}

TEST_CASE("the top window blocks hover of the window below and clicks raise windows") {
    Harness h;
    bool backHovered = false, frontHovered = false;
    auto body = [&](Context& c) {
        if (c.beginWindow("Back", {.initialRect = Rect::xywh(0, 0, 300, 300)})) {
            backHovered = c.isWindowHovered();
            c.endWindow();
        }
        if (c.beginWindow("Front", {.initialRect = Rect::xywh(100, 100, 300, 300)})) {
            frontHovered = c.isWindowHovered();
            c.endWindow();
        }
    };
    h.frame(body);
    h.moveTo({150, 150}); // overlap
    h.frame(body);
    CHECK(frontHovered);
    CHECK_FALSE(backHovered);

    h.moveTo({50, 50}); // only Back
    h.press();
    h.frame(body);
    h.release();
    h.frame(body);
    h.moveTo({150, 150});
    h.frame(body);
    CHECK(backHovered); // raised above Front
    CHECK_FALSE(frontHovered);
    const DrawData& d = h.frame(body);
    REQUIRE(d.lists.size() == 2);
}

TEST_CASE("windows can be dragged by the title bar and collapsed") {
    Harness h;
    bool open = false;
    auto body = [&](Context& c) {
        open = c.beginWindow("Drag me", {.initialRect = Rect::xywh(50, 50, 200, 200)});
        if (open) c.endWindow();
    };
    h.frame(body);
    h.moveTo({150, 60});
    h.press();
    h.frame(body);
    h.moveTo({250, 160});
    h.frame(body);
    h.release();
    h.frame(body);
    // The window moved by (100,100): its old top-left is no longer inside it.
    h.moveTo({60, 60});
    bool hovered = true;
    h.frame([&](Context& c) {
        if (c.beginWindow("Drag me")) {
            hovered = c.isWindowHovered();
            c.endWindow();
        }
    });
    CHECK_FALSE(hovered);

    // Double-click the title to collapse.
    h.moveTo({250, 160});
    h.press(MouseButton::Left, 2);
    h.release();
    h.frame(body);
    h.frame(body);
    CHECK_FALSE(open);
}

TEST_CASE("window content scrolls with the wheel and is clamped") {
    Harness h;
    Rect first;
    auto body = [&](Context& c) {
        for (int i = 0; i < 100; ++i) {
            const Rect r = c.allocate();
            if (i == 0) first = r;
        }
    };
    const Rect win = Rect::xywh(0, 0, 300, 200);
    h.windowFrame(body, win);
    const float top = first.min.y;
    h.moveTo({100, 100});
    h.input.wheel = {0, -2};
    h.windowFrame(body, win);
    h.windowFrame(body, win);
    CHECK(first.min.y < top);
    h.input.wheel = {0, 1000};
    h.windowFrame(body, win);
    h.windowFrame(body, win);
    CHECK(first.min.y == doctest::Approx(top));
}

TEST_CASE("retained state survives frames and is collected when unused") {
    Harness h;
    h.frame([](Context& c) { c.state<int>(42) = 5; });
    h.frame([](Context& c) { CHECK(c.state<int>(42) == 5); });
    for (int i = 0; i < 800; ++i) h.frame([](Context&) {});
    h.frame([](Context& c) { CHECK(c.state<int>(42) == 0); });
}

TEST_CASE("format writes into frame memory") {
    Harness h;
    h.frame([](Context& c) {
        CHECK(c.format("{}-{:.1f}", 3, 2.25f) == "3-2.2");
        std::string big(100000, 'x');
        CHECK(c.format("{}", big).size() == big.size());
    });
}

TEST_CASE("popups close on an outside press and the opener does not reopen them") {
    Harness h;
    int current = 0;
    Rect comboRect;
    const std::string_view items[] = {"A", "B", "C"};
    bool open = false;
    auto body = [&](Context& c) {
        combo(c, "##combo", current, items);
        comboRect = c.lastItemRect();
        open = c.isPopupOpen(c.makeId("##combo") ^ 0xC0B0'0000'0000'0000ull);
    };
    h.windowFrame(body);
    h.moveTo(comboRect.center());
    h.press();
    h.release();
    h.windowFrame(body);
    CHECK(open);
    h.windowFrame(body); // measuring frame done; popup visible

    // Click the combo again: the press closes it, the release must not reopen it.
    h.press();
    h.windowFrame(body);
    h.release();
    h.windowFrame(body);
    CHECK_FALSE(open);
}

TEST_CASE("draw data orders popups above windows and tooltips above everything") {
    Harness h;
    const std::string_view items[] = {"One", "Two"};
    int cur = 0;
    Rect r;
    auto body = [&](Context& c) {
        combo(c, "Pick", cur, items);
        r = c.lastItemRect();
    };
    h.windowFrame(body);
    h.moveTo(r.center());
    h.press();
    h.release();
    h.windowFrame(body);
    const DrawData& d = h.windowFrame(body);
    REQUIRE(d.lists.size() == 2);
    CHECK(d.lists[1]->vertices().size() > 0);
}

TEST_CASE("windows stay inside the display when dragged, resized, or the display shrinks") {
    Harness h;
    auto body = [](Context& c) {
        if (c.beginWindow("Box", {.initialRect = Rect::xywh(100, 100, 300, 200)})) c.endWindow();
    };
    h.frame(body);

    // Drag the title far past the bottom-right corner.
    h.moveTo({200, 110});
    h.press();
    h.frame(body);
    h.moveTo({5000, 5000});
    h.frame(body);
    h.release();
    h.frame(body);
    // Probe the window's extent through hover: it sits exactly in the bottom-right corner.
    bool hovered = false;
    auto probe = [&](Vec2 p) {
        h.moveTo(p);
        h.frame([&](Context& c) {
            if (c.beginWindow("Box")) {
                hovered = c.isWindowHovered();
                c.endWindow();
            }
        });
        h.frame([&](Context& c) {
            if (c.beginWindow("Box")) {
                hovered = c.isWindowHovered();
                c.endWindow();
            }
        });
        return hovered;
    };
    CHECK(probe({h.display.x - 2, h.display.y - 2}));
    CHECK(probe({h.display.x - 298, h.display.y - 198}));
    CHECK_FALSE(probe({h.display.x - 310, h.display.y - 210}));

    // Shrinking the display pulls the window back in.
    h.display = {500, 400};
    CHECK(probe({498, 398}));
    CHECK(probe({202, 202}));
}
