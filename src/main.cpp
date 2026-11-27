#include "ofApp.h"
#include "ofAppGLFWWindow.h"

#include <charconv>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <optional>
#include <string_view>

int run(int argc, char ** argv) {
    ofGLFWWindowSettings window;
    window.setSize(1024, 768);
    window.windowMode = OF_FULLSCREEN;
    std::filesystem::path presetPath;
    bool printPreset = false;
    bool printSize = false;
    std::optional<float> wrap;
    std::optional<NoiseDriver> noise;
    MovieExport movie;
    for (int i = 1; i < argc; ++i) {
        std::string_view arg = argv[i];
        if (arg == "--windowed") {
            window.windowMode = OF_WINDOW;
        } else if (arg == "--preset" && i + 1 < argc) {
            presetPath = std::filesystem::absolute(argv[++i]);
        } else if (arg == "--render-info") {
            printSize = true;
        } else if (arg == "--print-preset") {
            printPreset = true;
        } else if (arg == "--render" && i + 3 < argc) {
            std::string_view count = argv[++i];
            const auto end = count.data() + count.size();
            const auto result = std::from_chars(count.data(), end, movie.frames);
            if (result.ec != std::errc{} || result.ptr != end || movie.frames <= 0) {
                std::cerr << "--render expects a positive frame count\n";
                return EXIT_FAILURE;
            }
            movie.pixels = argv[++i];
            movie.controls = argv[++i];
            window.windowMode = OF_WINDOW;
            window.visible = false;
        } else if (arg == "--wrap" && i + 1 < argc) {
            char * end = nullptr;
            const char * value = argv[++i];
            const float parsed = std::strtof(value, &end);
            if (end == value || *end || !std::isfinite(parsed) || parsed < 0 || parsed > 1) {
                std::cerr << "--wrap expects a number from 0 to 1\n";
                return EXIT_FAILURE;
            }
            wrap = parsed;
        } else if (arg == "--noise" && i + 1 < argc) {
            std::string_view driver = argv[++i];
            if (driver == "midpoint") noise = NoiseDriver::midpoint;
            else if (driver == "displacement") noise = NoiseDriver::displacement;
            else {
                std::cerr << "--noise expects displacement or midpoint\n";
                return EXIT_FAILURE;
            }
        } else {
            std::cerr << "Usage: nebokukuevsk [--windowed] [--preset file.json] [--print-preset] [--wrap 0..1] [--noise displacement|midpoint]\n";
            return EXIT_FAILURE;
        }
    }

    auto preset = Preset::load(presetPath.empty() ? Preset::defaultPath() : presetPath);
    if (wrap) preset.waves.wrap = *wrap;
    if (noise) preset.waves.noise = *noise;
    if (printSize) {
        const auto & m = preset.movie;
        std::cout << m.width << ' ' << m.height << ' ' << m.fps << '\n';
        return EXIT_SUCCESS;
    }
    if (printPreset) {
        std::cout << preset.json().dump(2) << '\n';
        return EXIT_SUCCESS;
    }

    auto appWindow = ofCreateWindow(window);
    ofRunApp(appWindow, std::make_shared<ofApp>(preset, movie));
    return ofRunMainLoop();
}

int main(int argc, char ** argv) {
    try {
        return run(argc, argv);
    } catch (const std::exception & error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
