#pragma once

#include "ofMain.h"
#include <array>

enum class NoiseDriver { displacement, midpoint };

enum class Lines { longitude, latitude, both };

struct WaveSettings {
    float wrap = 1.0f;              // Fraction of the pole-to-pole angular distance
    float latitudeDegrees = 0.0f;
    float longitudeDegrees = 0.0f;  // Zero faces the camera (+Z)
    float bend = 0.015f;             // Fraction of deformed edge length at peak noise
    float speed = 100.0f;             // Radians per second
    NoiseDriver noise = NoiseDriver::displacement;
    int segments = 512;
    Lines lines = Lines::latitude;
    bool caustics = true;
    int trailOpacity = 155;          // Maximum combined trace opacity (0-255)
    float trailStrength = 4.0f;    // Contribution of one trace before age-based fading
    float trailHalfLife = 1.5f;    // Seconds
};

class WaveMesh {
public:
    bool setup(const ofMesh & mesh, const std::filesystem::path & source, const WaveSettings & settings);
    const WaveSettings & options() const { return settings; }
    void cycleLines();
    void toggleCaustics();
    void adjustTrailOpacity(int delta);
    void update(float time, float violence, float amplitude, float spread, float pixelsPerUnit);
    void draw(float meshOpacity) const;

private:
    struct Edge {
        ofIndexType a, b;
        glm::vec3 normal;
        float coverage;
        float restLength;
        Lines family;
    };
    struct TrailSample {
        ofVbo lines;
        int count = 0;
        float time = 0;
    };
    void clearTrails();
    void sampleTrails(float time);
    void drawTrails() const;

    WaveSettings settings;
    std::vector<float> offsets;
    std::vector<glm::vec3> rest;
    std::vector<glm::vec3> vertices;
    std::vector<Edge> edges;
    ofVbo curves;
    std::vector<glm::vec3> lineVertices;
    int vertexCount = 0;
    static constexpr int trailRate = 24;
    std::array<TrailSample, 12> trails;
    std::int64_t lastTrailTick = -1;
    float renderTime = 0;
};
