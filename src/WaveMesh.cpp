#include "WaveMesh.h"
#include <assimp/Importer.hpp>
#include <assimp/postprocess.h>
#include <assimp/scene.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <set>

namespace {
float coverageAt(const glm::vec3 & direction, const glm::vec3 & center, float wrap) {
    if (wrap <= 0) return 0;
    if (wrap >= 1) return 1;
    const float angle = std::acos(glm::clamp(glm::dot(direction, center), -1.0f, 1.0f));
    const float radius = glm::pi<float>() * wrap;
    // Feather shrinks near both extremes so the endpoints of the control stay continuous.
    const float feather = glm::pi<float>() * std::min({0.08f, wrap, 1.0f - wrap});
    return 1.0f - glm::smoothstep(radius - feather, radius + feather, angle);
}

glm::vec3 unitOrZero(const glm::vec3 & v) {
    const float length = glm::length(v);
    return length > 1e-7f ? v / length : glm::vec3(0);
}
}

bool WaveMesh::setup(const ofMesh & mesh, const std::filesystem::path & source, const WaveSettings & options) {
    settings = options;
    rest = mesh.getVertices();
    vertices.resize(rest.size());
    edges.clear();
    curves.clear();
    vertexCount = 0;
    clearTrails();
    if (rest.empty()) return false;

    glm::vec3 lo = rest.front(), hi = lo;
    // Assimp can split a position at a flat face or UV seam. These copies move identically.
    std::map<std::array<float, 3>, ofIndexType> positions;
    std::vector<ofIndexType> welded;
    for (ofIndexType i = 0; i < rest.size(); ++i) {
        const auto & p = rest[i];
        lo = glm::min(lo, p);
        hi = glm::max(hi, p);
        welded.push_back(positions.emplace(std::array{p.x, p.y, p.z}, i).first->second);
    }

    const glm::vec3 center = (lo + hi) * 0.5f;
    const glm::vec3 radii = glm::max((hi - lo) * 0.5f, glm::vec3(1e-7f));
    const float lat = glm::radians(settings.latitudeDegrees);
    const float lon = glm::radians(settings.longitudeDegrees);
    const glm::vec3 pole(std::cos(lat) * std::sin(lon), std::sin(lat), std::cos(lat) * std::cos(lon));

    std::vector<glm::vec3> normals(rest.size(), glm::vec3(0));
    const auto & indices = mesh.getIndices();
    for (size_t i = 0; i + 2 < indices.size(); i += 3) {
        const std::array corners{welded[indices[i]], welded[indices[i + 1]], welded[indices[i + 2]]};
        const auto normal = glm::cross(rest[corners[1]] - rest[corners[0]], rest[corners[2]] - rest[corners[0]]);
        for (auto index : corners) normals[index] += normal;
    }
    for (auto & n : normals) n = unitOrZero(n);

    // Read polygon boundaries before triangulation, in the same coordinates as the model.
    Assimp::Importer importer;
    const aiScene * scene = importer.ReadFile(source.string(), aiProcess_ConvertToLeftHanded | aiProcess_JoinIdenticalVertices);
    if (!scene || !scene->HasMeshes()) return false;
    const aiMesh & polygons = *scene->mMeshes[0];
    std::vector<ofIndexType> sourceIndices(polygons.mNumVertices);
    for (unsigned i = 0; i < polygons.mNumVertices; ++i) {
        const auto & p = polygons.mVertices[i];
        const auto found = positions.find({p.x, p.y, p.z});
        if (found == positions.end()) return false;
        sourceIndices[i] = found->second;
    }
    std::set<std::pair<ofIndexType, ofIndexType>> pairs;
    for (unsigned i = 0; i < polygons.mNumFaces; ++i) {
        const auto & face = polygons.mFaces[i];
        for (unsigned j = 0; j < face.mNumIndices; ++j) {
            auto a = sourceIndices[face.mIndices[j]];
            auto b = sourceIndices[face.mIndices[(j + 1) % face.mNumIndices]];
            if (a != b) pairs.emplace(std::min(a, b), std::max(a, b));
        }
    }
    edges.reserve(pairs.size());
    for (const auto & [a, b] : pairs) {
        auto midpoint = (rest[a] + rest[b]) * 0.5f;
        const float weight = coverageAt(unitOrZero((midpoint - center) / radii), pole, settings.wrap);
        // Meridians share an azimuth. Every grid edge incident on a pole is a meridian.
        const auto u = (rest[a] - center) / radii;
        const auto v = (rest[b] - center) / radii;
        const float ru = std::hypot(u.x, u.z), rv = std::hypot(v.x, v.z);
        const bool meridian = std::min(ru, rv) < 1e-5f ||
            std::abs(u.x * v.z - u.z * v.x) < 1e-4f * ru * rv;
        edges.push_back({a, b, unitOrZero(normals[a] + normals[b]), weight, glm::distance(rest[a], rest[b]),
                         meridian ? Lines::longitude : Lines::latitude});
    }
    offsets.resize(settings.segments);
    const int stride = std::max(1, settings.segments / 16);
    const int maxSegments = (settings.segments + stride - 1) / stride;
    lineVertices.resize(edges.size() * 2 * maxSegments);
    if (!lineVertices.empty()) {
        curves.setVertexData(lineVertices.data(), static_cast<int>(lineVertices.size()), GL_STREAM_DRAW);
    }
    return !edges.empty();
}

void WaveMesh::cycleLines() {
    switch (settings.lines) {
        case Lines::longitude: settings.lines = Lines::latitude; break;
        case Lines::latitude: settings.lines = Lines::both; break;
        case Lines::both: settings.lines = Lines::longitude; break;
    }
    clearTrails();
}

void WaveMesh::toggleCaustics() {
    settings.caustics = !settings.caustics;
    clearTrails();
}

void WaveMesh::adjustTrailOpacity(int delta) {
    settings.trailOpacity = std::clamp(settings.trailOpacity + delta, 0, 255);
}

void WaveMesh::clearTrails() {
    for (auto & sample : trails) sample.count = 0;
    lastTrailTick = -1;
}

void WaveMesh::update(float time, float violence, float amplitude, float spread, float pixelsPerUnit) {
    const float noiseTime = time / spread;
    for (size_t i = 0; i < rest.size(); ++i) {
        auto p = rest[i];
        // Each axis samples the result of the preceding axis in the original piece.
        p.x += ofSignedNoise(p.x / violence, p.y / violence, p.z / violence, noiseTime) * amplitude;
        p.y += ofSignedNoise(p.z / violence, p.x / violence, p.y / violence, noiseTime) * amplitude;
        p.z += ofSignedNoise(p.y / violence, p.z / violence, p.x / violence, noiseTime) * amplitude;
        vertices[i] = p;
    }

    for (int j = 1; j < settings.segments; ++j) {
        const float t = float(j) / settings.segments;
        offsets[j] = 4 * t * (1 - t) * std::sin(glm::two_pi<float>() * t + time * settings.speed);
    }
    auto out = lineVertices.begin();
    for (const auto & edge : edges) {
        if (settings.lines != Lines::both && settings.lines != edge.family) continue;
        const auto & a = vertices[edge.a];
        const auto & b = vertices[edge.b];
        glm::vec3 previous = a;
        if (edge.coverage > 0) {
            const auto delta = b - a;
            float level;
            if (settings.noise == NoiseDriver::midpoint) {
                const auto p = (rest[edge.a] + rest[edge.b]) * (0.5f / violence);
                level = std::abs(ofSignedNoise(p.x, p.y, p.z, noiseTime));
            } else {
                const float distortion = glm::length(delta - (rest[edge.b] - rest[edge.a]));
                level = distortion / (distortion + edge.restLength);
            }
            const auto bend = glm::cross(edge.normal, delta) * (settings.bend * edge.coverage * level);
            const auto step = delta / float(settings.segments);
            // Skip subpixel detail. Keep the same sample positions as the full curve.
            const float bendPixels = glm::length(bend) * pixelsPerUnit;
            int samples = 1;
            if (bendPixels > 4) samples = 16;
            else if (bendPixels > 1) samples = 8;
            else if (bendPixels > 0.2f) samples = 4;
            const int stride = std::max(1, settings.segments / samples);
            for (int j = stride; j < settings.segments; j += stride) {
                *out++ = previous;
                previous = a + step * float(j) + bend * offsets[j];
                *out++ = previous;
            }
        }
        *out++ = previous;
        *out++ = b;
    }
    vertexCount = static_cast<int>(out - lineVertices.begin());
    if (vertexCount > 0) curves.updateVertexData(lineVertices.data(), vertexCount);
    renderTime = time;
    if (settings.caustics) sampleTrails(time);
}

void WaveMesh::sampleTrails(float time) {
    // Use simulation time so offline exports and live frames share the same decay.
    const auto tick = static_cast<std::int64_t>(std::floor(double(time) * trailRate + 1e-5));
    if (tick == lastTrailTick) return;
    lastTrailTick = tick;
    auto & sample = trails[tick % trails.size()];
    sample.count = vertexCount;
    sample.time = time;
    if (sample.count) sample.lines.setVertexData(lineVertices.data(), sample.count, GL_STREAM_DRAW);
}

void WaveMesh::drawTrails() const {
    if (settings.trailOpacity <= 0) return;
    const float lifetime = float(trails.size()) / trailRate;
    const float halfLife = std::max(settings.trailHalfLife, 0.001f);
    const auto previousBlend = ofGetStyle().blendingMode;
    // Alpha blending toward a fixed gray on black caps the entire trace layer,
    // including pixels crossed by several lines in several samples.
    ofEnableBlendMode(OF_BLENDMODE_ALPHA);
    GLboolean depthWrites;
    glGetBooleanv(GL_DEPTH_WRITEMASK, &depthWrites);
    glDepthMask(GL_FALSE);
    for (const auto & sample : trails) {
        const float age = renderTime - sample.time;
        if (!sample.count || age <= 0 || age >= lifetime) continue;
        // Ease samples in and out between captures to avoid a visible sampling pulse.
        const float envelope = std::min({1.0f, age * trailRate, (lifetime - age) * trailRate});
        const float weight = std::exp2(-age / halfLife) * envelope;
        const float alpha = 255.0f * settings.trailStrength * weight;
        if (alpha < 1) continue;
        ofSetColor(settings.trailOpacity, ofClamp(alpha, 0, 255));
        ofPushMatrix();
        ofScale(std::exp(0.10f * age));
        sample.lines.draw(GL_LINES, 0, sample.count);
        ofPopMatrix();
    }
    glDepthMask(depthWrites);
    ofEnableBlendMode(previousBlend);
}

void WaveMesh::draw(float meshOpacity) const {
    if (settings.caustics) drawTrails();
    ofSetColor(255, 255, 255, meshOpacity);
    if (vertexCount > 0) curves.draw(GL_LINES, 0, vertexCount);
}
