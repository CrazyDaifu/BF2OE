#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace prepared {
using U = std::uint32_t;
struct Geometry {
    std::vector<unsigned char> polygons, vertices, indices, neighbors;
    std::vector<float> costs;
    U polygon_count, vertex_count, index_count, neighbor_count;
};
struct MaterialOverride { U polygon, before, after; };
using MaterialOverrides = std::vector<MaterialOverride>;
U material(U polygon, U baseline, const MaterialOverrides* overrides) {
    if (overrides) for (const auto& patch : *overrides) if (patch.polygon == polygon) {
        if (patch.before != baseline) throw std::runtime_error("material override baseline conflict");
        return patch.after;
    }
    return baseline;
}
template<class T> T get(const std::vector<unsigned char>& v, size_t at) {
    if (at > v.size() || sizeof(T) > v.size() - at) throw std::runtime_error("owned geometry bounds");
    T value; std::memcpy(&value, v.data() + at, sizeof value); return value;
}
struct Poly { U degree, material, first; std::array<double, 3> normal; };
Poly context(const Geometry& g, U id, const MaterialOverrides* overrides = nullptr) {
    if (id >= g.polygon_count) throw std::runtime_error("polygon outside owned snapshot");
    const size_t at = size_t(id) * 20;
    Poly p{ get<unsigned char>(g.polygons, at), get<unsigned char>(g.polygons, at + 1), get<U>(g.polygons, at + 4), {} };
    p.material = material(id, p.material, overrides);
    if (!p.degree || p.material >= g.costs.size() || p.first > g.index_count || p.degree > g.index_count - p.first || p.first > g.neighbor_count || p.degree > g.neighbor_count - p.first)
        throw std::runtime_error("invalid polygon range/material");
    for (U i = 0; i < 3; ++i) { p.normal[i] = get<float>(g.polygons, at + 8 + i * 4); if (!std::isfinite(p.normal[i])) throw std::runtime_error("nonfinite normal"); }
    for (U i = 0; i < p.degree; ++i) {
        U vertex = get<U>(g.indices, size_t(p.first + i) * 4);
        if (vertex >= g.vertex_count) throw std::runtime_error("invalid corner");
        for (U j = 0; j < 3; ++j) if (!std::isfinite(get<float>(g.vertices, size_t(vertex) * 12 + j * 4))) throw std::runtime_error("nonfinite corner");
    }
    return p;
}
U bits(float value) { U result; std::memcpy(&result, &value, 4); return result; }
float number(U value) { float result; std::memcpy(&result, &value, 4); return result; }
double distance(const std::array<double, 3>& a, const std::array<double, 3>& b) {
    return std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]);
}
float narrow(double value) { const float result = static_cast<float>(value); if (!std::isfinite(result)) throw std::runtime_error("nonfinite f32 node cost"); return result; }
// Portal coordinates are stored as binary32 in the private node. Search must
// use that same point before distance/slope branches, including the .25 gate.
float portal_midpoint(double a, double b) { return narrow((a + b) * .5); }
double cost(const Geometry& g, const Poly& p, const Poly& n, U flag, U mode,
            const std::array<double, 3>& a, const std::array<double, 3>& b) {
    const double c = g.costs[p.material]; if (c < 0.) return -1.;
    const double d = distance(a, b); double value = d * c;
    if (mode == 1 && (flag & 255) && d >= .25) {
        const double aa = std::max(0., 5 * p.normal[1] - 4);
        double dot = 0.; for (U i = 0; i < 3; ++i) dot += p.normal[i] * n.normal[i];
        const double dd = std::max(0., 5 * dot - 4);
        const double a_term = 4 - 3 * aa * aa, d_term = 2 - dd * dd;
        value = d * c * (a_term * a_term) + d_term * d_term;
    }
    if (!std::isfinite(value) || value < 0.) throw std::runtime_error("negative/nonfinite path cost");
    return value;
}
void error_text(char* out, size_t capacity, const char* message) {
    if (!out || !capacity) return; const size_t size = std::min(capacity - 1, std::strlen(message)); std::memcpy(out, message, size); out[size] = 0;
}
inline Geometry* create_geometry(const unsigned char* polygons, size_t polygon_bytes,
    const unsigned char* vertices, size_t vertex_bytes, const unsigned char* indices, size_t index_bytes,
    const unsigned char* neighbors, size_t neighbor_bytes, const unsigned char* costs, size_t cost_bytes,
    U polygon_count, U vertex_count, U index_count, U neighbor_count, char* error, size_t error_capacity) {
    try {
        if (polygon_bytes != size_t(polygon_count) * 20 || vertex_bytes != size_t(vertex_count) * 12 || index_bytes != size_t(index_count) * 4 || neighbor_bytes != size_t(neighbor_count) * 4 || !cost_bytes || cost_bytes % 4)
            throw std::runtime_error("owned geometry byte counts differ");
        Geometry g; g.polygons.assign(polygons, polygons + polygon_bytes); g.vertices.assign(vertices, vertices + vertex_bytes);
        g.indices.assign(indices, indices + index_bytes); g.neighbors.assign(neighbors, neighbors + neighbor_bytes);
        g.costs.resize(cost_bytes / 4); std::memcpy(g.costs.data(), costs, cost_bytes);
        for (float c : g.costs) if (!std::isfinite(c)) throw std::runtime_error("nonfinite full cost table");
        g.polygon_count = polygon_count; g.vertex_count = vertex_count; g.index_count = index_count; g.neighbor_count = neighbor_count;
        return new Geometry(std::move(g));
    } catch (const std::exception& ex) { error_text(error, error_capacity, ex.what()); return nullptr; }
}
inline void destroy_geometry(Geometry* g) { delete g; }
inline int build_nodes(const Geometry* g, const U* path, U count, const U* ordinals,
    const U* xyz_bits, U flag, U mode, U base, U* output, size_t output_words, char* error, size_t error_capacity,
    const MaterialOverrides* overrides = nullptr) {
    try {
        if (!g || !path || !xyz_bits || !output || count < 1 || count > 201 || mode > 1 || output_words != size_t(count) * 11 || (base & 3) || base < 0x10000 || std::uint64_t(base) + std::uint64_t(count) * 44 > 0x100000000ULL)
            throw std::runtime_error("node build contract");
        std::array<double, 3> point{}, goal{}; for (U i = 0; i < 3; ++i) { point[i] = number(xyz_bits[i]); goal[i] = number(xyz_bits[i + 3]); if (!std::isfinite(point[i]) || !std::isfinite(goal[i])) throw std::runtime_error("invalid original XYZ"); }
        std::fill(output, output + output_words, 0); output[4] = path[0]; for (U j = 0; j < 3; ++j) output[8 + j] = xyz_bits[j];
        float accumulated = 0.;
        for (U i = 0; i + 1 < count; ++i) {
            const Poly p = context(*g, path[i], overrides), n = context(*g, path[i + 1], overrides); const U ordinal = ordinals[i];
            if (ordinal >= p.degree || get<U>(g->neighbors, size_t(p.first + ordinal) * 4) != path[i + 1]) throw std::runtime_error("portal topology mismatch");
            const U first = get<U>(g->indices, size_t(p.first + ordinal) * 4), second = get<U>(g->indices, size_t(p.first + (ordinal + 1) % p.degree) * 4);
            std::array<double, 3> midpoint{}; for (U j = 0; j < 3; ++j) midpoint[j] = portal_midpoint(get<float>(g->vertices, size_t(first) * 12 + j * 4), get<float>(g->vertices, size_t(second) * 12 + j * 4));
            const double edge = cost(*g, p, n, flag, mode, point, midpoint); accumulated = narrow(edge > 0 ? double(accumulated) + edge : edge);
            float total = narrow(double(accumulated) + distance(midpoint, goal));
            if (i + 2 == count) total = narrow(double(accumulated) + cost(*g, p, n, flag, mode, midpoint, goal));
            U* node = output + size_t(i + 1) * 11; node[2] = node[3] = base + i * 44; node[4] = path[i + 1]; node[5] = bits(accumulated); node[6] = bits(total); node[7] = i + 1;
            for (U j = 0; j < 3; ++j) node[8 + j] = bits(static_cast<float>(midpoint[j])); point = midpoint;
        }
        return 1;
    } catch (const std::exception& ex) { error_text(error, error_capacity, ex.what()); return 0; }
}
} // namespace prepared
