#pragma once

#include <doctest/doctest.h>

#include <functional>
#include <memory>

#include "loom/loom.hpp"

/// A headless context driven by synthetic input. Each frame() runs beginFrame → body → endFrame.
struct Harness {
    loom::FontAtlas atlas;
    loom::Font* font = nullptr;
    std::unique_ptr<loom::Context> ctx;
    loom::Input input;
    loom::Vec2 display{1024, 768};
    double time = 0.0;

    Harness() {
        font = atlas.addFontFromFile(LOOM_TEST_FONT_DIR "/Inter-Regular.ttf", 15.0f);
        REQUIRE(font != nullptr);
        ctx = std::make_unique<loom::Context>(atlas, *font);
    }

    const loom::DrawData& frame(const std::function<void(loom::Context&)>& body) {
        time += 1.0 / 60.0;
        input.time = time;
        ctx->beginFrame(input, display);
        body(*ctx);
        const loom::DrawData& d = ctx->endFrame();
        input.clearFrameEvents();
        return d;
    }

    /// Runs `body` inside a window at a fixed rect (so widget positions are predictable).
    const loom::DrawData& windowFrame(const std::function<void(loom::Context&)>& body,
                                    loom::Rect rect = loom::Rect::xywh(0, 0, 400, 600)) {
        return frame([&](loom::Context& c) {
            c.setNextWindowRect(rect);
            if (c.beginWindow("Test", {.flags = loom::WindowNoTitleBar})) {
                body(c);
                c.endWindow();
            }
        });
    }

    void moveTo(loom::Vec2 p) { input.mousePos = p; }
    void press(loom::MouseButton b = loom::MouseButton::Left, int clicks = 1) { input.addMouseButton(b, true, clicks); }
    void release(loom::MouseButton b = loom::MouseButton::Left) { input.addMouseButton(b, false); }
    void key(loom::Key k) { input.addKey(k); }
    void type(std::string_view t) { input.addText(t); }
};
