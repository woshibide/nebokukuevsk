#pragma once

#include "WaveMesh.h"
#include <cerrno>
#include <chrono>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <random>
#include <system_error>
#include <unistd.h>

struct MovieSettings {
    int seconds = 30, width = 2880, height = 2160, fps = 60;
};

struct Preset {
    WaveSettings waves;
    MovieSettings movie;
    bool pulseOpacity = true;
    float zoom = 1;
    uint32_t seed = 0;

    static std::filesystem::path takesDirectory() {
        return ofToDataPath("presets/takes", true);
    }

    static std::filesystem::path defaultPath() {
        const auto takes = takesDirectory();
        std::filesystem::path latest;
        if (std::filesystem::exists(takes)) {
            for (const auto & entry : std::filesystem::directory_iterator(takes)) {
                const auto & path = entry.path();
                if (path.extension() == ".json" && path.filename().string().rfind("take-", 0) == 0 &&
                    entry.is_regular_file() && path > latest) latest = path;
            }
        }
        if (!latest.empty()) return latest;
        const std::filesystem::path legacy = ofToDataPath("presets/saved.json", true);
        if (std::filesystem::exists(legacy)) return legacy;
        return ofToDataPath("presets/tuned.json", true);
    }

    ofJson json() const {
        const auto & w = waves;
        const auto lines = w.lines == Lines::both ? "both" : w.lines == Lines::latitude ? "latitude" : "longitude";
        return {
            {"version", 1}, {"seed", seed},
            {"waves", {{"wrap", w.wrap}, {"latitudeDegrees", w.latitudeDegrees}, {"longitudeDegrees", w.longitudeDegrees},
                       {"bend", w.bend}, {"speed", w.speed}, {"segments", w.segments},
                       {"noise", w.noise == NoiseDriver::midpoint ? "midpoint" : "displacement"}}},
            {"mesh", {{"lines", lines}, {"pulseOpacity", pulseOpacity}, {"zoom", zoom}}},
            {"traces", {{"enabled", w.caustics}, {"opacity", w.trailOpacity},
                        {"strength", w.trailStrength}, {"halfLife", w.trailHalfLife}}},
            {"movie", {{"seconds", movie.seconds}, {"width", movie.width}, {"height", movie.height}, {"fps", movie.fps}}}
        };
    }

    static Preset load(const std::filesystem::path & path) {
        std::ifstream input(path);
        if (!input) throw std::runtime_error("Cannot open preset: " + path.string());
        const ofJson j = ofJson::parse(input);
        auto number = [](const ofJson & group, const char * key, double low, double high, bool whole = false) {
            const auto & v = group.at(key);
            if (!v.is_number() || (whole && !v.is_number_integer()))
                throw std::runtime_error(std::string("Invalid numeric type for ") + key);
            const double n = v.get<double>();
            if (!std::isfinite(n) || n < low || n > high)
                throw std::runtime_error(std::string("Value out of range for ") + key);
            return n;
        };
        number(j, "version", 1, 1, true);
        Preset p;
        p.seed = j.at("seed").is_null() ? std::random_device{}() :
            static_cast<uint32_t>(number(j, "seed", 0, UINT32_MAX, true));

        const auto & waves = j.at("waves");
        auto & w = p.waves;
        constexpr double maxFloat = std::numeric_limits<float>::max();
        w.wrap = number(waves, "wrap", 0, 1);
        w.latitudeDegrees = number(waves, "latitudeDegrees", -90, 90);
        w.longitudeDegrees = number(waves, "longitudeDegrees", -360, 360);
        w.bend = number(waves, "bend", -maxFloat, maxFloat);
        w.speed = number(waves, "speed", -maxFloat, maxFloat);
        w.segments = number(waves, "segments", 1, 65536, true);
        const auto & driver = waves.at("noise");
        if (driver == "midpoint") w.noise = NoiseDriver::midpoint;
        else if (driver != "displacement") throw std::runtime_error("Invalid waves.noise");

        const auto & mesh = j.at("mesh");
        const auto & lines = mesh.at("lines");
        if (lines == "both") w.lines = Lines::both;
        else if (lines == "longitude") w.lines = Lines::longitude;
        else if (lines != "latitude") throw std::runtime_error("Invalid mesh.lines");
        p.pulseOpacity = mesh.at("pulseOpacity").get<bool>();
        p.zoom = number(mesh, "zoom", 0.1, 5);
        const auto & traces = j.at("traces");
        w.caustics = traces.at("enabled").get<bool>();
        w.trailOpacity = number(traces, "opacity", 0, 255, true);
        w.trailStrength = number(traces, "strength", 0, maxFloat);
        w.trailHalfLife = number(traces, "halfLife", 0.001, maxFloat);

        const auto & movie = j.at("movie");
        auto & m = p.movie;
        m.fps = number(movie, "fps", 1, 120, true);
        if (120 % m.fps) throw std::runtime_error("Movie fps must divide 120");
        m.seconds = number(movie, "seconds", 1, INT_MAX / m.fps, true);
        m.width = number(movie, "width", 2, 16384, true);
        m.height = number(movie, "height", 2, 16384, true);
        if (m.width % 2 || m.height % 2) throw std::runtime_error("Movie dimensions must be even for H.264");
        return p;
    }

    std::filesystem::path save() const {
        const auto takes = takesDirectory();
        std::filesystem::create_directories(takes);
        std::string temp = (takes / ".saving-XXXXXX").string();
        const int fd = mkstemp(temp.data());
        if (fd < 0) throw std::system_error(errno, std::generic_category(), "Create queued preset");
        close(fd);
        try {
            std::ofstream output;
            output.exceptions(std::ios::failbit | std::ios::badbit);
            output.open(temp);
            output << json().dump(2) << '\n';
            output.close();

            using namespace std::chrono;
            auto id = duration_cast<microseconds>(system_clock::now().time_since_epoch()).count();
            for (;; ++id) {
                const auto path = takes / ("take-" + std::to_string(id) + ".json");
                std::error_code error;
                std::filesystem::create_hard_link(temp, path, error);
                if (error == std::errc::file_exists) continue;
                if (error) throw std::filesystem::filesystem_error("Queue preset", path, error);
                std::filesystem::remove(temp, error);
                return path;
            }
        } catch (...) {
            std::error_code ignored;
            std::filesystem::remove(temp, ignored);
            throw;
        }
    }
};
