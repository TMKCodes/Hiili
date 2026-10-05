#include "primitives.hpp"

namespace Tomulo {
    void Primitives::plane(float size, float uvRepeat, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        float h = size * 0.5f;
        glm::vec3 white(1.0f);
        glm::vec3 up(0.0f, 1.0f, 0.0f);
        // Counter clockwise when seen from above. The sampler repeats UVs beyond 1.0.
        vertices = {
            {{-h, 0.0f,  h}, white, {0.0f, uvRepeat}, up},
            {{ h, 0.0f,  h}, white, {uvRepeat, uvRepeat}, up},
            {{ h, 0.0f, -h}, white, {uvRepeat, 0.0f}, up},
            {{-h, 0.0f, -h}, white, {0.0f, 0.0f}, up}
        };
        indices = {0, 1, 2, 0, 2, 3};
    }
}
