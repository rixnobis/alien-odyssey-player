// Preparation of the models, as the 3D library does it: see the notice in render.cpp.
#include "mesh.h"

#include <algorithm>
#include <array>
#include <functional>

namespace foot {

namespace {

// The sort of the original's C library. It decides the order of faces, and so which one is on top where two are equally
// far away. `compare` returns less than, equal to or greater than 0.
template <class T, class Compare>
class Sorter {
  public:
    Sorter(std::vector<T>& items, Compare compare) : items_(items), compare_(compare) { sort(0, items.size()); }

  private:
    std::vector<T>& items_;
    Compare compare_;

    int order(size_t a, size_t b) const { return compare_(items_[a], items_[b]); }

    size_t middle(size_t a, size_t b, size_t c) const {
        if (order(a, b) <= 0) {
            if (order(a, c) >= 0) return a;
            return order(b, c) <= 0 ? b : c;
        }
        if (order(a, c) <= 0) return a;
        return order(b, c) > 0 ? b : c;
    }

    void insert(size_t first, size_t count) {
        for (size_t gap : {(size_t)3, (size_t)1})
            for (size_t i = first + gap; i < first + count; i += gap)
                for (size_t k = i; k > first && order(k - gap, k) > 0; k -= gap) std::swap(items_[k], items_[k - gap]);
    }

    size_t pivot(size_t first, size_t count) const {
        size_t a = first, b = first + count / 2, c = first + count - 1;
        if (count <= 29) return b;
        if (count > 42) {
            const size_t step = count / 8;
            a = middle(a, a + step, a + step * 2);
            b = middle(b - step, b, b + step);
            c = middle(c - step * 2, c - step, c);
        }
        return middle(a, b, c);
    }

    void swapRuns(size_t a, size_t b, size_t n) {
        for (; n > 0; n--) std::swap(items_[a++], items_[b++]);
    }

    // Three parts: what equals the pivot is gathered at both ends and then moved between the smaller and the larger.
    void sort(size_t first, size_t count) {
        if (count <= 1) return;
        if (count < 16) return insert(first, count);
        const T p = items_[pivot(first, count)];
        const size_t end = first + count;
        size_t equalLow = first, low = first, high = end, equalHigh = end;  // the high ones are one past
        for (;;) {
            for (int c; low < high && (c = compare_(items_[low], p)) <= 0; low++)
                if (c == 0) std::swap(items_[equalLow++], items_[low]);
            for (int c; low < high && (c = compare_(items_[high - 1], p)) >= 0; high--)
                if (c == 0) std::swap(items_[high - 1], items_[--equalHigh]);
            if (low >= high) break;
            std::swap(items_[low++], items_[--high]);
        }
        size_t n = std::min(equalLow - first, low - equalLow);
        swapRuns(first, low - n, n);
        n = std::min(equalHigh - high, end - equalHigh);
        swapRuns(low, end - n, n);
        sort(first, low - equalLow);
        sort(end - (equalHigh - high), equalHigh - high);
    }
};

int compare(int64_t a, int64_t b) { return (a > b) - (a < b); }

int compare(const Vector& a, const Vector& b) {
    if (int c = compare(a.x, b.x)) return c;
    if (int c = compare(a.y, b.y)) return c;
    return compare(a.z, b.z);
}

int rank(const Material* m) { return m ? m->rank : 0; }

Vector minus(const Vector& a, const Vector& b) {
    return {(Fix)((uint32_t)a.x - (uint32_t)b.x), (Fix)((uint32_t)a.y - (uint32_t)b.y),
            (Fix)((uint32_t)a.z - (uint32_t)b.z)};
}

void normalise(const Vector& v, int16_t (&n)[3]) {
    const Fix l = length(v.x, v.y, v.z);
    if (l <= 2) {
        n[0] = 0x7fff, n[1] = n[2] = 0;
        return;
    }
    const Fix scale = 0x7fff0000 / l;
    n[0] = (int16_t)mul(v.x, scale), n[1] = (int16_t)mul(v.y, scale), n[2] = (int16_t)mul(v.z, scale);
}

void findPlanes(Mesh& m) {
    for (Mesh::Face& f : m.faces) {
        const Vector& p = m.vertices[f.vertices[0]].p;
        const Vector a = minus(m.vertices[f.vertices[1]].p, p), b = minus(m.vertices[f.vertices[2]].p, p);
        normalise({mul(a.y, b.z) - mul(a.z, b.y), mul(a.z, b.x) - mul(a.x, b.z), mul(a.x, b.y) - mul(a.y, b.x)},
                  f.normal);
        const Fix place[3] = {p.x, p.y, p.z};
        f.distance = 0;
        for (int i = 0; i < 3; i++) f.distance = add(f.distance, (Fix)((int64_t)f.normal[i] * place[i] >> 15));
    }
}

// Two faces share an edge when they go along it in opposite directions; the newest one that is free is taken.
void findEdges(Mesh& m) {
    struct Edge {
        uint16_t from, to;
        bool shared;
    };
    std::vector<Edge> edges;
    std::vector<std::vector<uint16_t>> of(m.vertices.size());  // edges by the vertex they start from
    auto edge = [&](uint16_t from, uint16_t to) {
        for (size_t i = of[to].size(); i-- > 0;) {
            Edge& e = edges[of[to][i]];
            if (e.to != from || e.shared) continue;
            e.shared = true;
            return of[to][i];
        }
        edges.push_back({from, to, false});
        of[from].push_back((uint16_t)(edges.size() - 1));
        return (uint16_t)(edges.size() - 1);
    };
    for (Mesh::Face& f : m.faces)
        for (size_t i = 0; i < 3; i++) f.edges[i] = edge(f.vertices[i], f.vertices[(i + 1) % 3]);
    m.edges = edges.size();
}

void findBox(Mesh& m) {
    m.low = m.high = m.vertices[0].p;
    for (const Mesh::Vertex& v : m.vertices) {
        m.low = {std::min(m.low.x, v.p.x), std::min(m.low.y, v.p.y), std::min(m.low.z, v.p.z)};
        m.high = {std::max(m.high.x, v.p.x), std::max(m.high.y, v.p.y), std::max(m.high.z, v.p.z)};
    }
}

struct Corner {  // of a face
    const Mesh::Face* face;
    const Mesh::Vertex* vertex;
    Vector normal;
    size_t index;  // of the vertex it becomes
};

void sortFaces(Mesh& m) {
    std::vector<const Mesh::Face*> order;
    for (const Mesh::Face& f : m.faces) order.push_back(&f);
    Sorter(order, [](const Mesh::Face* a, const Mesh::Face* b) { return compare(rank(a->material), rank(b->material)); });
    std::vector<Mesh::Face> sorted;
    for (const Mesh::Face* f : order) sorted.push_back(*f);
    m.faces = std::move(sorted);
}

// The normal at a corner is the sum of those of all faces around that place which it is smooth with.
void smooth(const std::vector<Corner*>& corners, size_t first, size_t end) {
    for (size_t a = first; a < end; a++)
        for (size_t b = first; b < end; b++) {
            if (!(corners[a]->face->smoothing & corners[b]->face->smoothing)) continue;
            const int16_t(&n)[3] = corners[b]->face->normal;
            corners[a]->normal = {corners[a]->normal.x + n[0], corners[a]->normal.y + n[1], corners[a]->normal.z + n[2]};
        }
}

int samePlace(const Corner* a, const Corner* b) {
    return a->vertex == b->vertex ? 0 : compare(a->vertex->p, b->vertex->p);
}

int sameVertex(const Corner* a, const Corner* b) {
    if (int c = compare(rank(a->face->material), rank(b->face->material))) return c;
    if (a->vertex != b->vertex) {
        if (int c = compare(a->vertex->p, b->vertex->p)) return c;
        if (int c = compare(a->vertex->u, b->vertex->u)) return c;
        if (int c = compare(a->vertex->v, b->vertex->v)) return c;
    }
    return compare(a->normal, b->normal);
}

void splitVertices(Mesh& m) {
    std::vector<Corner> corners;
    std::vector<Corner*> sorted;
    for (const Mesh::Face& f : m.faces)
        for (uint16_t v : f.vertices) corners.push_back({&f, &m.vertices[v], {}, 0});
    for (Corner& c : corners) sorted.push_back(&c);

    Sorter(sorted, samePlace);
    for (size_t i = 1, first = 0; i <= sorted.size(); i++)
        if (i == sorted.size() || samePlace(sorted[i - 1], sorted[i]) != 0) {
            smooth(sorted, first, i);
            first = i;
        }

    Sorter(sorted, sameVertex);
    std::vector<Mesh::Vertex> vertices;
    for (size_t i = 0; i < sorted.size(); i++) {
        sorted[i]->index = vertices.size();
        if (i + 1 < sorted.size() && sameVertex(sorted[i], sorted[i + 1]) == 0) continue;
        vertices.push_back(*sorted[i]->vertex);
        normalise(sorted[i]->normal, vertices.back().normal);
    }
    for (size_t i = 0; i < corners.size(); i++) m.faces[i / 3].vertices[i % 3] = (uint16_t)corners[i].index;
    m.vertices = std::move(vertices);
}

// Faces and vertices are both sorted by material, so each material has one run of either.
void findGroups(Mesh& m) {
    m.groups.clear();
    size_t vertex = 0;
    for (size_t i = 0; i < m.faces.size(); i++) {
        if (i == 0 || m.faces[i].material != m.faces[i - 1].material)
            m.groups.push_back({m.faces[i].material, i, 0, vertex, 0});
        Mesh::Group& g = m.groups.back();
        g.faces++;
        for (uint16_t v : m.faces[i].vertices) vertex = std::max<size_t>(vertex, v + 1u);
        g.vertices = vertex - g.firstVertex;
    }
}

}  // namespace

void prepare(Mesh& m) {
    if (m.vertices.empty() || m.faces.empty()) return;
    findEdges(m);
    findBox(m);
    findPlanes(m);
    sortFaces(m);
    splitVertices(m);
    findGroups(m);
}

}  // namespace foot
