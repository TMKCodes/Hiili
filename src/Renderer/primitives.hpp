#pragma once

#include <vector>
#include <cstdint>

#include "vertexbuffer.hpp"

namespace Tomulo {
    // Procedurally generated meshes.
    class Primitives {
        public:
            // Flat square on the XZ plane centered at the origin, facing +Y.
            // The texture repeats uvRepeat times along each side.
            static void plane(float size, float uvRepeat, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
    };
}
