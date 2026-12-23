#include "program.h"

#include <algorithm>

bool Program::load(const GameData& d, const std::string& name) {
    mem_.clear();
    Bytes f;
    if (!d.load(name, f)) return false;
    auto u16 = [&](size_t o) { return u16at(f, o); };
    auto u32 = [&](size_t o) { return u32at(f, o); };

    // The DOS extender is bound in front of some of the programs, so the header is looked for: "LE", for a 386 or
    // later, with 4096 byte pages. `base` is the start of the executable it belongs to.
    size_t le = 0, base = 0;
    for (size_t o = 0; o + 0xb0 < f.size() && !le; o += 4)
        if (u32(o) == 0x454c && u16(o + 8) >= 2 && u16(o + 8) <= 3 && u32(o + 0x28) == 0x1000) le = o;
    if (!le) return false;
    for (size_t o = 0; o + 0x40 < le; o += 2)
        if (u16(o) == 0x5a4d && o + u32(o + 0x3c) == le) base = o;

    uint32_t pages = u32(le + 0x14), lastPage = u32(le + 0x2c), objects = u32(le + 0x44);
    size_t data = base + u32(le + 0x80), objectTable = le + u32(le + 0x40);
    size_t fixupPages = le + u32(le + 0x68), fixups = le + u32(le + 0x6c);
    if (pages > 0x400 || objects > 16) return false;
    struct Object {
        uint32_t size, base, first, count;
    };
    std::vector<Object> obj;
    for (uint32_t i = 0; i < objects; i++) {
        size_t o = objectTable + i * 24;
        Object x{u32(o), u32(o + 4), u32(o + 12), u32(o + 16)};
        if (x.base > 0x200000 || x.size > 0x200000 || x.first == 0 || x.count > pages) return false;
        obj.push_back(x);
        mem_.resize(std::max<size_t>(mem_.size(), x.base + std::max(x.size, x.count * 0x1000)));
    }
    for (const Object& o : obj)
        for (uint32_t k = 0; k < o.count; k++) {
            uint32_t page = o.first - 1 + k;
            size_t from = data + (size_t)page * 0x1000, n = page + 1 < pages ? 0x1000 : lastPage;
            if (n > 0x1000 || from + n > f.size()) return false;
            std::copy_n(f.begin() + (long)from, n, mem_.begin() + (long)(o.base + k * 0x1000));
        }
    // Pointers to other places in the program: the only fixups the tables need.
    for (const Object& o : obj)
        for (uint32_t k = 0; k < o.count; k++) {
            uint32_t page = o.first - 1 + k;
            size_t p = fixups + u32(fixupPages + page * 4);
            size_t end = std::min(fixups + u32(fixupPages + (page + 1) * 4), f.size());
            while (p + 7 <= end) {
                int source = f[p], flags = f[p + 1], offset = (int16_t)u16(p + 2);
                uint32_t object = f[p + 4];
                if (source & 0x20 || flags & 0x43) return false;  // kinds these programs do not have
                p += 5;
                if ((source & 15) == 2) continue;
                uint32_t target = flags & 0x10 ? u32(p) : u16(p);
                p += flags & 0x10 ? 4 : 2;
                if ((source & 15) != 7 || object == 0 || object > obj.size()) continue;
                uint32_t value = obj[object - 1].base + target;
                size_t to = o.base + k * 0x1000 + (size_t)(ptrdiff_t)offset;
                for (size_t i = 0; i < 4 && to + i < mem_.size(); i++) mem_[to + i] = (uint8_t)(value >> 8 * i);
            }
        }
    return true;
}

std::string Program::text(uint32_t a) const {
    std::string s;
    while (a < mem_.size() && mem_[a] != 0) s += (char)mem_[a++];
    return s;
}
