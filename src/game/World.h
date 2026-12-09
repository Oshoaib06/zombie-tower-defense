#pragma once

#include <array>
#include <memory>
#include <random>
#include <vector>

#include <glm/glm.hpp>

#include "game/WorldPlan.h"
#include "render/Light.h"
#include "render/Mesh.h"

class Path;
class Renderer;
class ParticleSystem;
class Texture;

// Primitive shapes the scenery is assembled from.
enum class Shape { Cube, Cylinder, Cone, Pyramid, Sphere, Rock, Blob, Frustum, Crystal, Tuft, Count };
constexpr int kShapeCount = static_cast<int>(Shape::Count);
using ShapeMeshes = std::array<const Mesh*, kShapeCount>;

// The 3D environment built from a WorldPlan: terrain with hills and river beds,
// liquid surface, bridges, fortress wall, fence, crypt, vegetation, landmarks,
// moving parts and weather. Static pieces are stored as per-shape instance
// lists and drawn with one instanced call each.
class World {
public:
    World(const WorldPlan& plan, const Path& path);

    void submit(Renderer& renderer, const ShapeMeshes& meshes, const Texture& detail, float time) const;
    // Weather, camp fires and chimney / volcano smoke.
    void emit(ParticleSystem& particles, float dt);

    glm::vec3 cryptDoor() const { return m_cryptDoor; }
    glm::vec3 cryptFacing() const { return m_cryptFacing; }
    const std::vector<PointLight>& lights() const { return m_lights; }
    size_t instanceCount() const;

private:
    using Lists = std::array<std::vector<InstanceData>, kShapeCount>;
    struct Glow {
        Shape shape;
        glm::mat4 model;
        glm::vec3 color;
    };
    struct Smoke {
        glm::vec3 position;
        float rate, size;
        bool fire;
    };
    struct Windmill {
        glm::mat4 hub;
    };

    float random(float a, float b);
    bool chance(float p) { return random(0.0f, 1.0f) < p; }
    glm::vec3 vary(const glm::vec3& c, float amount) { return c * random(1.0f - amount, 1.0f + amount); }
    float terrainHeight(const glm::vec2& p) const;
    float roadDistance(const glm::vec2& p) const;
    void add(Shape s, const glm::mat4& m, const glm::vec3& color);         // static
    void addSway(Shape s, const glm::mat4& m, const glm::vec3& color);     // moves in the wind
    void addDetail(Shape s, const glm::mat4& m, const glm::vec3& color);   // tiny, casts no shadow

    // Terrain and water
    void buildTerrain();
    void buildLiquid();
    void buildBridges(const Path& path);
    void decorateShores();
    // Fortress side (built facing east, rotated with the world)
    void buildStructures(const Path& path);
    // Vegetation and rocks
    void plantTree(const glm::vec3& at, float scale);
    void pine(const glm::mat4& base, float s);
    void oak(const glm::mat4& base, float s);
    void birch(const glm::mat4& base, float s);
    void willow(const glm::mat4& base, float s);
    void palm(const glm::mat4& base, float s);
    void cactus(const glm::mat4& base, float s);
    void deadTree(const glm::mat4& base, float s);
    void branch(const glm::mat4& base, float length, float width, int depth, const glm::vec3& color);
    void mushroom(const glm::mat4& base, float s);
    void crystals(const glm::vec3& at, float s);
    void boulders(const glm::vec3& at, float s);
    // Landmarks
    void house(const glm::mat4& base);
    void windmill(const glm::mat4& base);
    void watchtower(const glm::mat4& base);
    void stoneCircle(const glm::vec3& at, float radius);
    void ruin(const glm::vec3& at, float radius);
    void camp(const glm::vec3& at);
    void monument(const glm::vec3& at, float radius);
    void volcano(const glm::vec3& at, float s);
    void mesa(const glm::vec3& at, float s);

    void buildObstacles();
    void buildLandmarks();
    void scatterForest();
    void scatterGroundCover();

    WorldPlan m_plan;
    std::vector<glm::vec2> m_road;  // rounded road, for clearance tests
    std::mt19937 m_rng;

    Lists m_static, m_sway, m_detail;
    using Buffers = std::array<std::unique_ptr<InstanceBuffer>, kShapeCount>;
    Buffers m_staticGpu, m_swayGpu, m_detailGpu;  // the lists above, uploaded once
    void uploadInstances();
    std::vector<Glow> m_glow;
    std::vector<PointLight> m_lights;
    std::vector<Smoke> m_smoke;
    std::vector<Windmill> m_windmills;
    std::vector<glm::vec4> m_taken;  // landmark footprints (x, z, radius)

    std::unique_ptr<Mesh> m_terrain, m_liquid;
    glm::mat4 m_orient{1.0f};  // identity, or 180 degrees when the plan is flipped
    glm::vec3 m_cryptDoor{0.0f}, m_cryptFacing{1.0f, 0.0f, 0.0f};
    float m_weatherCarry = 0.0f;
};
