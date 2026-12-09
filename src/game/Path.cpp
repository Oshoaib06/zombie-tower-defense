#include "game/Path.h"

#include <algorithm>
#include <limits>
#include <stdexcept>

Path::Path(std::vector<glm::vec3> waypoints) {
    // Drop duplicate points: zero-length segments have no direction.
    for (const glm::vec3& p : waypoints)
        if (m_points.empty() || glm::length(p - m_points.back()) > 1e-4f) m_points.push_back(p);
    if (m_points.size() < 2) throw std::runtime_error("Path needs at least two waypoints");
    m_cumulative.resize(m_points.size());
    m_cumulative[0] = 0.0f;
    for (size_t i = 1; i < m_points.size(); ++i) {
        m_cumulative[i] = m_cumulative[i - 1] + glm::length(m_points[i] - m_points[i - 1]);
    }
    m_length = m_cumulative.back();
}

int Path::segmentAt(float d) const {
    // First waypoint whose cumulative distance is > d; the segment starts one before it.
    const auto it = std::upper_bound(m_cumulative.begin(), m_cumulative.end(), d);
    int seg = static_cast<int>(it - m_cumulative.begin()) - 1;
    return std::clamp(seg, 0, static_cast<int>(m_points.size()) - 2);
}

glm::vec3 Path::positionAt(float d) const {
    d = std::clamp(d, 0.0f, m_length);
    const int s = segmentAt(d);
    const float segLen = m_cumulative[s + 1] - m_cumulative[s];
    const float t = segLen > 0.0f ? (d - m_cumulative[s]) / segLen : 0.0f;
    return glm::mix(m_points[s], m_points[s + 1], t);
}

glm::vec3 Path::directionAt(float d) const {
    const int s = segmentAt(std::clamp(d, 0.0f, m_length));
    return glm::normalize(m_points[s + 1] - m_points[s]);
}

std::vector<glm::vec3> Path::roundCorners(const std::vector<glm::vec3>& pts, float radius, int segments) {
    if (pts.size() < 3 || radius <= 0.0f) return pts;
    std::vector<glm::vec3> out;
    out.push_back(pts.front());
    for (size_t i = 1; i + 1 < pts.size(); ++i) {
        const glm::vec3 a = pts[i - 1], p = pts[i], b = pts[i + 1];
        // Cut back from the corner by `radius` along both segments (never more
        // than half a segment, so neighboring corners can't overlap).
        const float cutIn = std::min(radius, glm::length(p - a) * 0.5f);
        const float cutOut = std::min(radius, glm::length(b - p) * 0.5f);
        const glm::vec3 t0 = p - glm::normalize(p - a) * cutIn;   // curve start
        const glm::vec3 t1 = p + glm::normalize(b - p) * cutOut;  // curve end
        // Quadratic Bezier B(t) = (1-t)^2 t0 + 2(1-t)t p + t^2 t1: starts tangent
        // to the incoming segment and ends tangent to the outgoing one.
        for (int s = 0; s <= segments; ++s) {
            const float t = static_cast<float>(s) / segments;
            const float u = 1.0f - t;
            out.push_back(u * u * t0 + 2.0f * u * t * p + t * t * t1);
        }
    }
    out.push_back(pts.back());
    return out;
}

float Path::distanceTo(const glm::vec3& p) const {
    float best = std::numeric_limits<float>::max();
    const glm::vec2 q(p.x, p.z);
    for (size_t i = 0; i + 1 < m_points.size(); ++i) {
        const glm::vec2 a(m_points[i].x, m_points[i].z);
        const glm::vec2 b(m_points[i + 1].x, m_points[i + 1].z);
        // Project q onto segment ab, clamp to the segment, measure the distance.
        const glm::vec2 ab = b - a;
        const float t = std::clamp(glm::dot(q - a, ab) / glm::dot(ab, ab), 0.0f, 1.0f);
        best = std::min(best, glm::length(q - (a + ab * t)));
    }
    return best;
}
