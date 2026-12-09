#pragma once

#include <glm/glm.hpp>

// One piece of a procedural model (tower, gate...): which primitive to draw,
// its final world matrix (already multiplied down the transform hierarchy) and its look.
enum class PartMesh { Cube, Cylinder, Sphere, Cone, Count };

struct ModelPart {
    PartMesh mesh;
    glm::mat4 model;
    glm::vec3 color;
    glm::vec3 emissive{0.0f};
    float specular = 0.2f;
};
