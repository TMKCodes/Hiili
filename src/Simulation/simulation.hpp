#pragma once

#include <cstdint>
#include <functional>

#include "Scene/scene.hpp"

namespace Tomulo {
    // Advances the world in fixed time steps, independent of the frame rate and of rendering.
    // Depends only on the scene (no Vulkan or window), so a headless server can run the same
    // simulation: call advance() with elapsed real time, or step() once per network tick.
    class Simulation {
        public:
            // tickRate: steps per second. maxStepsPerFrame: limit for one advance() call so a slow
            // frame can't snowball into ever more steps (spiral of death); excess time is dropped.
            Simulation(Tomulo::Scene* scene, double tickRate = 60.0, int maxStepsPerFrame = 5);
            // Adds elapsed real time and runs every step that is due. Returns the number of steps run. between, if
            // given, runs after each step that has another due after it (the server sends its snapshots there, so a
            // catch-up of several steps does not leave the clients without one for all of them).
            int advance(double elapsedSeconds, const std::function<void()>& between = nullptr);
            // While a step runs: whether another is already due after it (the simulation is catching up). Work that
            // can wait (Server: villages going up, furnishing, new animals) waits then.
            bool behind() const;
            // Runs exactly one fixed step.
            void step();
            // Game logic run at the start of every step, before the scene updates, with the step
            // length in seconds. E.g. the server applies player input here.
            void setStepCallback(std::function<void(float)> callback);
            // Whether each step keeps the objects' previous transforms and turns the spinning ones (Scene::beginStep,
            // Scene::update). A headless server draws nothing and spins nothing: there that was two passes over every
            // object a tick for nobody.
            void setSceneSteps(bool on);
            // How far real time is between the last two steps, 0..1. Renderers draw
            // previous + (current - previous) * alpha for smooth motion at any frame rate.
            float interpolationAlpha() const;
            double getStepSeconds() const;
            double getTickRate() const;
            uint64_t getTick() const;
            // Steps skipped by the maxStepsPerFrame guard since the start.
            uint64_t getDroppedSteps() const;
        private:
            Tomulo::Scene* scene;
            std::function<void(float)> stepCallback;
            double stepSeconds;
            int maxStepsPerFrame;
            double accumulator = 0.0;
            bool sceneSteps = true;
            uint64_t tick = 0;
            uint64_t droppedSteps = 0;
    };
}