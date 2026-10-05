#version 450

// Set 0: per-frame camera data.
layout(set = 0, binding = 0) uniform UniformBufferObject {
    mat4 view;
    mat4 proj;
    // xyz: the direction to the sun in world space (used by shader.frag).
    vec4 sun;
    // World space to the clip space of the light (the shadow map).
    mat4 lightViewProj;
    // xyz: the camera in world space (shader.frag).
    vec4 camera;
    // x: time, y: under water (shader.frag).
    vec4 water;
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
layout(location = 4) out vec3 fragDirection;
layout(location = 5) out vec4 fragShadow;
layout(location = 6) out vec3 fragWorld;


void main() {
    vec4 worldPosition = push.model * vec4(inPosition, 1.0);
    fragWorld = worldPosition.xyz;
    vec4 viewPosition = ubo.view * worldPosition;
    gl_Position = ubo.proj * viewPosition;
    fragDistance = length(viewPosition.xyz);
    // The sky dome is a unit sphere: its position is the direction of the sky there.
    fragDirection = inPosition;
    fragColor = inColor;
    fragTexCoord = inTexCoord;
    // World space normal, correct also for non-uniformly scaled objects.
    fragNormal = mat3(push.normalMatrix) * inNormal;
    // Where the point is in the shadow map, moved a little out along its normal against self shadowing.
    vec3 offset = dot(fragNormal, fragNormal) > 0.0001 ? normalize(fragNormal) * 0.12 : vec3(0.0);
    fragShadow = ubo.lightViewProj * vec4(worldPosition.xyz + offset, 1.0);
}
