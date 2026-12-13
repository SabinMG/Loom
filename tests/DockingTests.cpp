// Docking: dock spaces, splits, tabs, drag-to-dock, undocking, persistence.

#include <map>
#include <string>
#include <vector>

#include "Harness.hpp"

using namespace loom;

namespace {

/// A dock space over the whole display and some windows; records what each window showed.
struct DockScene {
    std::vector<std::string> windows{"A", "B"};
    std::map<std::string, Rect> shown;    ///< body region of windows that returned true
    std::map<std::string, bool> docked;
    std::map<std::string, bool*> open;    ///< optional close flags
    std::map<std::string, std::uint32_t> flags;
    Rect floating = Rect::xywh(300, 300, 220, 160);
    Id dock = 0;
    bool submitSpace = true;

    void operator()(Context& c) {
        shown.clear();
        docked.clear();
        if (submitSpace) dock = c.dockSpace("main", {{0, 0}, c.displaySize()});
        for (const std::string& w : windows) {
            WindowOptions o{.initialRect = floating};
            if (auto f = flags.find(w); f != flags.end()) o.flags = f->second;
            if (auto p = open.find(w); p != open.end()) o.open = p->second;
            if (c.beginWindow(w, o)) {
                shown[w] = c.visibleRegion();
                docked[w] = c.isWindowDocked();
                text(c, w);
                c.endWindow();
            }
        }
    }
};

void frames(Harness& h, DockScene& s, int n = 2) {
    for (int i = 0; i < n; ++i) h.frame(std::ref(s));
}

/// Drags with the left button from `from` to `to` over a few frames and releases there.
void drag(Harness& h, DockScene& s, Vec2 from, Vec2 to) {
    h.moveTo(from);
    frames(h, s, 1);
    h.press();
    frames(h, s, 1);
    h.moveTo({(from.x + to.x) * 0.5f, (from.y + to.y) * 0.5f});
    frames(h, s, 1);
    h.moveTo(to);
    frames(h, s, 2);
    h.release();
    frames(h, s, 1);
}

float titleH(Harness& h) { return h.font->lineHeight() + 12.0f; }

} // namespace

TEST_CASE("dockSplit and dockWindow build a layout") {
    Harness h;
    DockScene s;
    frames(h, s, 1);
    CHECK(h.ctx->isDockSpaceEmpty(s.dock));
    const auto [left, rest] = h.ctx->dockSplit(s.dock, DockSide::Left, 0.25f);
    REQUIRE(left != 0);
    REQUIRE(rest != 0);
    h.ctx->dockWindow("A", left);
    h.ctx->dockWindow("B", rest);
    CHECK_FALSE(h.ctx->isDockSpaceEmpty(s.dock));
    frames(h, s, 1); // visible in the first frame after docking
    REQUIRE(s.shown.contains("A"));
    REQUIRE(s.shown.contains("B"));
    CHECK(s.docked["A"]);
    CHECK(s.shown["A"].min.x == doctest::Approx(0.0f));
    CHECK(s.shown["A"].max.x == doctest::Approx(255.0f).epsilon(0.01));
    CHECK(s.shown["B"].min.x > s.shown["A"].max.x);
    CHECK(s.shown["B"].max.x == doctest::Approx(1024.0f));
    CHECK(s.shown["A"].min.y == doctest::Approx(titleH(h))); // below the tab bar
}

TEST_CASE("windows in one node are tabs; clicking a tab selects it") {
    Harness h;
    DockScene s;
    frames(h, s, 1);
    h.ctx->dockWindow("A", s.dock);
    h.ctx->dockWindow("B", s.dock);
    frames(h, s);
    CHECK_FALSE(s.shown.contains("A")); // the last docked is selected
    REQUIRE(s.shown.contains("B"));
    h.moveTo({12, titleH(h) * 0.5f + 2}); // first tab: A
    frames(h, s, 1);
    h.press();
    frames(h, s, 1);
    h.release();
    frames(h, s, 2);
    CHECK(s.shown.contains("A"));
    CHECK_FALSE(s.shown.contains("B"));
}

TEST_CASE("dragging a window's title onto a drop target docks it") {
    Harness h;
    DockScene s;
    s.windows = {"A", "C"};
    frames(h, s, 1);
    h.ctx->dockWindow("A", s.dock);
    frames(h, s);
    REQUIRE(s.shown.contains("C"));
    CHECK_FALSE(s.docked["C"]);
    const Vec2 centre = Rect{{0, titleH(h)}, {1024, 768}}.center(); // A's node (content rect centre is near)
    const Vec2 nodeCentre = Rect{{0, 0}, {1024, 768}}.center();
    (void)centre;
    // Right zone: one zone width (32) plus the gap (6) right of the node centre.
    drag(h, s, {s.floating.min.x + 60, s.floating.min.y + 10}, {nodeCentre.x + 38, nodeCentre.y});
    frames(h, s);
    REQUIRE(s.shown.contains("C"));
    CHECK(s.docked["C"]);
    CHECK(s.shown["C"].min.x > 500.0f);
    REQUIRE(s.shown.contains("A"));
    CHECK(s.shown["A"].max.x < 520.0f);
}

TEST_CASE("dragging onto the centre target adds a tab") {
    Harness h;
    DockScene s;
    s.windows = {"A", "C"};
    frames(h, s, 1);
    h.ctx->dockWindow("A", s.dock);
    frames(h, s);
    const Vec2 nodeCentre = Rect{{0, 0}, {1024, 768}}.center();
    drag(h, s, {s.floating.min.x + 60, s.floating.min.y + 10}, nodeCentre);
    frames(h, s);
    CHECK(s.docked["C"]);
    CHECK(s.shown["C"].max.x == doctest::Approx(1024.0f)); // fills the node, A is a hidden tab
    CHECK_FALSE(s.shown.contains("A"));
}

TEST_CASE("WindowNoDocking windows never dock") {
    Harness h;
    DockScene s;
    s.windows = {"A", "C"};
    s.flags["C"] = WindowNoDocking;
    frames(h, s, 1);
    h.ctx->dockWindow("A", s.dock);
    frames(h, s);
    const Vec2 nodeCentre = Rect{{0, 0}, {1024, 768}}.center();
    drag(h, s, {s.floating.min.x + 60, s.floating.min.y + 10}, nodeCentre);
    frames(h, s);
    REQUIRE(s.shown.contains("C"));
    CHECK_FALSE(s.docked["C"]);
    CHECK(s.shown.contains("A"));
}

TEST_CASE("dragging a tab out of its tab bar floats the window") {
    Harness h;
    DockScene s;
    frames(h, s, 1);
    h.ctx->dockWindow("A", s.dock);
    h.ctx->dockWindow("B", s.dock);
    frames(h, s);
    REQUIRE(s.shown.contains("B"));
    // B's tab is the second one; find it right of A's.
    const float tabY = titleH(h) * 0.5f + 2;
    const float bX = 12 + h.font->measure("A") + 2 * 8.0f + 8; // A's width (text + padding) + spacing
    drag(h, s, {bX, tabY}, {bX + 40, tabY + 200});
    frames(h, s);
    REQUIRE(s.shown.contains("B"));
    CHECK_FALSE(s.docked["B"]);
    REQUIRE(s.shown.contains("A")); // the remaining tab takes over
    CHECK(s.docked["A"]);
}

TEST_CASE("the close button of a tab clears the window's open flag") {
    Harness h;
    DockScene s;
    bool openA = true;
    s.open["A"] = &openA;
    frames(h, s, 1);
    h.ctx->dockWindow("B", s.dock);
    h.ctx->dockWindow("A", s.dock); // selected, so its close button shows
    frames(h, s);
    REQUIRE(s.shown.contains("A"));
    // A is the second tab: B's tab, then A's; its close button sits at the right end of A's tab.
    const float pad = 8.0f, spacing = 2.0f;
    const float aX = spacing + h.font->measure("B") + pad * 2 + spacing;
    const float aW = h.font->measure("A") + pad * 2 + h.font->lineHeight();
    const Vec2 close{aX + aW - pad * 0.5f - h.font->lineHeight() * 0.5f, 3.0f + (titleH(h) - 3.0f) * 0.5f};
    h.moveTo(close);
    frames(h, s, 1);
    h.press();
    frames(h, s, 1);
    h.release();
    frames(h, s, 2);
    CHECK_FALSE(openA);
    CHECK(s.shown.contains("B"));
}

TEST_CASE("a docked window that is not submitted gives its space to the others") {
    Harness h;
    DockScene s;
    frames(h, s, 1);
    const auto [left, rest] = h.ctx->dockSplit(s.dock, DockSide::Left, 0.3f);
    h.ctx->dockWindow("A", left);
    h.ctx->dockWindow("B", rest);
    frames(h, s);
    CHECK(s.shown["B"].min.x > 200.0f);
    s.windows = {"B"};
    frames(h, s);
    CHECK(s.shown["B"].min.x == doctest::Approx(0.0f));
    s.windows = {"A", "B"}; // comes back to its old place
    frames(h, s);
    REQUIRE(s.shown.contains("A"));
    CHECK(s.shown["A"].max.x < 400.0f);
    CHECK(s.shown["B"].min.x > 200.0f);
}

TEST_CASE("docked windows are hidden while their dock space is not submitted") {
    Harness h;
    DockScene s;
    frames(h, s, 1);
    h.ctx->dockWindow("A", s.dock);
    frames(h, s);
    CHECK(s.shown.contains("A"));
    s.submitSpace = false;
    frames(h, s);
    CHECK_FALSE(s.shown.contains("A"));
    CHECK(s.shown.contains("B")); // floating windows are unaffected
}

TEST_CASE("the splitter between nodes resizes them") {
    Harness h;
    DockScene s;
    frames(h, s, 1);
    const auto [left, rest] = h.ctx->dockSplit(s.dock, DockSide::Left, 0.25f);
    h.ctx->dockWindow("A", left);
    h.ctx->dockWindow("B", rest);
    frames(h, s);
    const float before = s.shown["A"].max.x;
    drag(h, s, {before + 2, 400}, {before + 102, 400});
    frames(h, s);
    CHECK(s.shown["A"].max.x == doctest::Approx(before + 100).epsilon(0.02));
    CHECK(s.shown["B"].min.x == doctest::Approx(s.shown["A"].max.x + 4));
}

TEST_CASE("dock layouts save and load") {
    std::string saved;
    std::map<std::string, Rect> before;
    {
        Harness h;
        DockScene s;
        s.windows = {"A", "B", "C"};
        frames(h, s, 1);
        const auto [left, rest] = h.ctx->dockSplit(s.dock, DockSide::Left, 0.3f);
        const auto [bottom, top] = h.ctx->dockSplit(rest, DockSide::Bottom, 0.4f);
        h.ctx->dockWindow("A", left);
        h.ctx->dockWindow("B", top);
        h.ctx->dockWindow("C", bottom);
        frames(h, s);
        before = s.shown;
        saved = h.ctx->saveDockLayout();
    }
    CHECK(saved.starts_with("loom-dock 1\n"));
    Harness h;
    DockScene s;
    s.windows = {"A", "B", "C"};
    REQUIRE(h.ctx->loadDockLayout(saved));
    frames(h, s, 1);
    REQUIRE(s.shown.size() == 3);
    for (const auto& [name, rect] : before) {
        CHECK(s.shown[name].min.x == doctest::Approx(rect.min.x));
        CHECK(s.shown[name].min.y == doctest::Approx(rect.min.y));
        CHECK(s.shown[name].max.x == doctest::Approx(rect.max.x));
        CHECK(s.shown[name].max.y == doctest::Approx(rect.max.y));
    }
    CHECK(h.ctx->saveDockLayout() == saved);
}

TEST_CASE("loading a malformed layout changes nothing") {
    Harness h;
    DockScene s;
    frames(h, s, 1);
    h.ctx->dockWindow("A", s.dock);
    frames(h, s);
    const std::string good = h.ctx->saveDockLayout();
    CHECK_FALSE(h.ctx->loadDockLayout(""));
    CHECK_FALSE(h.ctx->loadDockLayout("hello"));
    CHECK_FALSE(h.ctx->loadDockLayout("loom-dock 1\nnode 1 0 0 - 0.5 0\n"));          // node outside a space
    CHECK_FALSE(h.ctx->loadDockLayout("loom-dock 1\nspace a\nnode a 0 0 h 0.5 0\nnode b a 0 - 0.5 0\n")); // one child
    CHECK_FALSE(h.ctx->loadDockLayout("loom-dock 1\nspace a\nnode a 0 0 - 1.5 0\n")); // bad ratio
    CHECK(h.ctx->saveDockLayout() == good);
    frames(h, s);
    CHECK(s.docked["A"]);
}

TEST_CASE("dockSpace inside a window and unknown nodes are reported") {
    Harness h;
    std::vector<std::string> errors;
    h.ctx->setErrorHandler([&](std::string_view e) { errors.emplace_back(e); });
    h.windowFrame([](Context& c) { CHECK(c.dockSpace("inner", Rect::xywh(0, 0, 100, 100)) == 0); });
    REQUIRE(errors.size() == 1);
    CHECK(errors[0].find("dockSpace()") != std::string::npos);
    CHECK(h.ctx->dockSplit(12345, DockSide::Left).side == 0);
    h.ctx->dockWindow("X", 12345);
    CHECK(errors.size() == 3);
}

TEST_CASE("undockWindow floats a window at its last floating rectangle") {
    Harness h;
    DockScene s;
    frames(h, s, 1);
    h.ctx->dockWindow("A", s.dock);
    frames(h, s);
    CHECK(s.docked["A"]);
    h.ctx->undockWindow("A");
    frames(h, s);
    REQUIRE(s.shown.contains("A"));
    CHECK_FALSE(s.docked["A"]);
    CHECK(s.shown["A"].min.x == doctest::Approx(s.floating.min.x));
    CHECK(h.ctx->isDockSpaceEmpty(s.dock));
}
