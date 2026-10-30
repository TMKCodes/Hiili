#include "simulation.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace Tomulo {
    Simulation::Simulation(Tomulo::Scene* scene, double tickRate, int maxStepsPerFrame) : scene{scene}, maxStepsPerFrame{maxStepsPerFrame} {
        if (scene == nullptr || tickRate <= 0.0 || maxStepsPerFrame < 1) {
            throw std::invalid_argument("Simulation needs a scene, a positive tick rate and at least one step per frame!");
        }
        stepSeconds = 1.0 / tickRate;
    }
    int Simulation::advance(double elapsedSeconds, const std::function<void()>& between) {
        if (elapsedSeconds > 0.0) {
            accumulator += elapsedSeconds;
        }
        int steps = 0;
        while (accumulator >= stepSeconds && steps < maxStepsPerFrame) {
            step();
            accumulator -= stepSeconds;
            steps++;
            if (between && accumulator >= stepSeconds && steps < maxStepsPerFrame) {
                between();
            }
        }
        if (accumulator >= stepSeconds) {
            // Fell behind (slow frame, window drag, debugger break): drop whole steps and let the
            // simulation run slower than real time for a moment instead of trying to catch up.
            double behind = std::floor(accumulator / stepSeconds);
            droppedSteps += static_cast<uint64_t>(behind);
            accumulator -= behind * stepSeconds;
        }
        return steps;
    }
    bool Simulation::behind() const {
        // (The step running is still in the accumulator.)
        return accumulator >= 2.0 * stepSeconds;
    }
    void Simulation::setStepCallback(std::function<void(float)> callback) {
        stepCallback = callback;
    }
    void Simulation::setSceneSteps(bool on) {
        sceneSteps = on;
    }
    void Simulation::step() {
        // Previous transforms first, so objects moved by the step callback interpolate too.
        if (sceneSteps) {
            scene->beginStep();
        }
        if (stepCallback) {
            stepCallback(static_cast<float>(stepSeconds));
        }
        if (sceneSteps) {
            scene->update(static_cast<float>(stepSeconds));
        }
        tick++;
    }
    float Simulation::interpolationAlpha() const {
        return static_cast<float>(std::min(std::max(accumulator / stepSeconds, 0.0), 1.0));
    }
    double Simulation::getStepSeconds() const {
        return stepSeconds;
    }
    double Simulation::getTickRate() const {
        return 1.0 / stepSeconds;
    }
    uint64_t Simulation::getTick() const {
        return tick;
    }
    uint64_t Simulation::getDroppedSteps() const {
        return droppedSteps;
    }
}