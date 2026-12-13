#include <doctest/doctest.h>

#include <cstring>

#include "Memory.hpp"
#include "loom/detail/Utf8.hpp"

using namespace loom;

TEST_CASE("utf8 decode, prev and next") {
    const std::string_view s = "aé€😀";
    std::size_t i = 0;
    CHECK(utf8::decode(s, i) == U'a');
    CHECK(utf8::decode(s, i) == U'é');
    CHECK(utf8::decode(s, i) == U'€');
    CHECK(utf8::decode(s, i) == U'\U0001F600');
    CHECK(i == s.size());
    CHECK(utf8::prev(s, s.size()) == s.size() - 4);
    CHECK(utf8::next(s, 1) == 3);
    CHECK(utf8::length(s) == 4);
    std::size_t j = 0;
    const std::string_view bad = "\xFF" "a";
    CHECK(utf8::decode(bad, j) == 0xFFFD);
    CHECK(j == 1);
    std::string out;
    utf8::append(out, U'€');
    CHECK(out == "€");
}

TEST_CASE("frame arena reuses its blocks") {
    detail::FrameArena arena(1024);
    char* a = arena.allocate(100);
    std::memset(a, 1, 100);
    char* b = arena.allocate(1000); // does not fit: second block
    CHECK(arena.blockCount() == 2);
    (void)arena.allocate(5000);     // oversized: dedicated block
    arena.reset();
    CHECK(arena.allocate(100) == a);
    (void)b;
    CHECK(arena.blockCount() == 2);
}
