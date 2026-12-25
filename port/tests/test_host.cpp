#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <limits>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

constexpr uint64_t k_wrap = 0x40000000;

bool pending(uint64_t target, uint64_t done)
{
    const uint64_t d = target - done;
    const uint64_t dist = (int64_t)d < 0 ? (uint64_t)0 - d : d;
    const bool wrap = dist > k_wrap;
    return wrap ? (int64_t)target < (int64_t)done : (int64_t)target > (int64_t)done;
}

bool lzf_decode(const uint8_t* d, size_t p, size_t outlen, size_t end, std::vector<uint8_t>& out)
{
    out.clear();
    while (out.size() < outlen) {
        if (p >= end) return false;
        const uint32_t c = d[p++];
        if (c < 32u) {
            const size_t n = c + 1u;
            if (p + n > end) return false;
            out.insert(out.end(), d + p, d + p + n);
            p += n;
        } else {
            size_t n = c >> 5;
            if (n == 7u) {
                if (p + 2u > end) return false;
                n += d[p++];
            } else if (p >= end) {
                return false;
            }
            const size_t back = ((size_t)(c & 31u) << 8) + d[p++] + 1u;
            if (back > out.size()) return false;
            const size_t ref = out.size() - back;
            for (size_t k = 0; k < n + 2u; k++) out.push_back(out[ref + k]);
        }
    }
    return out.size() == outlen && p == end;
}

struct TimerKey {
    uint32_t actor;
    uint32_t object;
    uint64_t name;
    bool operator==(const TimerKey& o) const { return actor == o.actor && object == o.object && name == o.name; }
};

struct TimerKeyHash {
    size_t operator()(const TimerKey& k) const {
        uint64_t h = (uint64_t)k.actor << 32 | k.object;
        h ^= k.name * 0x9E3779B97F4A7C15ull + 0x9E3779B97F4A7C15ull + (h << 6) + (h >> 2);
        return (size_t)h;
    }
};

} // namespace

int main()
{
    // Fence wrap-around comparison
    assert(pending(10, 5) == true);
    assert(pending(5, 10) == false);
    assert(pending(5, 5) == false);
    assert(pending(0xFFFFFFFFu, 1u) == false);
    assert(pending(1u, 0xFFFFFFFFu) == true);
    assert(pending(0x8000000000000000ull, 0ull) == true);

    // LZF decoder bounds and EOF edge cases
    std::vector<uint8_t> out;
    const uint8_t bad_lzf_n7[] = { 0x00, 0x41, 0xE0, 0x00 };
    const uint8_t bad_lzf_short[] = { 0x00, 0x41, 0x20 };
    assert(!lzf_decode(bad_lzf_n7, 0, 10, sizeof(bad_lzf_n7), out));
    assert(!lzf_decode(bad_lzf_short, 0, 10, sizeof(bad_lzf_short), out));

    const uint8_t good_lzf[] = { 0x01, 0x41, 0x42, 0x20, 0x01 };
    assert(lzf_decode(good_lzf, 0, 5, sizeof(good_lzf), out));
    assert(out.size() == 5 && std::memcmp(out.data(), "ABABA", 5) == 0);

    const uint8_t good_lzf_n7[] = { 0x00, 0x41, 0xE0, 0x00, 0x00 };
    assert(lzf_decode(good_lzf_n7, 0, 10, sizeof(good_lzf_n7), out));
    assert(out.size() == 10 && std::string(out.begin(), out.end()) == "AAAAAAAAAA");

    // 64-bit chunk block count calculation
    const uint32_t total = std::numeric_limits<uint32_t>::max();
    const uint32_t bs = 0x10000u;
    assert((size_t)(((uint64_t)total + bs - 1u) / bs) == 65536u);

    // Signed archive read bounds checks
    auto bad_range = [](int32_t pos, int32_t len, int32_t size) {
        return (len < 0 || pos < 0 || len > size - pos);
    };
    assert(!bad_range(10, 5, 15));
    assert(bad_range(10, 6, 15));
    assert(bad_range(std::numeric_limits<int32_t>::max(), 1, 100));
    assert(bad_range(10, -1, 100));
    assert(bad_range(-1, 5, 100));

    // Multiplication overflow guards
    assert((uint32_t)0x3FFFFFFFu * 4u == 0xFFFFFFFCu);
    assert((uint32_t)0x15555555u * 12u == 0xFFFFFFFCu);

    // Collision-free TimerKey map
    std::unordered_map<TimerKey, int, TimerKeyHash> timers;
    timers[{ 1, 10, 0x0000000100000001ull }] = 1;
    timers[{ 1, 10, 0x0000000100000002ull }] = 2;
    timers[{ 1, 20, 0x0000000100000001ull }] = 3;
    assert(timers.size() == 3);
    assert((timers[{ 1, 10, 0x0000000100000001ull }]) == 1);
    assert((timers[{ 1, 10, 0x0000000100000002ull }]) == 2);
    assert((timers[{ 1, 20, 0x0000000100000001ull }]) == 3);

    // FSR1 EASU lowerLimiterMultiplier NaN guard
    auto limiter = [](float eL, float minL) {
        const float x = eL / std::max(minL, 1e-5f);
        return std::min(std::max(x, 0.0f), 1.0f);
    };
    assert(std::isfinite(limiter(0.0f, 0.0f)));
    assert(limiter(0.0f, 0.0f) == 0.0f);
    assert(limiter(0.5f, 0.0f) == 1.0f);

    // Keybinding parser skipping malformed tokens
    int slots[3] = { 11, 22, 33 };
    const char* at = "bad,42,";
    for (int s = 0; s < 3; s++) {
        char* end = nullptr;
        const long v = std::strtol(at, &end, 10);
        if (end != at) slots[s] = (int)v;
        else end = const_cast<char*>(std::strchr(at, ','));
        if (!end || *end != ',') break;
        at = end + 1;
    }
    assert(slots[0] == 11 && slots[1] == 42 && slots[2] == 33);

    std::cout << "test_host: all checks passed\n";
    return 0;
}
