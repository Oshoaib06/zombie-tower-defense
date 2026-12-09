#pragma once

#include <memory>
#include <vector>

#include <glm/glm.hpp>

#include "render/Mesh.h"

class Path;
struct WorldPlan;

// The playfield: a square build grid centered on the origin and the road mesh
// that follows the path.
class Map {
public:
    Map(const Path& path, const WorldPlan& plan);  // water and landmarks block cells

    int gridSize() const { return m_gridSize; }
    float cellSize() const { return m_cellSize; }

    // World position -> grid cell. Returns false if outside the grid.
    bool worldToCell(const glm::vec3& world, glm::ivec2& cell) const;
    glm::vec3 cellCenter(const glm::ivec2& cell) const;

    bool inBounds(const glm::ivec2& cell) const;
    bool isBuildable(const glm::ivec2& cell) const;
    bool isOccupied(const glm::ivec2& cell) const;
    void setOccupied(const glm::ivec2& cell, bool occupied);
    void clearOccupancy();

    const Mesh& roadMesh() const { return *m_road; }
    const Mesh& curbMesh() const { return *m_curbs; }
    // One inset square per buildable cell, drawn faintly while placing a tower.
    const Mesh& buildableMesh() const { return *m_buildable; }

private:
    struct Cell {
        bool buildable = true;
        bool occupied = false;
    };
    Cell& at(const glm::ivec2& c) { return m_cells[static_cast<size_t>(c.y * m_gridSize + c.x)]; }
    const Cell& at(const glm::ivec2& c) const { return m_cells[static_cast<size_t>(c.y * m_gridSize + c.x)]; }

    static std::unique_ptr<Mesh> buildRoadMesh(const Path& path, float width);
    static std::unique_ptr<Mesh> buildCurbMesh(const Path& path, float width);
    std::unique_ptr<Mesh> buildBuildableMesh() const;

    int m_gridSize;
    float m_cellSize;
    float m_halfExtent;
    std::vector<Cell> m_cells;
    std::unique_ptr<Mesh> m_road;
    std::unique_ptr<Mesh> m_curbs;
    std::unique_ptr<Mesh> m_buildable;
};
