#version 450

// Set 0: per-frame camera data.
layout(set = 0, binding = 0) uniform UniformBufferObject {
    mat4 view;
    mat4 proj;
} ubo;

// Per-object matrices.
layout(push_constant) uniform PushConstants {
    mat4 model;
    mat4 normalMatrix;
} push;

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inColor;
layout(location = 2) in vec2 inTexCoord;
layout(location = 3) in vec3 inNormal;

layout(location = 0) out vec3 fragColor;
layout(location = 1) out vec2 fragTexCoord;
layout(location = 2) out vec3 fragNormal;
layout(location = 3) out float fragDistance;


void main() {
    vec4 viewPosition = ubo.view * push.model * vec4(inPosition, 1.0);
    gl_Position = ubo.proj * viewPosition;
    fragDistance = length(viewPosition.xyz);
    fragColor = inColor;
    fragTexCoord = inTexCoord;
    // World space normal, correct also for non-uniformly scaled objects.
    fragNormal = mat3(push.normalMatrix) * inNormal;
}
