#include "footpath.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <queue>

using foot::Colour;
using foot::Fix;

namespace {
constexpr int STEP_UP = 25;
constexpr double WIDE = 9;  // so much more room is better
double units(Fix f) { return f / 65536.0; }

// Whoever stands there goes away, falls or dies.
bool leads(const Colour& c) {
    switch (c.kind) {
        case Colour::Door: case Colour::BlastDoor: case Colour::Chasm: case Colour::DeadlyColour: case Colour::FilmDoor:
        case Colour::BeamBridgeDoor: case Colour::Truck:
            return true;
        default:
            return false;
    }
}
}  // namespace

double apart(Spot a, Spot b) { return std::hypot(a.x - b.x, a.z - b.z); }

int FloorPath::at(Spot s) const {
    const double x = (s.x - x0_) / cellX_, z = (s.z - z0_) / cellZ_;
    if (x < 0 || z < 0 || x >= w_ || z >= h_) return -1;
    return (int)z * w_ + (int)x;
}

Spot FloorPath::middle(int cell) const { return {x0_ + (cell % w_ + 0.5) * cellX_, z0_ + (cell / w_ + 0.5) * cellZ_}; }

void FloorPath::look(foot::World& w, uint32_t into, double radius) {
    w_ = w.files.width();
    h_ = w.files.height();
    Fix x, z, x1, z1;
    w.files.placeOfCell(0, 0, x, z);
    w.files.placeOfCell(100, 100, x1, z1);
    x0_ = units(x);
    z0_ = units(z);
    cellX_ = (units(x1) - x0_) / 100;
    cellZ_ = (units(z1) - z0_) / 100;
    cells_.assign((size_t)(w_ * h_), {});

    struct Look {
        bool walks, low, danger;
        int height;
    } looks[foot::Room::COLOURS];
    for (int i = 0; i < foot::Room::COLOURS; i++) {
        const Colour& c = w.room().colours[(size_t)i];
        const bool may = into >> i & 1;
        looks[i] = {may || c.walkable || c.kind == Colour::PanelDoor || c.kind == Colour::Press,
                    c.kind == Colour::LowCeiling || c.kind == Colour::TerminalDoor,
                    leads(c) && !may && c.walkable, (int)units(c.height)};
        if (c.kind == Colour::TerminalDoor && !c.walkable) looks[i].walks = false;
    }
    for (int i = 0; i < w_ * h_; i++) cells_[(size_t)i].colour = (uint8_t)w.files.colourOfCell(i % w_, i / w_);

    struct Offset {
        int x, z;
    };
    auto ring = [&](double r) {
        std::vector<Offset> o;
        for (int a = 0; a < 16; a++)
            o.push_back({(int)std::lround(std::sin(a * std::numbers::pi / 8) * r / cellX_), (int)std::lround(std::cos(a * std::numbers::pi / 8) * r / cellZ_)});
        return o;
    };
    const std::vector<Offset> body = ring(radius), wide = ring(radius + WIDE);
    static constexpr Look NOTHING{false, false, false, 0};
    // The middle of a narrow way is best.
    const bool deadly = std::ranges::any_of(looks, &Look::danger);
    const std::vector<Offset> rings[] = {ring(6), ring(9), ring(12), ring(16), ring(20)};
    for (int cz = 0; cz < h_; cz++)
        for (int cx = 0; cx < w_; cx++) {
            Cell& c = cells_[(size_t)(cz * w_ + cx)];
            const Look& own = looks[c.colour];
            c.height = c.top = own.height;
            c.stands = own.walks && !own.danger;
            c.walks = c.stands;
            c.low = own.low;
            if (!c.stands) continue;
            auto around = [&](Offset o) -> const Look& {
                const int x = cx + o.x, z = cz + o.z;
                return x < 0 || z < 0 || x >= w_ || z >= h_ ? NOTHING : looks[cells_[(size_t)(z * w_ + x)].colour];
            };
            for (const Offset& o : body) {
                const Look& l = around(o);
                c.stands &= l.walks && !l.danger;
                c.low |= l.low;
                c.top = std::max(c.top, l.height);
            }
            if (deadly)
                for (const std::vector<Offset>& r : rings)
                    if (std::ranges::any_of(r, [&](const Offset& o) { return around(o).danger; })) c.cost += 40;
            for (const Offset& o : wide) {
                const Look& l = around(o);
                if (!l.walks) c.cost = std::max(c.cost, 8);
            }
            const Colour::Kind k = w.room().colours[c.colour].kind;
            if (c.low) c.cost += 20;
            if (k == Colour::Beam) c.cost += 400;
            if (k == Colour::Acid) c.cost += 60;
            if (k == Colour::Press) c.cost += 60;
        }
}

void FloorPath::avoid(Spot s, double radius, int cost) {
    const int cx = (int)((s.x - x0_) / cellX_), cz = (int)((s.z - z0_) / cellZ_);
    const int rx = (int)(radius / cellX_) + 1, rz = (int)(radius / cellZ_) + 1;
    for (int z = std::max(cz - rz, 0); z <= std::min(cz + rz, h_ - 1); z++)
        for (int x = std::max(cx - rx, 0); x <= std::min(cx + rx, w_ - 1); x++)
            if (apart(middle(z * w_ + x), s) < radius) cells_[(size_t)(z * w_ + x)].cost += cost;
}

bool FloorPath::low(Spot s) const {
    const int c = at(s);
    return c >= 0 && cells_[(size_t)c].low;
}

bool FloorPath::straight(Spot from, Spot to) const {
    const double far = apart(from, to);
    const int steps = (int)(far / std::min(cellX_, cellZ_) * 2) + 1;
    int last = at(from);
    if (last < 0) return false;
    const int allowed = cells_[(size_t)last].cost + 10;
    for (int i = 1; i <= steps; i++) {
        const int c = at({from.x + (to.x - from.x) * i / steps, from.z + (to.z - from.z) * i / steps});
        if (c < 0) return false;
        const Cell &a = cells_[(size_t)last], &b = cells_[(size_t)c];
        if (!b.stands || b.top > a.height + STEP_UP || b.cost > allowed) return false;
        last = c;
    }
    return true;
}

bool FloorPath::find(Spot from, const Wanted& wanted, std::vector<Spot>& way) const {
    way.clear();
    const int start = at(from);
    if (start < 0) return false;
    constexpr int FAR = 1 << 30;
    std::vector<int> cost(cells_.size(), FAR), before(cells_.size(), -1);
    using Entry = std::pair<int, int>;
    std::priority_queue<Entry, std::vector<Entry>, std::greater<>> open;
    cost[(size_t)start] = 0;
    open.push({0, start});
    while (!open.empty()) {
        const auto [now, i] = open.top();
        open.pop();
        if (now > cost[(size_t)i]) continue;
        const Cell& a = cells_[(size_t)i];
        if ((a.stands || i == start) && wanted(middle(i), a.colour)) {
            for (int k = i; k != start; k = before[(size_t)k]) way.push_back(middle(k));
            std::reverse(way.begin(), way.end());
            return true;
        }
        const bool atStart = apart(middle(i), from) < 14;  // he may stand closer to a wall than planned
        for (int d = 0; d < 9; d++) {
            const int dx = d % 3 - 1, dz = d / 3 - 1, x = i % w_ + dx, z = i / w_ + dz;
            if (d == 4 || x < 0 || z < 0 || x >= w_ || z >= h_) continue;
            const size_t k = (size_t)(z * w_ + x);
            const Cell& b = cells_[k];
            if (atStart ? !b.walks || b.height > a.height + STEP_UP : !b.stands || b.top > a.height + STEP_UP) continue;
            const int next = now + (dx && dz ? 14 : 10) * (b.stands ? 1 : 20) + b.cost;
            if (next >= cost[k]) continue;
            cost[k] = next;
            before[k] = i;
            open.push({next, (int)k});
        }
    }
    return false;
}
