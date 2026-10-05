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
            // Simple blocky character built from boxes: legs, shoes, torso, arms, head and nose.
            // About 1.86 units tall, origin between the feet, facing +X (the nose points there).
            // UVs expect a player atlas texture (see tools/generate_player_textures.py): the face
            // quadrant on the head's front, flat color quadrants everywhere else.
            static void humanoid(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
    };
}
