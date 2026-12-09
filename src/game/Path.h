#pragma once

#include <vector>

#include <glm/glm.hpp>

// Polyline the zombies follow, parameterized by distance traveled.
class Path {
public:
    explicit Path(std::vector<glm::vec3> waypoints);

    float length() const { return m_length; }
    glm::vec3 positionAt(float distance) const;
    glm::vec3 directionAt(float distance) const;  // unit tangent of the segment at that distance
    const std::vector<glm::vec3>& waypoints() const { return m_points; }

    // Shortest horizontal (XZ) distance from p to the polyline.
    float distanceTo(const glm::vec3& p) const;

    // Replaces each sharp interior corner with a curve (quadratic Bezier through
    // the corner, tangent to both segments) so the road and zombies turn smoothly.
    static std::vector<glm::vec3> roundCorners(const std::vector<glm::vec3>& points, float radius, int segments);

private:
    int segmentAt(float distance) const;

    std::vector<glm::vec3> m_points;
    std::vector<float> m_cumulative;  // distance from the start to each waypoint
    float m_length = 0.0f;
};
