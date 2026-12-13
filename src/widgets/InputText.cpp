// Text input: single-line and multi-line editors.

#include "loom/widgets/InputText.hpp"

#include <cctype>

#include "WidgetsInternal.hpp"

namespace loom {

using namespace detail;

namespace {

bool isWordChar(char c) {
    const auto u = static_cast<unsigned char>(c);
    return u >= 0x80 || std::isalnum(u) || c == '_';
}

std::size_t wordLeft(std::string_view s, std::size_t i) {
    while (i > 0 && !isWordChar(s[i - 1])) --i;
    while (i > 0 && isWordChar(s[i - 1])) --i;
    return i;
}

std::size_t wordRight(std::string_view s, std::size_t i) {
    while (i < s.size() && !isWordChar(s[i])) ++i;
    while (i < s.size() && isWordChar(s[i])) ++i;
    return i;
}

} // namespace

// ---- Text input --------------------------------------------------------------------------------------

namespace {
struct TextEditState {
    std::string buffer;
    std::string original;
    std::size_t caret = 0;
    std::size_t anchor = 0;
    float scrollX = 0.0f;
    float scrollY = 0.0f;     ///< multi-line only
    float preferredX = -1.0f; ///< multi-line: column kept while moving up/down (-1 = from caret)
    double blinkStart = 0.0;
};

constexpr std::string_view kBullet = "\xE2\x80\xA2"; // •

/// Text as displayed (bullets for passwords). Byte offsets map 1:1 unless masked.
std::string_view displayed(Context& ctx, const std::string& s, bool password) {
    if (!password) return s;
    const std::size_t n = utf8::length(s);
    char* out = ctx.frameAlloc(n * kBullet.size());
    for (std::size_t i = 0; i < n; ++i) std::copy(kBullet.begin(), kBullet.end(), out + i * kBullet.size());
    return {out, n * kBullet.size()};
}

std::size_t toDisplayOffset(const std::string& s, std::size_t byte, bool password) {
    return password ? utf8::length(std::string_view(s).substr(0, byte)) * kBullet.size() : byte;
}

std::size_t fromDisplayOffset(const std::string& s, std::size_t displayByte, bool password) {
    if (!password) return displayByte;
    std::size_t n = displayByte / kBullet.size(), i = 0;
    while (n-- > 0 && i < s.size()) i = utf8::next(s, i);
    return i;
}
} // namespace

bool inputText(Context& ctx, std::string_view label, std::string& value, const InputTextOptions& opt) {
    const Labeled l = labeled(ctx, label);
    const Style& st = ctx.style();
    const Rect frame = l.control;
    const Id id = ctx.makeId(label);
    WidgetScratch& sc = scratch(ctx);
    sc.lastInput = id;
    TextEditState& ts = ctx.state<TextEditState>(id);
    const Interaction in = ctx.interact(id, frame);
    if (in.hovered || in.held) ctx.setCursor(Cursor::TextInput);

    Font& font = ctx.font();
    const Rect inner = frame.expand(-pad(ctx), 0.0f);
    const Input& input = ctx.input();
    bool focused = ctx.focusId() == id;
    bool changed = false;

    auto hit = [&]() {
        const std::string_view disp = displayed(ctx, ts.buffer, opt.password);
        const std::size_t off = font.hitTest(disp, input.mousePos.x - inner.min.x + ts.scrollX);
        return fromDisplayOffset(ts.buffer, off, opt.password);
    };

    if ((in.navEntered || in.navActivated) && !focused) { // reached with Tab, or Enter on it
        ctx.setFocus(id);
        focused = true;
        ts.buffer = value;
        ts.original = value;
        ts.scrollX = 0.0f;
        ts.anchor = 0;
        ts.caret = ts.buffer.size();
        ts.blinkStart = ctx.time();
    }
    if (in.pressed) {
        if (!focused) {
            ctx.setFocus(id);
            focused = true;
            ts.buffer = value;
            ts.original = value;
            ts.scrollX = 0.0f;
        }
        ts.caret = hit();
        if (!input.mods.shift) ts.anchor = ts.caret;
        if (in.doubleClicked) {
            ts.anchor = 0;
            ts.caret = ts.buffer.size();
        }
        ts.blinkStart = ctx.time();
    } else if (in.held && focused) {
        ts.caret = hit();
    }

    // A press anywhere else ends editing (keeps the edit).
    if (focused && !in.pressed) {
        bool pressedElsewhere = false;
        for (const MouseButtonEvent& e : input.mouseEvents) pressedElsewhere |= e.down;
        if (pressedElsewhere) {
            ctx.setFocus(0);
            focused = false;
        }
    }

    if (focused) {
        std::string& b = ts.buffer;
        auto hasSel = [&] { return ts.caret != ts.anchor; };
        auto selRange = [&] { return std::pair{std::min(ts.caret, ts.anchor), std::max(ts.caret, ts.anchor)}; };
        auto eraseSel = [&] {
            const auto [a, z] = selRange();
            b.erase(a, z - a);
            ts.caret = ts.anchor = a;
        };
        auto insert = [&](std::string_view t) {
            if (hasSel()) eraseSel();
            if (opt.maxLength > 0) {
                const std::size_t room = opt.maxLength > b.size() ? opt.maxLength - b.size() : 0;
                if (t.size() > room) { // cut on a code point boundary
                    std::size_t cut = room;
                    while (cut > 0 && utf8::isContinuation(t[cut])) --cut;
                    t = t.substr(0, cut);
                }
            }
            b.insert(ts.caret, t);
            ts.caret += t.size();
            ts.anchor = ts.caret;
        };
        auto move = [&](std::size_t to) {
            ts.caret = to;
            if (!input.mods.shift) ts.anchor = to;
        };

        // Keys before text: Input keeps them in separate lists, and "select all, then type"
        // within one frame should replace the selection.
        bool submit = false, cancel = false;
        const bool word = input.mods.ctrl || input.mods.alt;
        for (const KeyEvent& k : input.keys) {
            switch (k.key) {
            case Key::Left:
                if (hasSel() && !input.mods.shift) move(selRange().first);
                else move(word ? wordLeft(b, ts.caret) : utf8::prev(b, ts.caret));
                break;
            case Key::Right:
                if (hasSel() && !input.mods.shift) move(selRange().second);
                else move(word ? wordRight(b, ts.caret) : utf8::next(b, ts.caret));
                break;
            case Key::Home: move(0); break;
            case Key::End: move(b.size()); break;
            case Key::Backspace:
                if (hasSel()) eraseSel();
                else if (ts.caret > 0) {
                    const std::size_t from = word ? wordLeft(b, ts.caret) : utf8::prev(b, ts.caret);
                    b.erase(from, ts.caret - from);
                    ts.caret = ts.anchor = from;
                }
                break;
            case Key::Delete:
                if (hasSel()) eraseSel();
                else if (ts.caret < b.size()) {
                    const std::size_t to = word ? wordRight(b, ts.caret) : utf8::next(b, ts.caret);
                    b.erase(ts.caret, to - ts.caret);
                }
                break;
            case Key::Enter: submit = true; break;
            case Key::Escape: cancel = true; break;
            case Key::A:
                if (input.mods.shortcut) { ts.anchor = 0; ts.caret = b.size(); }
                break;
            case Key::C:
            case Key::X:
                if (input.mods.shortcut && hasSel() && !opt.password) {
                    const auto [a, z] = selRange();
                    ctx.setClipboardText(std::string_view(b).substr(a, z - a));
                    if (k.key == Key::X) eraseSel();
                }
                break;
            case Key::V:
                if (input.mods.shortcut) {
                    std::string clip = ctx.clipboardText();
                    std::erase_if(clip, [](char ch) { return ch == '\n' || ch == '\r'; });
                    insert(clip);
                }
                break;
            default: break;
            }
            ts.blinkStart = ctx.time();
        }
        if (!input.text.empty() && !submit && !cancel) {
            std::string filtered;
            for (char ch : input.text)
                if (static_cast<unsigned char>(ch) >= 0x20 && ch != 0x7F) filtered += ch;
            if (!filtered.empty()) insert(filtered);
            ts.blinkStart = ctx.time();
        }
        if (cancel) {
            b = ts.original;
            ctx.setFocus(0);
            focused = false;
        } else if (submit) {
            ctx.setFocus(0);
            focused = false;
            sc.submittedId = id;
            sc.submittedFrame = ctx.frameIndex();
        }
        ts.caret = std::min(ts.caret, b.size());
        ts.anchor = std::min(ts.anchor, b.size());
        if (b != value) {
            value = b;
            changed = true;
        }
    }
    ctx.setLastItem(id, frame, in.hovered);

    // --- Draw ---
    DrawList& list = ctx.drawList();
    const float rounding = ctx.px(st.rounding);
    list.rectFilled(frame, in.hovered && !focused ? st.frameHover : st.frame, rounding);
    list.rect(frame, focused ? st.accent : st.border, rounding, ctx.px(1.0f));
    const std::string& shownSrc = focused ? ts.buffer : value;
    const std::string_view disp = displayed(ctx, shownSrc, opt.password);
    const float textY = std::floor(frame.center().y - font.lineHeight() * 0.5f);

    if (focused) {
        const float caretX = font.measure(disp.substr(0, toDisplayOffset(ts.buffer, ts.caret, opt.password)));
        if (caretX - ts.scrollX > inner.width() - 1.0f) ts.scrollX = caretX - inner.width() + 1.0f;
        if (caretX - ts.scrollX < 0.0f) ts.scrollX = caretX;
        ts.scrollX = std::max(0.0f, ts.scrollX);
    } else {
        ts.scrollX = 0.0f;
    }
    list.pushClip(inner.expand(1.0f, 0.0f));
    const float x0 = inner.min.x - ts.scrollX;
    if (focused && ts.caret != ts.anchor) {
        const std::size_t a = toDisplayOffset(ts.buffer, std::min(ts.caret, ts.anchor), opt.password);
        const std::size_t z = toDisplayOffset(ts.buffer, std::max(ts.caret, ts.anchor), opt.password);
        const float sa = font.measure(disp.substr(0, a)), sz = font.measure(disp.substr(0, z));
        list.rectFilled({{x0 + sa, textY}, {x0 + sz, textY + font.lineHeight()}}, st.selection);
    }
    if (disp.empty() && !opt.hint.empty()) list.text(font, {inner.min.x, textY}, st.textDim, opt.hint);
    else list.text(font, {x0, textY}, st.text, disp);
    if (focused) {
        const float cx = std::round(x0 + font.measure(disp.substr(0, toDisplayOffset(ts.buffer, ts.caret, opt.password))));
        const Rect caret{{cx, textY}, {cx + std::max(1.0f, ctx.px(1.0f)), textY + font.lineHeight()}};
        if (std::fmod(ctx.time() - ts.blinkStart, 1.0) < 0.6) list.rectFilled(caret, st.text);
        ctx.requestTextInput(caret);
    }
    list.popClip();
    return edited(ctx, id, changed);
}

bool inputTextSubmitted(Context& ctx) {
    const WidgetScratch& sc = scratch(ctx);
    return sc.submittedId != 0 && sc.submittedId == sc.lastInput && sc.submittedFrame == ctx.frameIndex();
}

// ---- Multi-line text input -----------------------------------------------------------------------

namespace {
std::size_t lineStart(std::string_view s, std::size_t i) {
    const std::size_t p = i == 0 ? std::string_view::npos : s.rfind('\n', i - 1);
    return p == std::string_view::npos ? 0 : p + 1;
}
std::size_t lineEnd(std::string_view s, std::size_t i) {
    const std::size_t p = s.find('\n', i);
    return p == std::string_view::npos ? s.size() : p;
}
std::size_t lineIndex(std::string_view s, std::size_t i) {
    return static_cast<std::size_t>(std::count(s.begin(), s.begin() + static_cast<std::ptrdiff_t>(i), '\n'));
}
/// Byte offset where line `line` starts (clamped to the last line).
std::size_t lineOffset(std::string_view s, std::size_t line) {
    std::size_t off = 0;
    while (line-- > 0) {
        const std::size_t p = s.find('\n', off);
        if (p == std::string_view::npos) break;
        off = p + 1;
    }
    return off;
}
/// The offset on `line` closest to x (pixels from the text's left edge).
std::size_t offsetAt(Font& font, std::string_view s, std::size_t line, float x) {
    const std::size_t a = lineOffset(s, line);
    const std::size_t z = lineEnd(s, a);
    return a + font.hitTest(s.substr(a, z - a), x);
}
} // namespace

bool inputTextMultiline(Context& ctx, std::string_view label, std::string& value, const InputTextMultilineOptions& opt) {
    Font& font = ctx.font();
    const float lineH = font.lineHeight();
    const float height = opt.height > 0.0f ? ctx.px(opt.height) : lineH * 6.0f + ctx.px(8.0f);
    const Labeled l = labeled(ctx, label, height, true);
    const Style& st = ctx.style();
    const Rect frame = l.control;
    const Id id = ctx.makeId(label);
    scratch(ctx).lastInput = id;
    TextEditState& ts = ctx.state<TextEditState>(id);
    const Interaction in = ctx.interact(id, frame);
    if (in.hovered || in.held) ctx.setCursor(Cursor::TextInput);

    const Rect inner = frame.expand(-pad(ctx), -ctx.px(4.0f));
    const Input& input = ctx.input();
    bool focused = ctx.focusId() == id;
    bool changed = false;
    const std::string& src = focused ? ts.buffer : value;

    // Wheel: vertical, or sideways with Shift.
    const Vec2 wheel = ctx.takeMouseWheel(frame);
    if (input.mods.shift) ts.scrollX -= (wheel.y + wheel.x) * lineH * 3.0f;
    else {
        ts.scrollY -= wheel.y * lineH * 3.0f;
        ts.scrollX -= wheel.x * lineH * 3.0f;
    }

    auto hit = [&]() {
        const float y = input.mousePos.y - inner.min.y + ts.scrollY;
        const auto line = static_cast<std::size_t>(std::max(0.0f, std::floor(y / lineH)));
        return offsetAt(font, ts.buffer, line, input.mousePos.x - inner.min.x + ts.scrollX);
    };

    if ((in.navEntered || in.navActivated) && !focused) {
        ctx.setFocus(id);
        focused = true;
        ts.buffer = value;
        ts.original = value;
        ts.anchor = 0;
        ts.caret = ts.buffer.size();
        ts.blinkStart = ctx.time();
    }
    if (in.pressed) {
        if (!focused) {
            ctx.setFocus(id);
            focused = true;
            ts.buffer = value;
            ts.original = value;
        }
        ts.caret = hit();
        if (!input.mods.shift) ts.anchor = ts.caret;
        if (in.doubleClicked) { // select the word
            ts.anchor = wordLeft(ts.buffer, ts.caret);
            ts.caret = wordRight(ts.buffer, ts.caret);
        }
        ts.preferredX = -1.0f;
        ts.blinkStart = ctx.time();
    } else if (in.held && focused) {
        ts.caret = hit();
    }

    if (focused && !in.pressed) {
        bool pressedElsewhere = false;
        for (const MouseButtonEvent& e : input.mouseEvents) pressedElsewhere |= e.down;
        if (pressedElsewhere) {
            ctx.setFocus(0);
            focused = false;
        }
    }

    const std::size_t visibleLines = std::max<std::size_t>(1, static_cast<std::size_t>(inner.height() / lineH));
    if (focused) {
        std::string& b = ts.buffer;
        auto hasSel = [&] { return ts.caret != ts.anchor; };
        auto selRange = [&] { return std::pair{std::min(ts.caret, ts.anchor), std::max(ts.caret, ts.anchor)}; };
        auto eraseSel = [&] {
            const auto [a, z] = selRange();
            b.erase(a, z - a);
            ts.caret = ts.anchor = a;
        };
        auto insert = [&](std::string_view t) {
            if (opt.readOnly) return;
            if (hasSel()) eraseSel();
            if (opt.maxLength > 0) {
                const std::size_t room = opt.maxLength > b.size() ? opt.maxLength - b.size() : 0;
                if (t.size() > room) {
                    std::size_t cut = room;
                    while (cut > 0 && utf8::isContinuation(t[cut])) --cut;
                    t = t.substr(0, cut);
                }
            }
            b.insert(ts.caret, t);
            ts.caret += t.size();
            ts.anchor = ts.caret;
        };
        auto move = [&](std::size_t to, bool keepColumn = false) {
            ts.caret = to;
            if (!input.mods.shift) ts.anchor = to;
            if (!keepColumn) ts.preferredX = -1.0f;
        };
        auto vertical = [&](long lines) {
            const std::size_t a = lineStart(b, ts.caret);
            if (ts.preferredX < 0.0f) ts.preferredX = font.measure(std::string_view(b).substr(a, ts.caret - a));
            const auto cur = static_cast<long>(lineIndex(b, ts.caret));
            const long last = static_cast<long>(lineIndex(b, b.size()));
            const long target = std::clamp(cur + lines, 0L, last);
            if (cur + lines < 0) move(0, true);
            else if (cur + lines > last) move(b.size(), true);
            else move(offsetAt(font, b, static_cast<std::size_t>(target), ts.preferredX), true);
        };

        bool leave = false;
        const bool word = input.mods.ctrl || input.mods.alt;
        for (const KeyEvent& k : input.keys) {
            switch (k.key) {
            case Key::Left:
                if (hasSel() && !input.mods.shift) move(selRange().first);
                else move(word ? wordLeft(b, ts.caret) : utf8::prev(b, ts.caret));
                break;
            case Key::Right:
                if (hasSel() && !input.mods.shift) move(selRange().second);
                else move(word ? wordRight(b, ts.caret) : utf8::next(b, ts.caret));
                break;
            case Key::Up: vertical(-1); break;
            case Key::Down: vertical(1); break;
            case Key::PageUp: vertical(-static_cast<long>(visibleLines)); break;
            case Key::PageDown: vertical(static_cast<long>(visibleLines)); break;
            case Key::Home: move(input.mods.ctrl ? 0 : lineStart(b, ts.caret)); break;
            case Key::End: move(input.mods.ctrl ? b.size() : lineEnd(b, ts.caret)); break;
            case Key::Backspace:
                if (opt.readOnly) break;
                if (hasSel()) eraseSel();
                else if (ts.caret > 0) {
                    const std::size_t from = word ? wordLeft(b, ts.caret) : utf8::prev(b, ts.caret);
                    b.erase(from, ts.caret - from);
                    ts.caret = ts.anchor = from;
                }
                ts.preferredX = -1.0f;
                break;
            case Key::Delete:
                if (opt.readOnly) break;
                if (hasSel()) eraseSel();
                else if (ts.caret < b.size()) {
                    const std::size_t to = word ? wordRight(b, ts.caret) : utf8::next(b, ts.caret);
                    b.erase(ts.caret, to - ts.caret);
                }
                ts.preferredX = -1.0f;
                break;
            case Key::Enter: insert("\n"); ts.preferredX = -1.0f; break;
            case Key::Escape: leave = true; break;
            case Key::A:
                if (input.mods.shortcut) {
                    ts.anchor = 0;
                    ts.caret = b.size();
                }
                break;
            case Key::C:
            case Key::X:
                if (input.mods.shortcut && hasSel()) {
                    const auto [a, z] = selRange();
                    ctx.setClipboardText(std::string_view(b).substr(a, z - a));
                    if (k.key == Key::X && !opt.readOnly) eraseSel();
                }
                break;
            case Key::V:
                if (input.mods.shortcut) {
                    std::string clip = ctx.clipboardText();
                    std::erase(clip, '\r');
                    insert(clip);
                    ts.preferredX = -1.0f;
                }
                break;
            default: break;
            }
            ts.blinkStart = ctx.time();
        }
        if (!input.text.empty() && !leave) {
            std::string filtered;
            for (char ch : input.text)
                if (static_cast<unsigned char>(ch) >= 0x20 && ch != 0x7F) filtered += ch;
            if (!filtered.empty()) {
                insert(filtered);
                ts.preferredX = -1.0f;
            }
            ts.blinkStart = ctx.time();
        }
        if (leave) {
            ctx.setFocus(0);
            focused = false;
        }
        ts.caret = std::min(ts.caret, b.size());
        ts.anchor = std::min(ts.anchor, b.size());
        if (b != value) {
            value = b;
            changed = true;
        }
    }
    ctx.setLastItem(id, frame, in.hovered);

    // --- Scrolling ---
    const std::string_view text = focused ? std::string_view(ts.buffer) : std::string_view(src);
    const std::size_t lines = lineIndex(text, text.size()) + 1;
    const float contentH = static_cast<float>(lines) * lineH;
    if (focused) { // keep the caret in view
        const std::size_t a = lineStart(text, ts.caret);
        const float cy = static_cast<float>(lineIndex(text, ts.caret)) * lineH;
        const float cx = font.measure(text.substr(a, ts.caret - a));
        if (cy < ts.scrollY) ts.scrollY = cy;
        if (cy + lineH > ts.scrollY + inner.height()) ts.scrollY = cy + lineH - inner.height();
        if (cx < ts.scrollX) ts.scrollX = cx;
        if (cx > ts.scrollX + inner.width() - 1.0f) ts.scrollX = cx - inner.width() + 1.0f;
    }
    ts.scrollY = std::clamp(ts.scrollY, 0.0f, std::max(0.0f, contentH - inner.height()));
    ts.scrollX = std::max(0.0f, ts.scrollX);

    // --- Draw ---
    DrawList& list = ctx.drawList();
    const float rounding = ctx.px(st.rounding);
    list.rectFilled(frame, in.hovered && !focused ? st.frameHover : st.frame, rounding);
    list.rect(frame, focused ? st.accent : st.border, rounding, ctx.px(1.0f));
    list.pushClip(inner.expand(1.0f, 0.0f));
    const float x0 = inner.min.x - ts.scrollX;
    const auto first = static_cast<std::size_t>(ts.scrollY / lineH);
    const std::size_t selA = std::min(ts.caret, ts.anchor), selZ = std::max(ts.caret, ts.anchor);
    if (text.empty() && !opt.hint.empty()) list.text(font, {inner.min.x, inner.min.y}, st.textDim, opt.hint);
    std::size_t off = lineOffset(text, first);
    for (std::size_t line = first; line < lines && line <= first + visibleLines + 1; ++line) {
        const std::size_t end = lineEnd(text, off);
        const std::string_view row = text.substr(off, end - off);
        const float y = inner.min.y + static_cast<float>(line) * lineH - ts.scrollY;
        if (focused && selA != selZ && selA <= end && selZ >= off) { // selection on this line
            const std::size_t a = std::max(selA, off) - off, z = std::min(selZ, end) - off;
            float sx = x0 + font.measure(row.substr(0, a));
            float ex = x0 + font.measure(row.substr(0, z));
            if (selZ > end) ex += font.measure(" "); // the line break is selected too
            list.rectFilled({{sx, y}, {ex, y + lineH}}, st.selection);
        }
        list.text(font, {x0, y}, st.text, row);
        off = end + 1;
        if (end >= text.size()) break;
    }
    if (focused) {
        const std::size_t a = lineStart(text, ts.caret);
        const float cx = std::round(x0 + font.measure(text.substr(a, ts.caret - a)));
        const float cy = inner.min.y + static_cast<float>(lineIndex(text, ts.caret)) * lineH - ts.scrollY;
        const Rect caret{{cx, cy}, {cx + std::max(1.0f, ctx.px(1.0f)), cy + lineH}};
        if (!opt.readOnly && std::fmod(ctx.time() - ts.blinkStart, 1.0) < 0.6) list.rectFilled(caret, st.text);
        ctx.requestTextInput(caret);
    }
    list.popClip();
    if (contentH > inner.height()) { // scroll position indicator
        const float trackH = frame.height() - ctx.px(4.0f);
        const float thumbH = std::max(ctx.px(12.0f), trackH * inner.height() / contentH);
        const float t = ts.scrollY / std::max(1.0f, contentH - inner.height());
        const float y = frame.min.y + ctx.px(2.0f) + (trackH - thumbH) * t;
        list.rectFilled({{frame.max.x - ctx.px(5.0f), y}, {frame.max.x - ctx.px(2.0f), y + thumbH}}, st.scrollbar, ctx.px(1.5f));
    }
    return edited(ctx, id, changed);
}
} // namespace loom
