/**
 *
 * Adaptation of OFDevCon Example Code Sprint
 *
 * Created by James George for openFrameworks workshop at Waves Festival Vienna sponsored by Lichterloh and Pratersauna
 * Adapted during ofDevCon on 2/23/2012
 *
 * Now adapted by Pyotr Goloub for the Metamorphoses 2025 exhibition
 *
 */

#include "ofApp.h"
#include "ofxAssimpModelLoader.h"

#include <cmath>
#include <sstream>

ofApp::ofApp(Preset settings, MovieExport movie) : preset(settings), movie(movie) {}

void ofApp::setup() {
    ofSetRandomSeed(preset.seed);
    ofSetVerticalSync(!movie.frames);
    ofSetFrameRate(movie.frames ? 0 : 120);
    ofBackground(0, 0, 0, 0);
    ofEnableDepthTest();

    ofxAssimpModelLoader model;
    const auto source = ofToDataPath("characters/untitled.obj", true);
    if (!model.load(source) || model.getMeshCount() == 0 ||
        !waveMesh.setup(model.getMesh(0), source, preset.waves)) {
        ofLogError("ofApp") << "Cannot load model and grid from " << source;
        ofExit(EXIT_FAILURE);
        return;
    }
    modelScale = model.getNormalizedScale();
    modelPosition = {ofGetWidth() * 0.5f, ofGetHeight() * 0.5f, 0};
    cam.setDistance(camDis);
    cam.setNearClip(10);
    cam.setFarClip(10000);
    if (movie.frames) {
        ofFbo::Settings target;
        target.width = preset.movie.width;
        target.height = preset.movie.height;
        target.internalformat = GL_RGB;
        target.useDepth = true;
        target.numSamples = std::min(4, ofFbo::maxSamples());
        renderTarget.allocate(target);
        frames.open(movie.pixels, std::ios::binary);
        controls.open(movie.controls);
        if (!renderTarget.isAllocated() || !frames || !controls) {
            ofLogError("export") << "Cannot open framebuffer or export streams";
            ofExit(EXIT_FAILURE);
        }
        return;
    }
    lastChangeTime = ofGetElapsedTimef();

    ofxUDPSettings settings;
    settings.sendTo("127.0.0.1", 11999);
    settings.blocking = false;
    udpConnection.Setup(settings);
    udpReceiver.Create();
    udpReceiver.Bind(12000);
    udpReceiver.SetNonBlocking(true);
}

void ofApp::updateTransition(float now) {
    // Preserve the original frame-based event probability and five presets.
    if (ofRandom(5000) < 1.0f) {
        const int preset = static_cast<int>(ofRandom(5));
        targetBeat = Heartbeat{};
        if (preset == 0) {
            targetBeat.interval = ofRandom(0.5f, 10.0f);
            targetBeat.offset = targetBeat.interval / 2;
            targetBeat.amplitude = targetBeat.offset * ofRandom(0.3f, targetBeat.offset);
            targetBeat.frequency = ofRandom(0.1f, 20.0f);
            targetBeat.phase = ofRandom(0.5f, 360.0f);
        } else {
            constexpr float factors[] = {2.0f, 6.0f, 0.25f, 1.5f};
            const float factor = factors[preset - 1];
            targetBeat.interval *= factor;
            targetBeat.offset *= factor;
            targetBeat.amplitude *= factor;
            targetBeat.frequency *= factor;
            targetBeat.phase *= preset == 1 ? 0.5f : factor;
        }
        startBeat = heartbeat;
        transitionStart = now;
        transitionDuration = ofRandom(0.5f, 1.5f);
        isTransitioning = true;
    }

    if (!isTransitioning) return;
    const float progress = (now - transitionStart) / transitionDuration;
    const float t = glm::smoothstep(0.0f, 1.0f, progress);
    heartbeat.interval = ofLerp(startBeat.interval, targetBeat.interval, t);
    heartbeat.offset = ofLerp(startBeat.offset, targetBeat.offset, t);
    heartbeat.amplitude = ofLerp(startBeat.amplitude, targetBeat.amplitude, t);
    heartbeat.frequency = ofLerp(startBeat.frequency, targetBeat.frequency, t);
    heartbeat.phase = ofLerp(startBeat.phase, targetBeat.phase, t);
    isTransitioning = progress < 1.0f;
}

void ofApp::sendToPureData(float now) {
    // The patch expects the previous visual state, sent on even frames.
    std::ostringstream packet;
    packet << ++messageCounter << ' ' << now << ' ' << currentViolence << ' '
           << currentAmplitude << ' ' << opacity << ' ' << heartbeat.interval << ' '
           << currentSpread;
    const auto message = packet.str();
    if (movie.frames) {
        // Pd's [text sequence -w 1] consumes a relative wait in milliseconds.
        controls << (messageCounter == 1 ? "0 " : "16.666666667 ") << message << ";\n";
    } else {
        const auto datagram = message + '\n';
        udpConnection.Send(datagram.c_str(), datagram.size());
    }
}

void ofApp::update() {
    if (movie.frames) return;
    const float now = ofGetElapsedTimef();
    advance(now, ofGetFrameNum() % 2 == 0);
    updateMesh(now, ofGetHeight());
}

void ofApp::advance(float now, bool sendControls) {
    const float elapsed = now - lastChangeTime;
    updateTransition(now);
    const float beat = heartbeat.interval > 0 ? glm::clamp(elapsed / heartbeat.interval, 0.0f, 1.0f) : 0.0f;

    if (sendControls) sendToPureData(now);
    heartbeat.interval = heartbeat.amplitude * std::sin(heartbeat.frequency * now + heartbeat.phase) + heartbeat.offset;
    if (elapsed > heartbeat.interval) {
        const float extra = ofRandom(0.1f, 5.0f);
        targetViolence = smoothRemapper(1.0f, 20.0f + extra);
        targetAmplitude = smoothRemapper(0.5f, 30.0f + extra);
        targetSpread = smoothRemapper(0.5f, 20.0f + extra);
        lastChangeTime = now;
    }

    const float ease = smoothRemapper(1.0f, 0.05f);
    currentViolence += (targetViolence - currentViolence) * ease;
    currentAmplitude += (targetAmplitude - currentAmplitude) * ease;
    currentSpread += (targetSpread - currentSpread) * ease;
    camDis += (targetCamDis - camDis) * ease;
    cam.setDistance(camDis * preset.zoom);
    cam.lookAt(modelPosition);

    opacity = 255.0f * beat * beat * beat;
    targetCamDis = static_cast<int>(ofMap(opacity, 0, 255, 1600, 1100));
}

void ofApp::updateMesh(float now, float height) {
    const float distance = std::max(glm::distance(cam.getGlobalPosition(), modelPosition), cam.getNearClip());
    const float focalPixels = height * 0.5f / std::tan(glm::radians(cam.getFov()) * 0.5f);
    waveMesh.update(now, currentViolence, currentAmplitude, currentSpread, modelScale * focalPixels / distance);
}

float ofApp::smoothRemapper(float low, float high) const {
    return ofMap(heartbeat.interval, heartbeat.offset - heartbeat.amplitude, heartbeat.offset + heartbeat.amplitude, low, high);
}

void ofApp::draw() {
    if (!movie.frames) {
        drawScene();
        if (ofGetElapsedTimef() < statusUntil) drawControlStatus();
        return;
    }
    const int ticksPerFrame = 120 / preset.movie.fps;
    const int64_t firstTick = int64_t(movieFrame) * ticksPerFrame;
    const float frameTime = firstTick / 120.0;
    advance(frameTime, firstTick % 2 == 0);
    updateMesh(frameTime, preset.movie.height);
    renderTarget.begin();
    ofClear(0, 0, 0, 255);
    ofSetLineWidth(preset.movie.height / 768.0f);
    drawScene();
    renderTarget.end();
    renderTarget.readToPixels(renderPixels);
    frames << "P6\n" << preset.movie.width << ' ' << preset.movie.height << "\n255\n";
    frames.write(reinterpret_cast<const char *>(renderPixels.getData()), renderPixels.size());
    for (int offset = 1; offset < ticksPerFrame; ++offset) {
        const auto tick = firstTick + offset;
        advance(tick / 120.0, tick % 2 == 0);
    }
    if (++movieFrame == movie.frames) {
        // Allow the final DSP block to finish. The mux trims to the video duration.
        controls << "25;\n";
        frames.flush();
        controls.flush();
    }
    if (!frames || !controls) {
        ofLogError("export") << "Cannot write movie frame or Pd controls";
        ofExit(EXIT_FAILURE);
    } else if (movieFrame == movie.frames) ofExit();
}

void ofApp::drawScene() {
    cam.begin();
    ofPushMatrix();
    ofTranslate(modelPosition);
    ofScale(modelScale);
    waveMesh.draw(preset.pulseOpacity ? opacity : 255.0f);
    ofPopMatrix();
    cam.end();
    ofSetColor(255);
}

void ofApp::drawControlStatus() const {
    const auto & waves = waveMesh.options();
    const char * lines = waves.lines == Lines::latitude ? "horizontal" :
                         waves.lines == Lines::longitude ? "vertical" : "both";
    std::ostringstream text;
    if (!saveNotice.empty()) text << saveNotice << '\n';
    text << "Lines " << lines << "   Pulse " << (preset.pulseOpacity ? "on" : "off") << '\n'
         << "Traces " << (waves.caustics ? "on" : "off") << " (" << waves.trailOpacity << "/255)"
         << "   Zoom " << std::lround(100.0f / preset.zoom) << '%';
    const int bottom = ofGetHeight() - 18;
    ofDisableDepthTest();
    ofDrawBitmapStringHighlight(text.str(), 16, bottom - (saveNotice.empty() ? 14 : 28));
    ofEnableDepthTest();
}

void ofApp::keyPressed(ofKeyEventArgs & event) {
    if (movie.frames) return;
    const int key = event.key;
    std::string notice;
    if (key == 's' || key == 'S') {
        if (event.isRepeat) return;
        preset.waves = waveMesh.options();
        try {
            const auto path = preset.save();
            notice = "Queued " + path.filename().string();
            ofLogNotice("preset") << "Queued " << path;
        } catch (const std::exception & error) {
            notice = "Could not queue preset";
            ofLogError("preset") << "Save failed: " << error.what();
        }
    } else if (key == '[' || key == ']') {
        waveMesh.adjustTrailOpacity(key == '[' ? -5 : 5);
    } else if (key == 'c' || key == 'C') {
        if (event.isRepeat) return;
        waveMesh.toggleCaustics();
    } else if (key == 'l' || key == 'L') {
        if (event.isRepeat) return;
        waveMesh.cycleLines();
    } else if (key == 'o' || key == 'O') {
        if (event.isRepeat) return;
        preset.pulseOpacity = !preset.pulseOpacity;
    } else if (key == '+' || key == '=' || key == '-' || key == '_') {
        const float factor = (key == '+' || key == '=') ? 0.8f : 1.2f;
        preset.zoom = glm::clamp(preset.zoom * factor, 0.1f, 5.0f);
    } else {
        return;
    }
    saveNotice = notice;
    statusUntil = ofGetElapsedTimef() + 2.0f;
}
