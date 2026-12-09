#include "game/MapAgent.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>

#include "game/Config.h"

namespace {
constexpr float kCryptX = -23.0f;   // road start (crypt door, outside the fence)
constexpr float kGateX = 15.6f;     // road end (gate in the wall)
constexpr float kBound = 12.5f;     // road corners stay within this
constexpr float kClearance = 4.0f;  // minimum gap between two stretches of road
constexpr float kMinSegment = 3.4f;
constexpr float kMaxTurnDeg = 105.0f;

float segmentDistance(const glm::vec2& p, const glm::vec2& a, const glm::vec2& b) {
    const glm::vec2 ab = b - a;
    const float len2 = glm::dot(ab, ab);
    const float t = len2 > 0.0f ? std::clamp(glm::dot(p - a, ab) / len2, 0.0f, 1.0f) : 0.0f;
    return glm::length(p - (a + ab * t));
}

float polylineDistance(const glm::vec2& p, const std::vector<glm::vec2>& line) {
    float best = std::numeric_limits<float>::max();
    for (size_t i = 0; i + 1 < line.size(); ++i) best = std::min(best, segmentDistance(p, line[i], line[i + 1]));
    return best;
}

float cross2(const glm::vec2& a, const glm::vec2& b) { return a.x * b.y - a.y * b.x; }

bool segmentsCross(const glm::vec2& a, const glm::vec2& b, const glm::vec2& c, const glm::vec2& d) {
    const float s1 = cross2(b - a, c - a), s2 = cross2(b - a, d - a);
    const float s3 = cross2(d - c, a - c), s4 = cross2(d - c, b - c);
    return s1 * s2 < 0.0f && s3 * s4 < 0.0f;
}

// Points every `step` units along a polyline.
std::vector<glm::vec2> resample(const std::vector<glm::vec2>& line, float step) {
    std::vector<glm::vec2> out;
    for (size_t i = 0; i + 1 < line.size(); ++i) {
        const float len = glm::length(line[i + 1] - line[i]);
        const int n = std::max(1, static_cast<int>(len / step));
        for (int k = 0; k < n; ++k) out.push_back(glm::mix(line[i], line[i + 1], static_cast<float>(k) / n));
    }
    out.push_back(line.back());
    return out;
}

float length(const std::vector<glm::vec2>& line) {
    float sum = 0.0f;
    for (size_t i = 0; i + 1 < line.size(); ++i) sum += glm::length(line[i + 1] - line[i]);
    return sum;
}

// Hard rules every road must satisfy.
bool isValidRoad(const std::vector<glm::vec2>& r) {
    for (size_t i = 1; i + 1 < r.size(); ++i) {
        if (std::abs(r[i].x) > kBound || std::abs(r[i].y) > kBound - 1.0f) return false;
    }
    for (size_t i = 0; i + 1 < r.size(); ++i) {
        if (glm::length(r[i + 1] - r[i]) < kMinSegment) return false;
        if (i + 2 < r.size()) {
            const glm::vec2 a = glm::normalize(r[i + 1] - r[i]), b = glm::normalize(r[i + 2] - r[i + 1]);
            if (glm::dot(a, b) < std::cos(glm::radians(kMaxTurnDeg))) return false;  // no hairpins
        }
        // Stretches that are not neighbors must stay apart (and never cross).
        for (size_t j = i + 2; j + 1 < r.size(); ++j) {
            if (segmentsCross(r[i], r[i + 1], r[j], r[j + 1])) return false;
            const float d = std::min({segmentDistance(r[i], r[j], r[j + 1]), segmentDistance(r[i + 1], r[j], r[j + 1]),
                                      segmentDistance(r[j], r[i], r[i + 1]), segmentDistance(r[j + 1], r[i], r[i + 1])});
            if (d < kClearance) return false;
        }
    }
    return true;
}

struct RoadReport {
    float score = -1e9f;
    float length = 0.0f;
    int bends = 0;
    int strongSpots = 0;  // places from which a tower covers a lot of road
};

// Soft goals: what makes a road interesting to defend.
RoadReport evaluate(const std::vector<glm::vec2>& road, float wantedLength, const std::vector<glm::vec2>* previous) {
    RoadReport rep;
    rep.length = length(road);
    rep.bends = static_cast<int>(road.size()) - 2;

    const std::vector<glm::vec2> samples = resample(road, 1.0f);
    for (float x = -13.0f; x <= 13.0f; x += 2.0f) {
        for (float z = -13.0f; z <= 13.0f; z += 2.0f) {
            const glm::vec2 p(x, z);
            if (polylineDistance(p, road) < 1.6f) continue;
            int covered = 0;
            for (const glm::vec2& s : samples) covered += glm::dot(s - p, s - p) < 25.0f;
            if (covered >= 13) ++rep.strongSpots;
        }
    }

    // Reward slanted stretches (a purely square road looks mechanical) and
    // using the whole field.
    int slanted = 0;
    float minZ = 0.0f, maxZ = 0.0f;
    for (size_t i = 1; i + 2 < road.size(); ++i) {
        const glm::vec2 d = glm::normalize(road[i + 1] - road[i]);
        if (std::min(std::abs(d.x), std::abs(d.y)) > 0.2f) ++slanted;
    }
    for (const glm::vec2& p : road) {
        minZ = std::min(minZ, p.y);
        maxZ = std::max(maxZ, p.y);
    }

    float novelty = 6.0f;
    if (previous) {
        float sum = 0.0f;
        for (const glm::vec2& s : samples) sum += polylineDistance(s, *previous);
        novelty = std::min(6.0f, sum / static_cast<float>(samples.size()));
    }

    rep.score = 60.0f - std::abs(rep.length - wantedLength) * 1.2f + std::min(rep.strongSpots, 30) * 0.7f +
                std::min(rep.bends, 11) * 2.0f + std::min(slanted, 5) * 2.5f + (maxZ - minZ) * 0.8f + novelty * 3.0f;
    return rep;
}

const char* kBiomeNames[kBiomeCount] = {"meadow", "autumn forest", "frozen tundra", "desert", "swamp", "volcanic waste"};

std::string format(const char* fmt, double a = 0, double b = 0, double c = 0, double d = 0) {
    char buf[160];
    std::snprintf(buf, sizeof(buf), fmt, a, b, c, d);
    return buf;
}
}  // namespace

float WorldPlan::waterDistance(const glm::vec2& p) const {
    float best = 1000.0f;
    // A little wobble so shores are not perfect circles and straight lines.
    const float wobble = 0.28f * std::sin(p.x * 1.3f + seed % 7) * std::cos(p.y * 1.1f) +
                         0.18f * std::sin((p.x + p.y) * 2.1f);
    if (!river.empty()) best = polylineDistance(p, river) - riverWidth * 0.5f + wobble;
    for (const Blob& b : ponds) best = std::min(best, glm::length(p - b.center) - b.radius + wobble);
    return best;
}

float MapAgent::random(float a, float b) { return std::uniform_real_distribution<float>(a, b)(m_rng); }
int MapAgent::randomInt(int a, int b) { return std::uniform_int_distribution<int>(a, b)(m_rng); }

WorldPlan MapAgent::design(const WorldPlan* previous) {
    WorldPlan plan;
    plan.seed = static_cast<unsigned>(m_rng() % 100000u);
    plan.log.push_back(previous ? "Observe: last map was a " + std::string(kBiomeNames[static_cast<int>(previous->biome)]) +
                                      ", so change it"
                                : format("Observe: new run, world seed %.0f", plan.seed));
    chooseTheme(plan, previous);
    designRoad(plan, previous);
    designWater(plan);
    placeObstacles(plan);
    verify(plan);

    // Finally decide which way the zombies attack from (rotate the world 180 degrees).
    plan.flipped = previous ? !previous->flipped && chance(0.7f) : chance(0.4f);
    if (plan.flipped) {
        for (glm::vec2& p : plan.road) p = -p;
        for (glm::vec2& p : plan.river) p = -p;
        for (Blob& b : plan.ponds) b.center = -b.center;
        for (Obstacle& o : plan.obstacles) o.center = -o.center;
    }
    plan.log.push_back(plan.flipped ? "Attack: zombies come from the EAST" : "Attack: zombies come from the WEST");
    return plan;
}

void MapAgent::chooseTheme(WorldPlan& plan, const WorldPlan* previous) {
    // Prefer a biome not seen yet this run.
    if (static_cast<int>(m_visited.size()) >= kBiomeCount) m_visited.clear();
    std::vector<Biome> options;
    for (int i = 0; i < kBiomeCount; ++i) {
        const Biome b = static_cast<Biome>(i);
        const bool used = std::find(m_visited.begin(), m_visited.end(), b) != m_visited.end();
        if (!used && !(previous && previous->biome == b)) options.push_back(b);
    }
    if (options.empty()) options.push_back(Biome::Meadow);
    plan.biome = options[static_cast<size_t>(randomInt(0, static_cast<int>(options.size()) - 1))];
    m_visited.push_back(plan.biome);

    auto jitter = [&](glm::vec3 c, float k = 0.12f) {
        const float v = random(1.0f - k, 1.0f + k);
        return glm::vec3(c.r * v * random(0.94f, 1.06f), c.g * v, c.b * v * random(0.94f, 1.06f));
    };
    auto set = [&](glm::vec3 ground, glm::vec3 alt, glm::vec3 shore, glm::vec3 rock, glm::vec3 foliage, glm::vec3 foliage2) {
        plan.ground = jitter(ground);
        plan.groundAlt = jitter(alt);
        plan.shore = jitter(shore);
        plan.rock = jitter(rock);
        plan.foliage = jitter(foliage);
        plan.foliageAlt = jitter(foliage2);
    };
    plan.sunAzimuth = random(15.0f, 75.0f);

    const char* first[3] = {};
    const char* second[3] = {};
    switch (plan.biome) {
        case Biome::Autumn:
            set({0.42f, 0.30f, 0.08f}, {0.46f, 0.20f, 0.05f}, {0.36f, 0.26f, 0.16f}, {0.34f, 0.30f, 0.28f},
                {0.78f, 0.30f, 0.04f}, {0.85f, 0.58f, 0.06f});
            plan.peak = {0.55f, 0.35f, 0.18f};
            plan.roadTint = {0.90f, 0.80f, 0.72f};
            plan.liquidShallow = {0.16f, 0.30f, 0.30f};
            plan.liquidDeep = {0.04f, 0.10f, 0.12f};
            plan.mountainHeight = random(6.0f, 10.0f);
            plan.sunElevation = random(22.0f, 34.0f);
            plan.sunColor = {1.15f, 0.82f, 0.58f};
            plan.ambient = {0.34f, 0.28f, 0.30f};
            plan.fog = {0.80f, 0.62f, 0.50f};
            plan.sky = {1.05f, 0.82f, 0.68f};
            plan.weather = Weather::Leaves;
            first[0] = "Amber"; first[1] = "Rustwood"; first[2] = "Harvest";
            second[0] = "Hollow"; second[1] = "Vale"; second[2] = "Thicket";
            break;
        case Biome::Tundra:
            set({0.70f, 0.76f, 0.84f}, {0.52f, 0.62f, 0.72f}, {0.50f, 0.58f, 0.68f}, {0.30f, 0.34f, 0.42f},
                {0.12f, 0.27f, 0.28f}, {0.60f, 0.72f, 0.80f});
            plan.peak = {0.92f, 0.95f, 1.0f};
            plan.snowLine = 3.0f;
            plan.liquid = Liquid::Ice;
            plan.roadTint = {0.80f, 0.90f, 1.10f};
            plan.liquidShallow = {0.45f, 0.70f, 0.85f};
            plan.liquidDeep = {0.12f, 0.30f, 0.50f};
            plan.mountainHeight = random(10.0f, 15.0f);
            plan.sunElevation = random(26.0f, 38.0f);
            plan.sunColor = {0.82f, 0.88f, 1.0f};
            plan.ambient = {0.30f, 0.36f, 0.48f};
            plan.fog = {0.72f, 0.80f, 0.92f};
            plan.sky = {0.85f, 0.92f, 1.1f};
            plan.weather = Weather::Snow;
            first[0] = "Frostbite"; first[1] = "Rime"; first[2] = "Whiteout";
            second[0] = "Pass"; second[1] = "Reach"; second[2] = "Basin";
            break;
        case Biome::Desert:
            set({0.78f, 0.56f, 0.28f}, {0.70f, 0.44f, 0.20f}, {0.55f, 0.42f, 0.24f}, {0.58f, 0.28f, 0.14f},
                {0.22f, 0.42f, 0.14f}, {0.45f, 0.50f, 0.15f});
            plan.peak = {0.82f, 0.55f, 0.32f};
            plan.roadTint = {0.85f, 0.66f, 0.48f};
            plan.liquidShallow = {0.10f, 0.50f, 0.48f};
            plan.liquidDeep = {0.02f, 0.18f, 0.24f};
            plan.mountainHeight = random(7.0f, 11.0f);
            plan.sunElevation = random(45.0f, 62.0f);
            plan.sunColor = {1.12f, 0.96f, 0.76f};
            plan.ambient = {0.34f, 0.30f, 0.28f};
            plan.fog = {0.92f, 0.76f, 0.54f};
            plan.sky = {1.05f, 0.94f, 0.80f};
            plan.weather = Weather::Dust;
            first[0] = "Scorched"; first[1] = "Sunken"; first[2] = "Mirage";
            second[0] = "Dunes"; second[1] = "Canyon"; second[2] = "Oasis";
            break;
        case Biome::Swamp:
            set({0.24f, 0.36f, 0.14f}, {0.34f, 0.30f, 0.13f}, {0.30f, 0.24f, 0.13f}, {0.34f, 0.37f, 0.31f},
                {0.26f, 0.44f, 0.15f}, {0.50f, 0.52f, 0.18f});
            plan.peak = {0.20f, 0.26f, 0.18f};
            plan.liquid = Liquid::Murk;
            plan.roadTint = {0.62f, 0.58f, 0.46f};
            plan.liquidShallow = {0.18f, 0.28f, 0.06f};
            plan.liquidDeep = {0.04f, 0.08f, 0.03f};
            plan.mountainHeight = random(3.0f, 5.0f);
            plan.sunElevation = random(32.0f, 44.0f);
            plan.sunColor = {1.05f, 1.12f, 0.82f};
            plan.ambient = {0.46f, 0.56f, 0.46f};
            plan.fog = {0.46f, 0.58f, 0.42f};
            plan.sky = {0.70f, 0.86f, 0.66f};
            plan.weather = Weather::Fireflies;
            first[0] = "Rotting"; first[1] = "Blackwater"; first[2] = "Witchlight";
            second[0] = "Mire"; second[1] = "Fen"; second[2] = "Bog";
            break;
        case Biome::Volcanic:
            set({0.19f, 0.15f, 0.15f}, {0.32f, 0.18f, 0.13f}, {0.09f, 0.05f, 0.04f}, {0.14f, 0.11f, 0.12f},
                {0.10f, 0.07f, 0.06f}, {0.35f, 0.10f, 0.05f});
            plan.peak = {0.30f, 0.16f, 0.12f};
            plan.liquid = Liquid::Lava;
            plan.roadTint = {0.55f, 0.44f, 0.42f};
            plan.liquidShallow = {3.2f, 1.0f, 0.08f};
            plan.liquidDeep = {0.55f, 0.04f, 0.01f};
            plan.mountainHeight = random(11.0f, 16.0f);
            plan.sunElevation = random(30.0f, 45.0f);
            plan.sunColor = {1.2f, 0.90f, 0.76f};
            plan.ambient = {0.48f, 0.36f, 0.37f};
            plan.fog = {0.30f, 0.14f, 0.10f};
            plan.sky = {0.75f, 0.35f, 0.28f};
            plan.weather = Weather::Embers;
            first[0] = "Ashen"; first[1] = "Cinder"; first[2] = "Molten";
            second[0] = "Caldera"; second[1] = "Wastes"; second[2] = "Rift";
            break;
        default:
            set({0.20f, 0.46f, 0.10f}, {0.34f, 0.50f, 0.10f}, {0.62f, 0.52f, 0.30f}, {0.42f, 0.41f, 0.38f},
                {0.13f, 0.36f, 0.12f}, {0.34f, 0.55f, 0.14f});
            plan.peak = {0.60f, 0.64f, 0.52f};
            plan.liquidShallow = {0.12f, 0.46f, 0.62f};
            plan.liquidDeep = {0.02f, 0.16f, 0.34f};
            plan.mountainHeight = random(6.0f, 11.0f);
            plan.sunElevation = random(36.0f, 55.0f);
            plan.sunColor = {1.0f, 0.95f, 0.84f};
            plan.ambient = {0.30f, 0.33f, 0.40f};
            plan.fog = {0.72f, 0.82f, 0.92f};
            plan.sky = {1.0f, 1.0f, 1.0f};
            plan.weather = Weather::Pollen;
            first[0] = "Greenfield"; first[1] = "Bramble"; first[2] = "Mossgrave";
            second[0] = "Crossing"; second[1] = "Hollow"; second[2] = "Downs";
            break;
    }
    plan.name = std::string(first[randomInt(0, 2)]) + " " + second[randomInt(0, 2)];
    plan.log.push_back("Theme: " + std::string(kBiomeNames[static_cast<int>(plan.biome)]) + " called \"" + plan.name + "\"");
}

// A random self-avoiding walk on a coarse, irregularly spaced lattice from the
// west column to the east column: a rough but always sensible first draft.
std::vector<glm::vec2> MapAgent::proposeRoad() {
    constexpr int kN = 5;
    float xs[kN], zs[kN];
    for (int i = 0; i < kN; ++i) {
        xs[i] = (i - 2) * 5.4f + random(-0.6f, 0.6f);
        zs[i] = (i - 2) * 5.2f + random(-0.6f, 0.6f);
    }
    for (int attempt = 0; attempt < 200; ++attempt) {
        const int wanted = randomInt(10, 16);
        std::vector<glm::ivec2> nodes{{0, randomInt(0, kN - 1)}};
        while (static_cast<int>(nodes.size()) < 17) {
            const glm::ivec2 cur = nodes.back();
            if (cur.x == kN - 1 && static_cast<int>(nodes.size()) >= wanted) break;
            std::vector<glm::ivec2> next;
            for (const glm::ivec2 step : {glm::ivec2(1, 0), glm::ivec2(-1, 0), glm::ivec2(0, 1), glm::ivec2(0, -1)}) {
                const glm::ivec2 n = cur + step;
                if (n.x < 0 || n.y < 0 || n.x >= kN || n.y >= kN) continue;
                bool touches = false;
                for (size_t i = 0; i + 1 < nodes.size(); ++i)
                    touches |= std::abs(nodes[i].x - n.x) + std::abs(nodes[i].y - n.y) <= 1;
                if (!touches) next.push_back(n);
            }
            if (next.empty()) break;
            nodes.push_back(next[static_cast<size_t>(randomInt(0, static_cast<int>(next.size()) - 1))]);
        }
        if (nodes.back().x != kN - 1 || nodes.size() < 9) continue;

        // Keep only the corners.
        std::vector<glm::vec2> road{{kCryptX, zs[nodes.front().y]}};
        for (size_t i = 0; i < nodes.size(); ++i) {
            const bool corner = i > 0 && i + 1 < nodes.size() && nodes[i] - nodes[i - 1] != nodes[i + 1] - nodes[i];
            const bool entry = i == 0 && nodes.size() > 1 && nodes[1].y != nodes[0].y;
            const bool exit = i + 1 == nodes.size() && i > 0 && nodes[i - 1].y != nodes[i].y;
            if (corner || entry || exit) road.push_back({xs[nodes[i].x], zs[nodes[i].y]});
        }
        road.push_back({kGateX, zs[nodes.back().y]});
        if (isValidRoad(road)) return road;
    }
    return Config::fallbackPath;
}

// Small change: move one corner, keeping the first and last stretch level.
void MapAgent::mutateRoad(std::vector<glm::vec2>& road) {
    if (road.size() < 4) return;
    const int i = randomInt(1, static_cast<int>(road.size()) - 2);
    road[static_cast<size_t>(i)] += glm::vec2(random(-1.8f, 1.8f), random(-1.8f, 1.8f));
    road.front().y = road[1].y;
    road.back().y = road[road.size() - 2].y;
}

void MapAgent::designRoad(WorldPlan& plan, const WorldPlan* previous) {
    const float wanted = random(70.0f, 88.0f);
    std::vector<glm::vec2> before;
    if (previous) {
        before = previous->road;
        if (previous->flipped)
            for (glm::vec2& p : before) p = -p;
    }
    const std::vector<glm::vec2>* prev = previous ? &before : nullptr;

    struct Candidate {
        std::vector<glm::vec2> road;
        RoadReport report;
    };
    constexpr int kDrafts = 60, kKept = 5, kSteps = 220;
    std::vector<Candidate> drafts;
    for (int i = 0; i < kDrafts; ++i) {
        Candidate c{proposeRoad(), {}};
        c.report = evaluate(c.road, wanted, prev);
        drafts.push_back(std::move(c));
    }
    std::sort(drafts.begin(), drafts.end(), [](const Candidate& a, const Candidate& b) { return a.report.score > b.report.score; });
    const float firstScore = drafts.front().report.score;

    Candidate best = drafts.front();
    int accepted = 0;
    for (int k = 0; k < kKept; ++k) {
        Candidate cur = drafts[static_cast<size_t>(k)];
        for (int step = 0; step < kSteps; ++step) {
            Candidate next{cur.road, {}};
            mutateRoad(next.road);
            if (!isValidRoad(next.road)) continue;
            next.report = evaluate(next.road, wanted, prev);
            if (next.report.score > cur.report.score) {
                cur = std::move(next);
                ++accepted;
            }
        }
        if (cur.report.score > best.report.score) best = cur;
    }
    plan.road = best.road;
    plan.log.push_back(format("Road: drafted %.0f layouts (best score %.0f)", kDrafts, firstScore));
    plan.log.push_back(format("Road: %.0f improvements kept, score now %.0f", accepted, best.report.score));
    plan.log.push_back(format("Road: %.0f m, %.0f bends, %.0f strong tower spots", best.report.length, best.report.bends,
                              best.report.strongSpots));
}

void MapAgent::designWater(WorldPlan& plan) {
    const float riverOdds[kBiomeCount] = {0.75f, 0.65f, 0.7f, 0.35f, 0.7f, 0.8f};
    const std::string liquid = plan.liquid == Liquid::Lava ? "lava" : plan.liquid == Liquid::Ice ? "ice" : "water";
    const std::vector<glm::vec2> roadSamples = resample(plan.road, 0.4f);

    if (chance(riverOdds[static_cast<int>(plan.biome)])) {
        int rejected = 0;
        for (int attempt = 0; attempt < 120 && plan.river.empty(); ++attempt) {
            WorldPlan test = plan;
            const float x0 = random(-8.0f, 8.0f), amp = random(0.8f, 2.8f), freq = random(0.12f, 0.24f), phase = random(0.0f, 6.3f);
            const float slant = random(-0.12f, 0.12f);
            for (float z = -70.0f; z <= 70.0f; z += 3.5f) test.river.push_back({x0 + amp * std::sin(z * freq + phase) + slant * z, z});
            test.riverWidth = random(2.0f, 3.0f);

            // Walk along the road and measure every stretch that is over the river.
            int bridges = 0;
            float run = 0.0f, longest = 0.0f;
            bool nearEnds = false;
            for (const glm::vec2& p : roadSamples) {
                const float d = test.waterDistance(p);
                if (d < 1.0f && (p.x > 12.0f || p.x < -13.0f)) nearEnds = true;
                if (d < 0.4f) {
                    if (run == 0.0f) ++bridges;
                    run += 0.4f;
                    longest = std::max(longest, run);
                } else {
                    run = 0.0f;
                }
            }
            if (bridges >= 1 && bridges <= 3 && longest <= test.riverWidth + 2.6f && !nearEnds) {
                plan.river = test.river;
                plan.riverWidth = test.riverWidth;
                plan.log.push_back("Water: " + liquid + format(" river with %.0f bridge(s), rejected %.0f bad routes", bridges, rejected));
            } else {
                ++rejected;
            }
        }
        if (plan.river.empty()) plan.log.push_back("Water: no river fits this road, skipping it");
    }

    // Lakes go in the biggest gaps the road leaves.
    const int wanted = plan.river.empty() ? randomInt(2, 3) : randomInt(0, 2);
    int placed = 0;
    for (int attempt = 0; attempt < 400 && placed < wanted; ++attempt) {
        const glm::vec2 c(random(-12.0f, 12.0f), random(-12.0f, 12.0f));
        const float room = std::min(polylineDistance(c, plan.road) - 3.2f, plan.waterDistance(c) - 1.5f);
        const float radius = std::min(room, random(1.6f, 2.8f));
        if (radius < 1.5f) continue;
        plan.ponds.push_back({c, radius});
        ++placed;
    }
    if (placed) plan.log.push_back("Water: " + format("dug %.0f lake(s) of ", placed) + liquid + " in empty ground");
}

void MapAgent::placeObstacles(WorldPlan& plan) {
    using Kind = Obstacle::Kind;
    const int wanted = randomInt(5, 8);
    for (int attempt = 0; attempt < 600 && static_cast<int>(plan.obstacles.size()) < wanted; ++attempt) {
        const glm::vec2 c(random(-13.0f, 13.0f), random(-13.0f, 13.0f));
        const float radius = random(0.8f, 1.7f);
        if (polylineDistance(c, plan.road) < radius + 2.4f) continue;  // keep the roadside free for towers
        if (plan.waterDistance(c) < radius + 0.6f) continue;
        bool crowded = glm::length(c - plan.road.back()) < 4.0f;
        for (const Obstacle& o : plan.obstacles) crowded |= glm::length(c - o.center) < radius + o.radius + 2.0f;
        if (crowded) continue;
        const Kind kind = static_cast<Kind>(randomInt(0, 4));
        plan.obstacles.push_back({kind, c, radius});
    }
    plan.log.push_back(format("Features: placed %.0f landmarks off the roadside", static_cast<double>(plan.obstacles.size())));
}

void MapAgent::verify(WorldPlan& plan) {
    // Count cells next to the road where a tower can actually stand.
    auto countSpots = [&] {
        int n = 0;
        for (float x = -14.5f; x < 15.0f; x += 1.0f) {
            for (float z = -14.5f; z < 15.0f; z += 1.0f) {
                const float road = polylineDistance({x, z}, plan.road);
                if (road < 1.5f || road > 4.0f || plan.waterDistance({x, z}) < 0.5f) continue;
                bool blocked = false;
                for (const Obstacle& o : plan.obstacles) blocked |= glm::length(glm::vec2(x, z) - o.center) < o.radius + 0.4f;
                n += !blocked;
            }
        }
        return n;
    };
    int spots = countSpots();
    while (spots < 110 && (!plan.ponds.empty() || !plan.obstacles.empty())) {
        if (!plan.ponds.empty()) plan.ponds.pop_back();
        else plan.obstacles.pop_back();
        spots = countSpots();
        plan.log.push_back("Verify: too cramped, removing a feature");
    }
    plan.log.push_back(format("Verify: %.0f tower cells beside the road - approved", spots));
}
