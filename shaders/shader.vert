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
    // x: how many point lights follow (shader.frag). Kept in this block so both stages match.
    vec4 pointCount;
    vec4 pointPos[16];
    vec4 pointColor[16];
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
// 1 for the HUD and the menus (they must not pick up torch light).
layout(location = 7) out float fragOverlay;


void main() {
    if (inColor.b > 2.5) {
        // A drop of rain: its place is fixed in the world (it only falls) inside a box that wraps around the camera, so
        // walking and turning do not move the rain. The quad is a thin streak that faces the camera.
        vec3 box = vec3(32.0, 24.0, 32.0);
        float speed = 11.0 + 4.0 * inColor.g;
        vec3 seed = inPosition * box;
        seed.y -= ubo.water.x * speed;
        vec3 cam = ubo.camera.xyz;
        vec3 base = mod(seed - cam, box) - box * 0.5 + cam;
        vec3 toCamera = cam - base;
        vec3 right = normalize(cross(vec3(0.0, 1.0, 0.0), toCamera) + vec3(1e-4, 0.0, 0.0));
        float drops = inColor.r;
        float dropLength = 0.35 + 0.25 * inColor.g;
        vec3 world = base + right * (inTexCoord.x - 0.5) * 0.03 + vec3(0.0, inTexCoord.y * dropLength, 0.0);
        // Only as many drops as it rains hard.
        if (drops > ubo.water.z) {
            world = vec3(0.0, -1.0e5, 0.0);
        }
        fragWorld = world;
        vec4 viewPosition = ubo.view * vec4(world, 1.0);
        gl_Position = ubo.proj * viewPosition;
        fragDistance = length(viewPosition.xyz);
        fragDirection = vec3(0.0);
        fragColor = inColor;
        fragTexCoord = inTexCoord;
        fragNormal = vec3(0.0);
        fragShadow = vec4(0.0);
        fragOverlay = 0.0;
        return;
    }
    vec4 worldPosition = push.model * vec4(inPosition, 1.0);
    // The HUD and the menus (marked by the corner of the normal matrix, see CommandBuffers::record) are placed relative to the
    // camera: far from the origin a world position is only exact to a millimeter, and the letters are a few millimeters wide.
    bool relative = push.normalMatrix[3][3] > 1.5;
    fragOverlay = relative ? 1.0 : 0.0;
    vec4 viewPosition = relative ? vec4(mat3(ubo.view) * worldPosition.xyz, 1.0) : ubo.view * worldPosition;
    if (relative) {
        worldPosition.xyz += ubo.camera.xyz;
    }
    fragWorld = worldPosition.xyz;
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
