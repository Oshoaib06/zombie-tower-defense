#include "render/MeshFactory.h"

#include <algorithm>
#include <cmath>

#include <glm/gtc/constants.hpp>

namespace MeshFactory {

Mesh cube(float size) {
    const float h = size * 0.5f;
    std::vector<Vertex> v;
    std::vector<std::uint32_t> idx;
    v.reserve(24);
    idx.reserve(36);

    // Each face is described by its normal n and one in-plane axis u.
    // The second axis is w = n x u, so (u, w, n) is right-handed and the
    // corners (-u-w, +u-w, +u+w, -u+w) run counter-clockwise seen from outside.
    const glm::vec3 faces[6][2] = {
        {{1, 0, 0}, {0, 0, -1}},  {{-1, 0, 0}, {0, 0, 1}},  // +X, -X
        {{0, 1, 0}, {1, 0, 0}},   {{0, -1, 0}, {1, 0, 0}},  // +Y, -Y
        {{0, 0, 1}, {1, 0, 0}},   {{0, 0, -1}, {-1, 0, 0}}, // +Z, -Z
    };

    for (const auto& f : faces) {
        const glm::vec3 n = f[0];
        const glm::vec3 u = f[1];
        const glm::vec3 w = glm::cross(n, u);
        const glm::vec3 c = n * h;
        const auto base = static_cast<std::uint32_t>(v.size());

        v.push_back({c + (-u - w) * h, n, {0, 0}});
        v.push_back({c + (u - w) * h, n, {1, 0}});
        v.push_back({c + (u + w) * h, n, {1, 1}});
        v.push_back({c + (-u + w) * h, n, {0, 1}});

        idx.insert(idx.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
    }
    return Mesh(v, idx);
}

Mesh plane(float width, float depth, int subdivisions, float uvRepeat) {
    const int n = std::max(1, subdivisions);
    std::vector<Vertex> v;
    std::vector<std::uint32_t> idx;
    v.reserve(static_cast<size_t>((n + 1) * (n + 1)));
    idx.reserve(static_cast<size_t>(n * n * 6));

    for (int j = 0; j <= n; ++j) {      // along Z
        for (int i = 0; i <= n; ++i) {  // along X
            const float s = static_cast<float>(i) / n;
            const float t = static_cast<float>(j) / n;
            v.push_back({{(s - 0.5f) * width, 0.0f, (t - 0.5f) * depth},
                         {0, 1, 0},
                         {s * uvRepeat, t * uvRepeat}});
        }
    }

    const int row = n + 1;
    for (int j = 0; j < n; ++j) {
        for (int i = 0; i < n; ++i) {
            const auto a = static_cast<std::uint32_t>(j * row + i);  // (x0, z0)
            const auto b = a + 1;                                    // (x1, z0)
            const auto d = a + row;                                  // (x0, z1)
            const auto c = d + 1;                                    // (x1, z1)
            // Seen from +Y (looking down), +X is right and +Z is toward the viewer,
            // so a->d->c and a->c->b are counter-clockwise.
            idx.insert(idx.end(), {a, d, c, a, c, b});
        }
    }
    return Mesh(v, idx);
}

Mesh cylinder(float radius, float height, int segments) {
    const int n = std::max(3, segments);
    const float hh = height * 0.5f;
    const float twoPi = glm::two_pi<float>();
    std::vector<Vertex> v;
    std::vector<std::uint32_t> idx;

    // Side: a column of (top, bottom) vertex pairs. The seam vertex is duplicated
    // (j == n) so the U coordinate can run cleanly from 0 to 1.
    for (int j = 0; j <= n; ++j) {
        const float u = static_cast<float>(j) / n;
        const float theta = u * twoPi;
        const glm::vec3 dir(std::sin(theta), 0.0f, std::cos(theta));
        v.push_back({dir * radius + glm::vec3(0, hh, 0), dir, {u, 1}});
        v.push_back({dir * radius - glm::vec3(0, hh, 0), dir, {u, 0}});
    }
    for (int j = 0; j < n; ++j) {
        const auto t0 = static_cast<std::uint32_t>(j * 2);
        const auto b0 = t0 + 1;
        const auto t1 = t0 + 2;
        const auto b1 = t0 + 3;
        // Increasing theta moves to the right when viewed from outside.
        idx.insert(idx.end(), {t0, b0, b1, t0, b1, t1});
    }

    // Caps: a center vertex plus a ring with a flat normal.
    auto addCap = [&](float y, float ny) {
        const auto center = static_cast<std::uint32_t>(v.size());
        v.push_back({{0, y, 0}, {0, ny, 0}, {0.5f, 0.5f}});
        for (int j = 0; j <= n; ++j) {
            const float theta = static_cast<float>(j) / n * twoPi;
            const float s = std::sin(theta), c = std::cos(theta);
            v.push_back({{s * radius, y, c * radius}, {0, ny, 0}, {0.5f + 0.5f * s, 0.5f + 0.5f * c}});
        }
        for (int j = 0; j < n; ++j) {
            const auto a = center + 1 + static_cast<std::uint32_t>(j);
            // Top cap winds center->a->a+1 (CCW from above); bottom is reversed.
            if (ny > 0) idx.insert(idx.end(), {center, a, a + 1});
            else        idx.insert(idx.end(), {center, a + 1, a});
        }
    };
    addCap(hh, 1.0f);
    addCap(-hh, -1.0f);

    return Mesh(v, idx);
}

Mesh sphere(float radius, int sectors, int stacks) {
    const int ns = std::max(3, sectors);
    const int nt = std::max(2, stacks);
    std::vector<Vertex> v;
    std::vector<std::uint32_t> idx;

    // phi goes from the north pole (0) to the south pole (pi);
    // theta goes around the Y axis. Normal = position / radius.
    for (int i = 0; i <= nt; ++i) {
        const float phi = glm::pi<float>() * static_cast<float>(i) / nt;
        const float y = std::cos(phi);
        const float ring = std::sin(phi);
        for (int j = 0; j <= ns; ++j) {
            const float theta = glm::two_pi<float>() * static_cast<float>(j) / ns;
            const glm::vec3 n(ring * std::sin(theta), y, ring * std::cos(theta));
            v.push_back({n * radius, n,
                         {static_cast<float>(j) / ns, 1.0f - static_cast<float>(i) / nt}});
        }
    }

    const int row = ns + 1;
    for (int i = 0; i < nt; ++i) {
        for (int j = 0; j < ns; ++j) {
            const auto k1 = static_cast<std::uint32_t>(i * row + j);  // upper-left
            const auto k2 = k1 + static_cast<std::uint32_t>(row);     // lower-left
            // Skip the degenerate triangle at each pole.
            if (i != 0) idx.insert(idx.end(), {k1, k2, k1 + 1});
            if (i != nt - 1) idx.insert(idx.end(), {k1 + 1, k2, k2 + 1});
        }
    }
    return Mesh(v, idx);
}

Mesh quad(float size) {
    const float h = size * 0.5f;
    const std::vector<Vertex> v = {
        {{-h, -h, 0}, {0, 0, 1}, {0, 0}},
        {{h, -h, 0}, {0, 0, 1}, {1, 0}},
        {{h, h, 0}, {0, 0, 1}, {1, 1}},
        {{-h, h, 0}, {0, 0, 1}, {0, 1}},
    };
    const std::vector<std::uint32_t> idx = {0, 1, 2, 0, 2, 3};
    return Mesh(v, idx);
}

Mesh ring(float innerRatio, int segments) {
    const int n = std::max(3, segments);
    std::vector<Vertex> v;
    std::vector<std::uint32_t> idx;
    for (int j = 0; j <= n; ++j) {
        const float theta = glm::two_pi<float>() * static_cast<float>(j) / n;
        const float s = std::sin(theta), c = std::cos(theta);
        const float u = static_cast<float>(j) / n;
        v.push_back({{s, 0.0f, c}, {0, 1, 0}, {u, 1}});                            // outer
        v.push_back({{s * innerRatio, 0.0f, c * innerRatio}, {0, 1, 0}, {u, 0}});  // inner
    }
    for (int j = 0; j < n; ++j) {
        const auto o0 = static_cast<std::uint32_t>(j * 2), i0 = o0 + 1, o1 = o0 + 2, i1 = o0 + 3;
        // Same winding as the cylinder top cap: CCW seen from above.
        idx.insert(idx.end(), {i0, o0, o1, i0, o1, i1});
    }
    return Mesh(v, idx);
}

namespace {
// Converts an indexed mesh to flat shading: every triangle gets its own three
// vertices with the face normal (cross product of two edges).
Mesh flatten(const std::vector<Vertex>& v, const std::vector<std::uint32_t>& idx) {
    std::vector<Vertex> out;
    std::vector<std::uint32_t> outIdx;
    out.reserve(idx.size());
    for (size_t i = 0; i + 2 < idx.size(); i += 3) {
        Vertex a = v[idx[i]], b = v[idx[i + 1]], c = v[idx[i + 2]];
        const glm::vec3 n = glm::cross(b.position - a.position, c.position - a.position);
        if (glm::dot(n, n) < 1e-12f) continue;  // skip degenerate triangles
        a.normal = b.normal = c.normal = glm::normalize(n);
        const auto base = static_cast<std::uint32_t>(out.size());
        out.insert(out.end(), {a, b, c});
        outIdx.insert(outIdx.end(), {base, base + 1, base + 2});
    }
    return Mesh(out, outIdx);
}
}  // namespace

Mesh cone(float radius, float height, int segments) {
    const int n = std::max(3, segments);
    const float h = height * 0.5f;
    std::vector<Vertex> v;
    std::vector<std::uint32_t> idx;
    const auto apex = static_cast<std::uint32_t>(v.size());
    v.push_back({{0, h, 0}, {0, 1, 0}, {0.5f, 1}});
    const auto center = static_cast<std::uint32_t>(v.size());
    v.push_back({{0, -h, 0}, {0, -1, 0}, {0.5f, 0.5f}});
    for (int j = 0; j <= n; ++j) {
        const float theta = glm::two_pi<float>() * static_cast<float>(j) / n;
        v.push_back({{std::sin(theta) * radius, -h, std::cos(theta) * radius}, {0, -1, 0},
                     {static_cast<float>(j) / n, 0}});
    }
    for (int j = 0; j < n; ++j) {
        const auto a = center + 1 + static_cast<std::uint32_t>(j);
        // Side: base-left, base-right, apex = counter-clockwise from outside.
        idx.insert(idx.end(), {a, a + 1, apex});
        // Base cap faces down: reversed order.
        idx.insert(idx.end(), {center, a + 1, a});
    }
    return flatten(v, idx);
}

Mesh rock() {
    // Start from a coarse sphere and push each vertex in/out by a hash of its
    // position. Equal positions (the UV seam, the poles) get equal offsets, so
    // the surface stays closed.
    const int ns = 7, nt = 5;
    std::vector<Vertex> v;
    std::vector<std::uint32_t> idx;
    for (int i = 0; i <= nt; ++i) {
        const float phi = glm::pi<float>() * static_cast<float>(i) / nt;
        for (int j = 0; j <= ns; ++j) {
            const float theta = glm::two_pi<float>() * static_cast<float>(j) / ns;
            glm::vec3 p(std::sin(phi) * std::sin(theta), std::cos(phi), std::sin(phi) * std::cos(theta));
            const glm::vec3 q = glm::round(p * 100.0f);
            const float hsh = std::fmod(std::abs(std::sin(q.x * 12.9898f + q.y * 78.233f + q.z * 37.719f) * 43758.5453f), 1.0f);
            p *= 0.5f * (0.8f + 0.35f * hsh);
            v.push_back({p, glm::normalize(p), {0, 0}});
        }
    }
    const int row = ns + 1;
    for (int i = 0; i < nt; ++i) {
        for (int j = 0; j < ns; ++j) {
            const auto k1 = static_cast<std::uint32_t>(i * row + j);
            const auto k2 = k1 + static_cast<std::uint32_t>(row);
            if (i != 0) idx.insert(idx.end(), {k1, k2, k1 + 1});
            if (i != nt - 1) idx.insert(idx.end(), {k1 + 1, k2, k2 + 1});
        }
    }
    return flatten(v, idx);
}

Mesh blob() {
    std::vector<glm::vec3> tris = {};
    const glm::vec3 X(1, 0, 0), Y(0, 1, 0), Z(0, 0, 1);
    // Eight faces of an octahedron, each split into four.
    for (float sx : {1.0f, -1.0f})
        for (float sy : {1.0f, -1.0f})
            for (float sz : {1.0f, -1.0f}) {
                glm::vec3 a = X * sx, b = Y * sy, c = Z * sz;
                if (sx * sy * sz < 0.0f) std::swap(b, c);  // keep outward winding
                const glm::vec3 ab = glm::normalize(a + b), bc = glm::normalize(b + c), ca = glm::normalize(c + a);
                tris.insert(tris.end(), {a, ab, ca, ab, b, bc, ca, bc, c, ab, bc, ca});
            }
    std::vector<Vertex> v;
    std::vector<std::uint32_t> idx;
    for (const glm::vec3& p : tris) {
        const glm::vec3 q = glm::round(p * 100.0f);
        const float h = std::fmod(std::abs(std::sin(q.x * 12.9898f + q.y * 78.233f + q.z * 37.719f) * 43758.5453f), 1.0f);
        idx.push_back(static_cast<std::uint32_t>(v.size()));
        v.push_back({p * 0.5f * (0.82f + 0.32f * h), p, {0, 0}});
    }
    return flatten(v, idx);
}

Mesh frustum(float topRatio, int segments) {
    std::vector<Vertex> v;
    std::vector<std::uint32_t> idx;
    auto tri = [&](const glm::vec3& a, const glm::vec3& b, const glm::vec3& c) {
        for (const glm::vec3& p : {a, b, c}) {
            idx.push_back(static_cast<std::uint32_t>(v.size()));
            v.push_back({p, {0, 1, 0}, {0, 0}});
        }
    };
    for (int i = 0; i < segments; ++i) {
        const float t0 = glm::two_pi<float>() * i / segments, t1 = glm::two_pi<float>() * (i + 1) / segments;
        const glm::vec3 d0(std::sin(t0) * 0.5f, 0, std::cos(t0) * 0.5f), d1(std::sin(t1) * 0.5f, 0, std::cos(t1) * 0.5f);
        const glm::vec3 b0 = d0 + glm::vec3(0, -0.5f, 0), b1 = d1 + glm::vec3(0, -0.5f, 0);
        const glm::vec3 u0 = d0 * topRatio + glm::vec3(0, 0.5f, 0), u1 = d1 * topRatio + glm::vec3(0, 0.5f, 0);
        tri(b0, b1, u1);
        tri(b0, u1, u0);
        tri({0, 0.5f, 0}, u0, u1);
        tri({0, -0.5f, 0}, b1, b0);
    }
    return flatten(v, idx);
}

Mesh crystal() {
    std::vector<Vertex> v;
    std::vector<std::uint32_t> idx;
    auto tri = [&](const glm::vec3& a, const glm::vec3& b, const glm::vec3& c) {
        for (const glm::vec3& p : {a, b, c}) {
            idx.push_back(static_cast<std::uint32_t>(v.size()));
            v.push_back({p, {0, 1, 0}, {0, 0}});
        }
    };
    for (int i = 0; i < 6; ++i) {
        const float t0 = glm::two_pi<float>() * i / 6, t1 = glm::two_pi<float>() * (i + 1) / 6;
        const glm::vec3 a(std::sin(t0) * 0.5f, 0.12f, std::cos(t0) * 0.5f), b(std::sin(t1) * 0.5f, 0.12f, std::cos(t1) * 0.5f);
        tri(a, b, {0, 0.5f, 0});
        tri(b, a, {0, -0.5f, 0});
    }
    return flatten(v, idx);
}

Mesh tuft() {
    std::vector<Vertex> v;
    std::vector<std::uint32_t> idx;
    for (int i = 0; i < 5; ++i) {
        const float t = glm::two_pi<float>() * i / 5;
        const glm::vec3 out(std::cos(t), 0, std::sin(t)), side(-out.z, 0, out.x);
        const glm::vec3 base = out * 0.18f, tip = out * 0.55f + glm::vec3(0, 0.75f + 0.25f * (i % 2), 0);
        const auto k = static_cast<std::uint32_t>(v.size());
        // Normals point mostly up so blades are lit like the ground they grow from.
        const glm::vec3 n = glm::normalize(out * 0.25f + glm::vec3(0, 1, 0));
        v.push_back({base - side * 0.13f, n, {0, 0}});
        v.push_back({base + side * 0.13f, n, {1, 0}});
        v.push_back({tip, n, {0.5f, 1}});
        idx.insert(idx.end(), {k, k + 1, k + 2, k, k + 2, k + 1});  // both sides
    }
    return Mesh(v, idx);
}

}  // namespace MeshFactory
