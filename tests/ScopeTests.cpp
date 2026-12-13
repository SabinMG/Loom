// Begin/end rule, misuse reporting, RAII scopes, disabled scopes and item-state queries.

#include <cmath>
#include <limits>
#include <string>
#include <vector>

#include "Harness.hpp"

using namespace loom;

namespace {
/// Collects misuse reports instead of aborting.
struct Errors {
    std::vector<std::string> messages;
    explicit Errors(Harness& h) {
        h.ctx->setErrorHandler([this](std::string_view m) { messages.emplace_back(m); });
    }
    [[nodiscard]] bool any(std::string_view part) const {
        for (const std::string& m : messages)
            if (m.find(part) != std::string::npos) return true;
        return false;
    }
};

/// Alpha of the first vertex with this exact colour (ignoring alpha), or -1.
int alphaOf(const DrawData& d, Color c) {
    for (const DrawList* list : d.lists)
        for (const Vertex& v : list->vertices())
            if (v.color.r == c.r && v.color.g == c.g && v.color.b == c.b) return v.color.a;
    return -1;
}
} // namespace

// ---- Misuse reporting ---------------------------------------------------------------------------

TEST_CASE("an end call without its begin is reported and ignored") {
    Harness h;
    Errors e(h);
    h.windowFrame([](Context& c) {
        endChild(c);
        endTreeNode(c);
        c.endRow();
    });
    REQUIRE(e.messages.size() == 3);
    CHECK(e.any("endChild() does not match the innermost open scope, beginWindow(\"Test\")"));
    CHECK(e.any("endTreeNode()"));
    CHECK(e.any("endRow()"));
    e.messages.clear();
    h.windowFrame([](Context&) {}); // the window itself still closed cleanly
    CHECK(e.messages.empty());
}

TEST_CASE("closing scopes in the wrong order names the open one") {
    Harness h;
    Errors e(h);
    h.frame([](Context& c) {
        if (c.beginWindow("W")) {
            beginChild(c, "list", 50);
            c.endWindow(); // child still open
        }
    });
    CHECK(e.any("endWindow() does not match the innermost open scope, beginChild(\"list\"); close it with endChild() first"));
    // endFrame then reports both leftovers and unwinds them.
    CHECK(e.any("beginChild(\"list\") is missing its endChild() call at endFrame()"));
    CHECK(e.any("beginWindow(\"W\") is missing its endWindow() call at endFrame()"));
    e.messages.clear();
    h.frame([](Context& c) {
        if (c.beginWindow("W")) c.endWindow();
    });
    CHECK(e.messages.empty());
}

TEST_CASE("leftover ids and frame misuse are reported") {
    Harness h;
    Errors e(h);
    h.frame([](Context& c) { c.pushId("x"); });
    CHECK(e.any("pushId() without a matching popId()"));
    h.frame([](Context& c) { c.popId(); });
    CHECK(e.any("popId() without a matching pushId()"));
    h.frame([](Context& c) { button(c, "outside"); });
    CHECK(e.any("outside a window"));
    e.messages.clear();
    h.frame([](Context& c) {
        if (c.beginWindow("Twin")) c.endWindow();
        if (c.beginWindow("Twin")) c.endWindow();
    });
    CHECK(e.any("two windows titled \"Twin\""));
}

TEST_CASE("correct begin/end pairs report nothing") {
    Harness h;
    Errors e(h);
    bool flag = false;
    h.windowFrame([&](Context& c) {
        c.beginRow({1, 1});
        button(c, "A");
        button(c, "B");
        c.endRow();
        if (beginTreeNode(c, "Node", true)) {
            checkbox(c, "Flag", flag);
            endTreeNode(c);
        }
        beginTabBar(c, "tabs");
        if (tabItem(c, "One")) text(c, "1");
        endTabBar(c);
        beginChild(c, "child", 60);
        text(c, "inside");
        endChild(c);
        c.beginDisabled();
        button(c, "Off");
        c.endDisabled();
    });
    CHECK(e.messages.empty());
}

// ---- RAII scopes --------------------------------------------------------------------------------

TEST_CASE("scoped objects close what they opened") {
    Harness h;
    Errors e(h);
    int opened = 0;
    h.frame([&](Context& c) {
        c.setNextWindowRect(Rect::xywh(0, 0, 300, 400));
        if (scoped::Window w{c, "Scoped"}) {
            ++opened;
            scoped::PushId id{c, "section"};
            if (scoped::TreeNode node{c, "Closed"}) ++opened; // closed: no end call
            if (scoped::TreeNode node{c, "Open", true}) {
                ++opened;
                scoped::Row row{c, {1, 1}};
                button(c, "A");
                button(c, "B");
            }
            {
                scoped::Child child{c, "child", 40};
                scoped::Disabled off{c};
                button(c, "Off");
            }
        }
    });
    CHECK(opened == 2);
    CHECK(e.messages.empty());
}

TEST_CASE("a collapsed window's scope does not call endWindow") {
    Harness h;
    Errors e(h);
    bool open = false;
    h.frame([&](Context& c) {
        if (scoped::Window w{c, "Closed", {.open = &open}}) FAIL("closed window reported open");
    });
    CHECK(e.messages.empty());
}

// ---- Disabled -----------------------------------------------------------------------------------

TEST_CASE("widgets inside beginDisabled ignore the mouse") {
    Harness h;
    Rect r;
    int clicks = 0;
    bool check = false;
    Rect rc;
    auto body = [&](Context& c) {
        c.beginDisabled();
        CHECK(c.isDisabled());
        if (button(c, "Off")) ++clicks;
        r = c.lastItemRect();
        checkbox(c, "Check", check);
        rc = c.lastItemRect();
        c.endDisabled();
        CHECK_FALSE(c.isDisabled());
    };
    h.windowFrame(body);
    h.moveTo(r.center());
    h.press();
    h.release();
    h.windowFrame(body);
    h.moveTo(rc.center());
    h.press();
    h.release();
    h.windowFrame(body);
    CHECK(clicks == 0);
    CHECK_FALSE(check);
}

TEST_CASE("beginDisabled(false) is a no-op and scopes nest") {
    Harness h;
    h.windowFrame([](Context& c) {
        c.beginDisabled(false);
        CHECK_FALSE(c.isDisabled());
        c.beginDisabled(true);
        c.beginDisabled(false); // an inner enabled scope cannot re-enable
        CHECK(c.isDisabled());
        c.endDisabled();
        c.endDisabled();
        CHECK_FALSE(c.isDisabled());
        c.endDisabled();
    });
}

TEST_CASE("disabled drawing is faded by Style::disabledAlpha") {
    Harness h;
    h.ctx->style().disabledAlpha = 0.5f;
    const Color normal{250, 1, 2, 200}, faded{250, 3, 4, 200};
    const DrawData& d = h.windowFrame([&](Context& c) {
        c.drawList().rectFilled(Rect::xywh(10, 10, 10, 10), normal);
        c.beginDisabled();
        c.drawList().rectFilled(Rect::xywh(30, 10, 10, 10), faded);
        c.endDisabled();
        c.drawList().rectFilled(Rect::xywh(50, 10, 10, 10), Color{250, 5, 6, 200});
    });
    CHECK(alphaOf(d, normal) == 200);
    CHECK(alphaOf(d, faded) == 100);
    CHECK(alphaOf(d, Color{250, 5, 6, 200}) == 200);
}

// ---- Item state ---------------------------------------------------------------------------------

TEST_CASE("drag reports activation, edits and deactivation after edit") {
    Harness h;
    float v = 0.0f;
    Rect r;
    bool activated = false, edited = false, deactivated = false, afterEdit = false, active = false;
    auto body = [&](Context& c) {
        dragFloat(c, "##d", v, {.speed = 1.0f});
        r = c.lastItemRect();
        active = c.isItemActive();
        activated = c.isItemActivated();
        edited = c.isItemEdited();
        deactivated = c.isItemDeactivated();
        afterEdit = c.isItemDeactivatedAfterEdit();
    };
    h.windowFrame(body);
    CHECK_FALSE(active);
    h.moveTo(r.center());
    h.press();
    h.windowFrame(body);
    CHECK(activated);
    CHECK(active);
    CHECK_FALSE(edited);
    h.moveTo(r.center() + Vec2{5, 0});
    h.windowFrame(body);
    CHECK_FALSE(activated);
    CHECK(edited);
    CHECK_FALSE(deactivated);
    h.windowFrame(body); // held, not moving
    CHECK_FALSE(edited);
    h.release();
    h.windowFrame(body);
    CHECK(deactivated);
    CHECK(afterEdit);
    h.windowFrame(body);
    CHECK_FALSE(deactivated);
    CHECK_FALSE(afterEdit);

    // A click without moving deactivates without an edit.
    h.press();
    h.windowFrame(body);
    h.release();
    h.windowFrame(body);
    CHECK(deactivated);
    CHECK_FALSE(afterEdit);
}

TEST_CASE("a click within one frame activates and deactivates") {
    Harness h;
    bool check = false;
    Rect r;
    bool activated = false, deactivated = false, afterEdit = false, edited = false;
    auto body = [&](Context& c) {
        checkbox(c, "Check", check);
        r = c.lastItemRect();
        activated = c.isItemActivated();
        deactivated = c.isItemDeactivated();
        afterEdit = c.isItemDeactivatedAfterEdit();
        edited = c.isItemEdited();
    };
    h.windowFrame(body);
    h.moveTo(r.center());
    h.press();
    h.release();
    h.windowFrame(body);
    CHECK(check);
    CHECK(edited);
    CHECK(deactivated);
    CHECK(afterEdit);
    CHECK_FALSE(activated); // no longer active by the end of the call
}

TEST_CASE("text input is active while focused and reports the finished edit") {
    Harness h;
    std::string name = "ab";
    Rect r;
    bool active = false, afterEdit = false, edited = false;
    auto body = [&](Context& c) {
        inputText(c, "##name", name);
        r = c.lastItemRect();
        active = c.isItemActive();
        edited = c.isItemEdited();
        afterEdit = c.isItemDeactivatedAfterEdit();
    };
    h.windowFrame(body);
    h.moveTo(r.center());
    h.press();
    h.release();
    h.windowFrame(body);
    CHECK(active); // focused after the mouse is released
    h.type("c");
    h.windowFrame(body);
    CHECK(edited);
    CHECK(name == "abc");
    CHECK_FALSE(afterEdit);
    h.key(Key::Enter);
    h.windowFrame(body);
    CHECK_FALSE(active);
    CHECK(afterEdit);
}

TEST_CASE("disabled items never become active") {
    Harness h;
    float v = 1.0f;
    Rect r;
    bool active = false;
    auto body = [&](Context& c) {
        c.beginDisabled();
        dragFloat(c, "##d", v);
        r = c.lastItemRect();
        active = c.isItemActive();
        c.endDisabled();
    };
    h.windowFrame(body);
    h.moveTo(r.center());
    h.press();
    h.windowFrame(body);
    h.moveTo(r.center() + Vec2{40, 0});
    h.windowFrame(body);
    CHECK_FALSE(active);
    CHECK(v == 1.0f);
    h.release();
    h.windowFrame(body);
}

// ---- Options ------------------------------------------------------------------------------------

TEST_CASE("dragInt defaults cover the whole int range without overflow") {
    Harness h;
    int i = std::numeric_limits<int>::max() - 1;
    Rect r;
    auto body = [&](Context& c) {
        dragInt(c, "##i", i, {.speed = 1000.0f});
        r = c.lastItemRect();
    };
    h.windowFrame(body);
    h.moveTo(r.center());
    h.press();
    h.windowFrame(body);
    h.moveTo(r.center() + Vec2{100, 0});
    h.windowFrame(body);
    CHECK(i == std::numeric_limits<int>::max());
    h.release();
    h.windowFrame(body);
}

TEST_CASE("slider precision -1 does not snap") {
    Harness h;
    float snapped = 0.0f, raw = 0.0f;
    Rect r1, r2;
    auto body = [&](Context& c) {
        sliderFloat(c, "##a", snapped, 0.0f, 1.0f, {.precision = 1});
        r1 = c.lastItemRect();
        sliderFloat(c, "##b", raw, 0.0f, 1.0f, {.precision = -1});
        r2 = c.lastItemRect();
    };
    h.windowFrame(body);
    const float x = r1.min.x + r1.width() * 0.537f;
    h.moveTo({x, r1.center().y});
    h.press();
    h.windowFrame(body);
    h.release();
    h.windowFrame(body);
    h.moveTo({x, r2.center().y});
    h.press();
    h.windowFrame(body);
    h.release();
    h.windowFrame(body);
    const float tenths = snapped * 10.0f;
    CHECK(tenths == doctest::Approx(std::round(tenths)));
    CHECK(raw * 100.0f != doctest::Approx(std::round(raw * 100.0f)).epsilon(1e-4));
}
