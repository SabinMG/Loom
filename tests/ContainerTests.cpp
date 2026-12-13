// Phase 2 containers: ListClipper, tables, modals, vector fields.

#include <array>
#include <string>
#include <vector>

#include "Harness.hpp"

using namespace loom;


// ---- ListClipper --------------------------------------------------------------------------------

TEST_CASE("ListClipper submits only visible items and keeps the full height") {
    Harness h;
    int submitted = 0;
    float before = 0.0f, after = 0.0f, pitch = 0.0f;
    auto body = [&](Context& c) {
        before = c.cursor().y;
        ListClipper clip(c, 1000);
        while (clip.step())
            for (int i = clip.displayStart(); i < clip.displayEnd(); ++i) {
                ++submitted;
                text(c, c.format("line {}", i));
            }
        pitch = clip.itemHeight();
        after = c.cursor().y;
    };
    h.windowFrame(body);
    CHECK(pitch > 0.0f);
    CHECK(submitted < 40);
    CHECK(after - before == doctest::Approx(pitch * 1000.0f));
}

TEST_CASE("ListClipper follows the scroll position") {
    Harness h;
    std::vector<int> shown;
    auto body = [&](Context& c) {
        shown.clear();
        ListClipper clip(c, 500, c.frameHeight() + c.px(c.style().itemSpacing.y));
        while (clip.step())
            for (int i = clip.displayStart(); i < clip.displayEnd(); ++i) {
                shown.push_back(i);
                text(c, "x");
            }
    };
    h.windowFrame(body);
    h.windowFrame(body); // content height known: the window can scroll now
    REQUIRE(!shown.empty());
    CHECK(shown.front() == 0);
    h.moveTo({200, 300});
    h.input.wheel = {0, -20};
    h.windowFrame(body);
    h.windowFrame(body);
    REQUIRE(!shown.empty());
    CHECK(shown.front() > 10);
    // Contiguous range.
    for (std::size_t i = 1; i < shown.size(); ++i) CHECK(shown[i] == shown[i - 1] + 1);
}

// ---- Tables -------------------------------------------------------------------------------------

TEST_CASE("table cells flow across columns and rows grow to the tallest cell") {
    Harness h;
    const std::array<TableColumn, 3> cols{{{"Name"}, {"Size"}, {"Kind"}}};
    Rect a, b, tall, nextRow;
    h.windowFrame([&](Context& c) {
        REQUIRE(beginTable(c, "t", cols));
        tableNextColumn(c);
        button(c, "A");
        a = c.lastItemRect();
        tableNextColumn(c);
        button(c, "B");
        b = c.lastItemRect();
        tableNextColumn(c);
        button(c, "C1");
        button(c, "C2"); // two widgets: this row is taller
        tall = c.lastItemRect();
        tableNextColumn(c); // wraps to the next row
        button(c, "A2");
        nextRow = c.lastItemRect();
        endTable(c);
    });
    CHECK(b.min.x > a.max.x);
    CHECK(a.min.y == b.min.y);
    CHECK(tall.min.y > a.max.y);
    CHECK(nextRow.min.x == a.min.x);
    CHECK(nextRow.min.y > tall.max.y);
}

TEST_CASE("clicking a sortable header sets and flips the sort") {
    Harness h;
    const std::array<TableColumn, 2> cols{{{"Name"}, {"Size"}}};
    TableSort sort;
    Rect headerRect;
    auto body = [&](Context& c) {
        if (beginTable(c, "t", cols, {.flags = TableSortable})) {
            sort = tableSort(c);
            tableNextColumn(c);
            text(c, "row");
            endTable(c);
        }
    };
    h.windowFrame(body);
    CHECK(sort.column == -1);
    // The header starts at the table's top-left; column 1 starts halfway.
    h.windowFrame([&](Context& c) { headerRect = Rect::xywh(c.cursor().x, c.cursor().y, 0, 0); body(c); });
    const Vec2 col1{headerRect.min.x + 300, headerRect.min.y + 8};
    h.moveTo(col1);
    h.press();
    h.release();
    h.windowFrame(body);
    CHECK(sort.column == 1);
    CHECK(sort.ascending);
    CHECK(sort.changed);
    h.windowFrame(body);
    CHECK_FALSE(sort.changed);
    h.press();
    h.release();
    h.windowFrame(body);
    CHECK(sort.column == 1);
    CHECK_FALSE(sort.ascending);
}

TEST_CASE("dragging a header border resizes the columns") {
    Harness h;
    const std::array<TableColumn, 2> cols{{{"Name"}, {"Size"}}};
    Rect second;
    Vec2 top;
    auto body = [&](Context& c) {
        top = c.cursor();
        if (beginTable(c, "t", cols)) {
            tableNextColumn(c);
            text(c, "a");
            tableNextColumn(c);
            button(c, "b");
            second = c.lastItemRect();
            endTable(c);
        }
    };
    h.windowFrame(body);
    const float border = second.min.x - 6.0f; // the cell padding is 6 px at scale 1
    h.moveTo({border, top.y + 8});
    h.press();
    h.windowFrame(body);
    h.moveTo({border - 60, top.y + 8});
    h.windowFrame(body);
    h.release();
    h.windowFrame(body);
    CHECK(second.min.x == doctest::Approx(border - 60 + 6).epsilon(0.01));
}

TEST_CASE("a scrolling table with a clipper submits a few rows of thousands") {
    Harness h;
    const std::array<TableColumn, 2> cols{{{"Index"}, {"Value"}}};
    int submitted = 0;
    h.windowFrame([&](Context& c) {
        if (beginTable(c, "big", cols, {.height = 200})) {
            ListClipper clip(c, 10000);
            while (clip.step())
                for (int i = clip.displayStart(); i < clip.displayEnd(); ++i) {
                    ++submitted;
                    tableNextColumn(c);
                    text(c, c.format("{}", i));
                    tableNextColumn(c);
                    text(c, "value");
                }
            endTable(c);
        }
    });
    CHECK(submitted > 3);
    CHECK(submitted < 20);
}

TEST_CASE("table calls outside a table are reported") {
    Harness h;
    std::vector<std::string> errors;
    h.ctx->setErrorHandler([&](std::string_view m) { errors.emplace_back(m); });
    h.windowFrame([](Context& c) {
        tableNextColumn(c);
        endTable(c);
    });
    CHECK(errors.size() == 2);
}

// ---- Modals -------------------------------------------------------------------------------------

TEST_CASE("a modal blocks the UI behind it until closed") {
    Harness h;
    const Id modal = 0x1234;
    int behind = 0, ok = 0;
    Rect behindRect, okRect;
    bool open = false;
    auto body = [&](Context& c) {
        c.setNextWindowRect(Rect::xywh(0, 0, 300, 200));
        if (c.beginWindow("Main")) {
            if (button(c, "Behind")) ++behind;
            behindRect = c.lastItemRect();
            c.endWindow();
        }
        open = c.beginModal(modal, "Dialog");
        if (open) {
            if (button(c, "OK")) {
                ++ok;
                c.closeCurrentPopup();
            }
            okRect = c.lastItemRect();
            c.endModal();
        }
    };
    h.frame(body);
    h.frame([&](Context& c) { c.openPopup(modal); body(c); });
    h.frame(body);
    CHECK(open);
    h.moveTo(behindRect.center());
    h.press();
    h.release();
    h.frame(body);
    CHECK(behind == 0);
    CHECK(h.ctx->isPopupOpen(modal)); // clicking outside does not close a modal
    CHECK(h.ctx->output().wantMouse);
    h.moveTo(okRect.center());
    h.press();
    h.release();
    h.frame(body);
    CHECK(ok == 1);
    h.frame(body);
    CHECK_FALSE(open);
    h.moveTo(behindRect.center());
    h.press();
    h.release();
    h.frame(body);
    CHECK(behind == 1);
}

TEST_CASE("Escape closes a modal unless closeOnEscape is off") {
    Harness h;
    const Id a = 1, b = 2;
    bool openA = false, openB = false;
    auto bodyA = [&](Context& c) {
        openA = c.beginModal(a, "A");
        if (openA) {
            text(c, "a");
            c.endModal();
        }
    };
    h.frame([&](Context& c) { c.openPopup(a); bodyA(c); });
    h.frame(bodyA);
    CHECK(openA);
    h.key(Key::Escape);
    h.frame(bodyA);
    CHECK_FALSE(openA);

    auto bodyB = [&](Context& c) {
        openB = c.beginModal(b, "B", {.closeOnEscape = false});
        if (openB) {
            text(c, "b");
            c.endModal();
        }
    };
    h.frame([&](Context& c) { c.openPopup(b); bodyB(c); });
    h.key(Key::Escape);
    h.frame(bodyB);
    CHECK(openB);
}

TEST_CASE("a modal's open flag closes it") {
    Harness h;
    bool open = true, shown = false;
    auto body = [&](Context& c) {
        shown = c.beginModal(7, "Settings", {.open = &open});
        if (shown) c.endModal();
    };
    h.frame([&](Context& c) { c.openPopup(7); body(c); });
    CHECK(shown);
    open = false;
    h.frame(body);
    CHECK_FALSE(shown);
    CHECK_FALSE(h.ctx->isPopupOpen(7));
}

// ---- Vector fields ------------------------------------------------------------------------------

TEST_CASE("dragFloat3 edits one component and reports the finished drag") {
    Harness h;
    float v[3] = {1, 2, 3};
    Rect whole;
    bool afterEdit = false;
    auto body = [&](Context& c) {
        dragFloat3(c, "Position", v, {.speed = 1.0f});
        whole = c.lastItemRect();
        afterEdit = c.isItemDeactivatedAfterEdit();
    };
    h.windowFrame(body);
    const float third = whole.width() / 3.0f;
    const Vec2 y{whole.min.x + third * 1.5f, whole.center().y}; // middle field
    h.moveTo(y);
    h.press();
    h.windowFrame(body);
    h.moveTo(y + Vec2{10, 0});
    h.windowFrame(body);
    CHECK(v[0] == 1.0f);
    CHECK(v[1] == doctest::Approx(12.0f));
    CHECK(v[2] == 3.0f);
    CHECK_FALSE(afterEdit);
    h.release();
    h.windowFrame(body);
    CHECK(afterEdit);
}

TEST_CASE("dragInt2 keeps whole numbers") {
    Harness h;
    int v[2] = {0, 0};
    Rect whole;
    auto body = [&](Context& c) {
        dragInt2(c, "Size", v, {.speed = 0.5f, .min = 0, .max = 3});
        whole = c.lastItemRect();
    };
    h.windowFrame(body);
    const Vec2 p{whole.min.x + whole.width() * 0.25f, whole.center().y};
    h.moveTo(p);
    h.press();
    h.windowFrame(body);
    h.moveTo(p + Vec2{100, 0});
    h.windowFrame(body);
    h.release();
    h.windowFrame(body);
    CHECK(v[0] == 3);
    CHECK(v[1] == 0);
}

TEST_CASE("scroll regions survive being squeezed below the minimum scrollbar thumb") {
    Harness h;
    for (float height : {200.0f, 40.0f, 20.0f, 12.0f, 6.0f, 1.0f}) {
        h.windowFrame([&](Context& c) {
            if (beginChild(c, "list", height)) {
                for (int i = 0; i < 50; ++i) text(c, c.format("line {}", i));
                endChild(c);
            }
        });
    }
    CHECK(true); // reaching here without an assertion is the test
}

TEST_CASE("drag fields accept min greater than max") {
    Harness h;
    float v = 5.0f;
    auto body = [&](Context& c) { (void)dragFloat(c, "v", v, {.min = 10.0f, .max = 0.0f}); };
    h.windowFrame(body);
    h.key(Key::Tab); // focus ring onto the field
    h.windowFrame(body);
    h.windowFrame(body);
    h.key(Key::Right); // steps through the clamp
    h.windowFrame(body);
    CHECK(v > 5.0f);
    CHECK(v <= 10.0f);
}
