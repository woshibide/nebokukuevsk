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

#pragma once

#include "Preset.h"
#include "ofxNetwork.h"
#include <fstream>

struct MovieExport {
    int frames = 0;
    std::filesystem::path pixels, controls;
};

class ofApp : public ofBaseApp {
public:
    explicit ofApp(Preset settings, MovieExport movie = {});
    void setup() override;
    void update() override;
    void draw() override;
    void keyPressed(ofKeyEventArgs & event) override;

private:
    void advance(float now, bool sendControls);
    void updateMesh(float now, float height);
    void drawScene();
    void drawControlStatus() const;
    void updateTransition(float now);
    void sendToPureData(float now);
    float smoothRemapper(float low, float high) const;

    Preset preset;
    WaveMesh waveMesh;
    MovieExport movie;
    ofFbo renderTarget;
    ofPixels renderPixels;
    std::ofstream frames, controls;
    int movieFrame = 0;
    std::string saveNotice;
    float statusUntil = 0;
    ofEasyCam cam;
    glm::vec3 modelPosition{};
    float modelScale = 1, camDis = 1500;
    int targetCamDis = 1500;

    float lastChangeTime = 0, opacity = 0;
    struct Heartbeat {
        float interval = 1.5f;
        float offset = 1.10f;
        float amplitude = 0.75f;
        float frequency = 0.80f;
        float phase = 30.0f;
    };
    Heartbeat heartbeat{2.0f}, startBeat, targetBeat;
    float currentViolence = 5, currentAmplitude = 5, currentSpread = 5;
    float targetViolence = 5, targetAmplitude = 5, targetSpread = 5;

    bool isTransitioning = false;
    float transitionStart = 0, transitionDuration = 1;

    int messageCounter = 0;
    ofxUDPManager udpConnection, udpReceiver;
};
