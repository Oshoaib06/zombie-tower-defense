#include "game/Map.h"

#include <algorithm>
#include <cmath>

#include "game/Config.h"
#include "game/Path.h"
#include "game/WorldPlan.h"

namespace {
constexpr float kRoadHeight = 0.01f;  // lift the road slightly above the grass to avoid z-fighting

// Left-hand perpendicular of a horizontal direction (rotate 90 degrees around +Y).
glm::vec3 perp(const glm::vec3& d) { return {-d.z, 0.0f, d.x}; }
}  // namespace

Map::Map(const Path& path, const WorldPlan& plan)
    : m_gridSize(Config::gridSize),
      m_cellSize(Config::cellSize),
      m_halfExtent(Config::gridSize * Config::cellSize * 0.5f),
      m_cells(static_cast<size_t>(Config::gridSize * Config::gridSize)) {
    // A cell is not buildable if any part of it could touch the road:
    // its center must be farther than half the road width plus half a cell.
    const float minDist = Config::roadWidth * 0.5f + m_cellSize * 0.5f;
    for (int y = 0; y < m_gridSize; ++y) {
        for (int x = 0; x < m_gridSize; ++x) {
            const glm::ivec2 c(x, y);
            at(c).buildable = path.distanceTo(cellCenter(c)) > minDist;
        }
    }
    // Keep the area around the gate clear.
    const glm::vec3 gate = path.waypoints().back();
    for (int y = 0; y < m_gridSize; ++y) {
        for (int x = 0; x < m_gridSize; ++x) {
            const glm::vec3 p = cellCenter({x, y});
            if (glm::length(glm::vec2(p.x - gate.x, p.z - gate.z)) < 2.6f) at({x, y}).buildable = false;
        }
    }

    for (int y = 0; y < m_gridSize; ++y) {
        for (int x = 0; x < m_gridSize; ++x) {
            const glm::vec3 p = cellCenter({x, y});
            const glm::vec2 q(p.x, p.z);
            if (plan.waterDistance(q) < 0.5f) at({x, y}).buildable = false;
            for (const Obstacle& o : plan.obstacles)
                if (glm::length(q - o.center) < o.radius + 0.4f) at({x, y}).buildable = false;
        }
    }

    m_road = buildRoadMesh(path, Config::roadWidth);
    m_curbs = buildCurbMesh(path, Config::roadWidth);
    m_buildable = buildBuildableMesh();
}

bool Map::worldToCell(const glm::vec3& world, glm::ivec2& cell) const {
    const int x = static_cast<int>(std::floor((world.x + m_halfExtent) / m_cellSize));
    const int y = static_cast<int>(std::floor((world.z + m_halfExtent) / m_cellSize));
    cell = {x, y};
    return inBounds(cell);
}

glm::vec3 Map::cellCenter(const glm::ivec2& c) const {
    return {-m_halfExtent + (c.x + 0.5f) * m_cellSize, 0.0f, -m_halfExtent + (c.y + 0.5f) * m_cellSize};
}

bool Map::inBounds(const glm::ivec2& c) const {
    return c.x >= 0 && c.y >= 0 && c.x < m_gridSize && c.y < m_gridSize;
}
bool Map::isBuildable(const glm::ivec2& c) const { return inBounds(c) && at(c).buildable; }
bool Map::isOccupied(const glm::ivec2& c) const { return inBounds(c) && at(c).occupied; }
void Map::setOccupied(const glm::ivec2& c, bool occupied) {
    if (inBounds(c)) at(c).occupied = occupied;
}
void Map::clearOccupancy() {
    for (Cell& c : m_cells) c.occupied = false;
}

namespace {
// Offsets for each path point: the miter direction (average of the neighboring
// segment normals) and its length scale 1/cos(half turn angle), so a strip offset
// by `d` along it stays exactly `d` away from both segments at a corner.
struct Frame {
    glm::vec3 point;
    glm::vec3 miter;
    float scale;
    float traveled;
};

std::vector<Frame> pathFrames(const Path& path, float extendEnd) {
    const auto& pts = path.waypoints();
    std::vector<Frame> frames;
    float traveled = 0.0f;
    for (size_t i = 0; i < pts.size(); ++i) {
        const glm::vec3 dPrev = i > 0 ? glm::normalize(pts[i] - pts[i - 1]) : glm::normalize(pts[1] - pts[0]);
        const glm::vec3 dNext = i + 1 < pts.size() ? glm::normalize(pts[i + 1] - pts[i]) : dPrev;
        const glm::vec3 miter = glm::normalize(perp(glm::normalize(dPrev + dNext)));
        const float scale = 1.0f / std::max(0.2f, glm::dot(miter, perp(dPrev)));
        if (i > 0) traveled += glm::length(pts[i] - pts[i - 1]);
        glm::vec3 p = pts[i];
        if (i + 1 == pts.size()) p += dPrev * extendEnd;  // run under the gate
        frames.push_back({p, miter, scale, traveled});
    }
    return frames;
}

// Appends a quad (a, b, c, d in order around its edge), flipping the winding if
// needed so the front face points along `normal`. Avoids hand-checking winding
// for every strip orientation.
void addQuad(std::vector<Vertex>& v, std::vector<std::uint32_t>& idx, const glm::vec3& a, const glm::vec3& b,
             const glm::vec3& c, const glm::vec3& d, const glm::vec3& normal, const glm::vec2 uv[4]) {
    const auto base = static_cast<std::uint32_t>(v.size());
    v.push_back({a, normal, uv[0]});
    v.push_back({b, normal, uv[1]});
    v.push_back({c, normal, uv[2]});
    v.push_back({d, normal, uv[3]});
    if (glm::dot(glm::cross(b - a, c - a), normal) >= 0.0f)
        idx.insert(idx.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
    else
        idx.insert(idx.end(), {base, base + 2, base + 1, base, base + 3, base + 2});
}
}  // namespace

// Road = quad strip along the (corner-rounded) path.
std::unique_ptr<Mesh> Map::buildRoadMesh(const Path& path, float width) {
    const float half = width * 0.5f;
    const auto frames = pathFrames(path, 1.0f);
    std::vector<Vertex> v;
    std::vector<std::uint32_t> idx;
    const glm::vec3 up(0, 1, 0), lift(0, kRoadHeight, 0);
    for (size_t i = 0; i + 1 < frames.size(); ++i) {
        const Frame& f0 = frames[i];
        const Frame& f1 = frames[i + 1];
        const glm::vec3 a0 = f0.point + f0.miter * half * f0.scale + lift, b0 = f0.point - f0.miter * half * f0.scale + lift;
        const glm::vec3 a1 = f1.point + f1.miter * half * f1.scale + lift, b1 = f1.point - f1.miter * half * f1.scale + lift;
        // Texture V runs along the road, repeating once per road width.
        const float v0 = f0.traveled / width, v1 = f1.traveled / width;
        const glm::vec2 uv[4] = {{0, v0}, {1, v0}, {1, v1}, {0, v1}};
        addQuad(v, idx, a0, b0, b1, a1, up, uv);
    }
    return std::make_unique<Mesh>(v, idx);
}

// Stone curbs: a narrow raised strip on each side of the road, with an outer
// vertical face so they read as a real border (and catch light and shadow).
std::unique_ptr<Mesh> Map::buildCurbMesh(const Path& path, float width) {
    constexpr float kCurbWidth = 0.22f;
    constexpr float kCurbHeight = 0.07f;
    const float half = width * 0.5f;
    const auto frames = pathFrames(path, 1.0f);
    std::vector<Vertex> v;
    std::vector<std::uint32_t> idx;
    const glm::vec2 uv[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    for (float side : {1.0f, -1.0f}) {
        for (size_t i = 0; i + 1 < frames.size(); ++i) {
            const Frame& f0 = frames[i];
            const Frame& f1 = frames[i + 1];
            const glm::vec3 m0 = f0.miter * side * f0.scale, m1 = f1.miter * side * f1.scale;
            const glm::vec3 h(0, kCurbHeight, 0);
            const glm::vec3 in0 = f0.point + m0 * half + h, out0 = f0.point + m0 * (half + kCurbWidth) + h;
            const glm::vec3 in1 = f1.point + m1 * half + h, out1 = f1.point + m1 * (half + kCurbWidth) + h;
            addQuad(v, idx, in0, out0, out1, in1, {0, 1, 0}, uv);  // top
            const glm::vec3 outward = glm::normalize(f0.miter * side + f1.miter * side);
            addQuad(v, idx, out0, out0 - h, out1 - h, out1, outward, uv);  // outer side
            addQuad(v, idx, in0, in0 - h, in1 - h, in1, -outward, uv);     // inner side (toward the road)
        }
    }
    return std::make_unique<Mesh>(v, idx);
}

std::unique_ptr<Mesh> Map::buildBuildableMesh() const {
    std::vector<Vertex> v;
    std::vector<std::uint32_t> idx;
    const float inset = m_cellSize * 0.42f;  // leaves a thin gap between cells -> reads as a grid
    const glm::vec2 uv[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    for (int y = 0; y < m_gridSize; ++y) {
        for (int x = 0; x < m_gridSize; ++x) {
            if (!at({x, y}).buildable) continue;
            const glm::vec3 c = cellCenter({x, y}) + glm::vec3(0, 0.02f, 0);
            addQuad(v, idx, c + glm::vec3(-inset, 0, -inset), c + glm::vec3(inset, 0, -inset),
                    c + glm::vec3(inset, 0, inset), c + glm::vec3(-inset, 0, inset), {0, 1, 0}, uv);
        }
    }
    return std::make_unique<Mesh>(v, idx);
}
