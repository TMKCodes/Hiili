#version 450

// Set 0: per-frame camera data. Everything is drawn relative to the camera: the objects' matrices are moved so the camera
// is at the origin (CommandBuffers::record) and view only turns. The world positions here (camera, lightViewProj,
// fragWorld) are counted from the renderer's pattern origin (Renderer::patternOrigin), which is never far from the camera.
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
    // x: how hard the storm is, y: the lightning's flash, zw: which way that is (x and z; shader.frag).
    vec4 storm;
    // The rain's shelter map (Application::updateRainShelter): xz its corner (from the pattern origin, as camera), y the
    // size of a cell (meters), w how many cells a side (0: none). rainTops: the top of what shelters each cell (the ground,
    // a roof, a ceiling), four cells to an entry, row by row: a drop under it is not drawn.
    vec4 rainShelter;
    vec4 rainTops[576];
    // The sky islands near (Renderer::setSkyIslands; shader.frag shades and hazes by them): skyInfo x how many, y how far the
    // terrain is drawn (TerrainView's chunks), z how far the land far off is drawn (meters; 0: none); skyA the middle (x, z), radius and rim (y) of each, skyB the corner of the
    // lattice of its edge's noise (x, z), its top and the bottom of its underside, skyC that corner's lattice cell (x, z),
    // the noise's bits and its cell (mm). All from the pattern origin, as camera.
    vec4 skyInfo;
    vec4 skyA[16];
    vec4 skyB[16];
    uvec4 skyC[16];
    // How near the camera each island's reach comes (meters across, four to an entry; they are in this order, nearest
    // first): see shader.frag's skyBudget.
    vec4 skyReach[4];
    // (shader.frag's terrain holes.)
    vec4 holeInfo;
    uvec4 holeBits[32];
    // xyz: where the fixed squares' kept instances are counted from (their inMarks.z is 1), from the camera.
    vec4 fixedShift;
    // (shader.frag's: the ships' holds.)
    vec4 holdInfo;
    vec4 holdA[8];
    vec4 holdB[8];
    // x: how much snow lies on what faces up, y: how many of the rain's drops are snowflakes (Renderer::setSeason).
    vec4 season;
} ubo;

// Per object (CommandBuffers' DrawInstance). One draw covers every object that shares a mesh: these come from the
// instance buffer (binding 1), not from push constants. The model matrix's axes (rotation times scale) and where it is from
// the camera (or, inMarks.z 1, from ubo.fixedShift); then x: GameObject::fade, y: 1 a sky island's far mesh, 2 the land far
// off, w: 2 the HUD and the menus.
layout(location = 4) in vec3 inAxisX;
layout(location = 5) in vec3 inAxisY;
layout(location = 6) in vec3 inAxisZ;
layout(location = 7) in vec3 inAt;
layout(location = 8) in vec4 inMarks;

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
// GameObject::fade (inMarks.x, see CommandBuffers::record): shader.frag dithers the object in or out.
layout(location = 8) out float fragFade;
// 1 for a sky island's far mesh (GameObject::skyFar, inMarks.y), 2 for the land far off
// (GameObject::farGround).
layout(location = 9) out float fragSky;

// The height of the waves on still water at p (meters, about +-10 cm, more in a storm): the sum whose slope shader.frag's
// waveSlope is (each term there is the gradient of one here), so the normals there fit the surface moved here.
float waveHeight(vec2 p, float t) {
    float h = 0.0;
    h += sin(dot(p, vec2(0.55, 0.20)) * 1.7 + t * 1.3) * (0.06 / 1.7);
    h += sin(dot(p, vec2(-0.30, 0.60)) * 2.3 + t * 1.7) * (0.05 / 2.3);
    h += sin(dot(p, vec2(0.85, -0.45)) * 3.1 + t * 2.1) * (0.035 / 3.1);
    h += sin(dot(p, vec2(-0.20, -0.95)) * 5.3 + t * 2.9) * (0.02 / 5.3);
    return h;
}

// The top of what shelters a point from the rain (ubo.rainShelter): far below for none, or out of the map.
float shelterTop(vec2 xz) {
    int n = int(ubo.rainShelter.w);
    if (n <= 0) {
        return -1.0e9;
    }
    ivec2 cell = clamp(ivec2(floor((xz - ubo.rainShelter.xz) / ubo.rainShelter.y)), ivec2(0), ivec2(n - 1));
    int i = cell.y * n + cell.x;
    return ubo.rainTops[i >> 2][i & 3];
}

// A rotate-scale's inverse transpose: each axis over its length squared (an axis scaled to nothing stays nothing).
vec3 normalAxis(vec3 axis) {
    float squared = dot(axis, axis);
    return squared > 0.0 ? axis / squared : vec3(0.0);
}

void main() {
    mat4 inModel = mat4(vec4(inAxisX, 0.0), vec4(inAxisY, 0.0), vec4(inAxisZ, 0.0), vec4(inAt + inMarks.z * ubo.fixedShift.xyz, 1.0));
    if (inColor.b < -0.5) {
        // A bolt of lightning (Primitives::lightningBolt): a ribbon that faces the camera, thick enough to be seen however far
        // off it is. What is past the far plane comes in along the line of sight: it looks the same, behind all that is drawn.
        vec3 point = (inModel * vec4(inPosition, 1.0)).xyz;
        vec3 along = mat3(inModel) * inNormal;
        float far = length(point);
        vec3 side = normalize(cross(along, point) + vec3(1e-4, 0.0, 0.0));
        float width = max(1.0, far * 0.012) * inColor.g;
        point += side * (inTexCoord.x * 2.0 - 1.0) * width;
        point *= min(1.0, 900.0 / max(far, 1.0));
        vec4 viewPosition = ubo.view * vec4(point, 1.0);
        gl_Position = ubo.proj * viewPosition;
        fragWorld = point + ubo.camera.xyz;
        fragDistance = far;
        fragDirection = vec3(0.0);
        fragColor = inColor;
        fragTexCoord = inTexCoord;
        fragNormal = vec3(0.0);
        fragShadow = vec4(0.0);
        fragOverlay = 0.0;
        fragFade = inMarks.x;
        fragSky = 0.0;
        return;
    }
    if (inColor.b > 2.5) {
        // A drop of rain: its place is fixed in the world (it only falls) inside a box that wraps around the camera, so
        // walking and turning do not move the rain. The quad is a thin streak that faces the camera.
        vec3 box = vec3(32.0, 24.0, 32.0);
        // At Christmas (ubo.season.y) the drops are snowflakes: they fall slowly and drift from side to side as they go.
        bool snow = ubo.season.y > 0.0;
        float speed = snow ? 0.9 + 0.6 * inColor.g : 11.0 + 4.0 * inColor.g;
        vec3 seed = inPosition * box;
        seed.y -= ubo.water.x * speed;
        vec3 cam = ubo.camera.xyz;
        vec3 base = mod(seed - cam, box) - box * 0.5 + cam;
        // A storm's wind drives it aslant (the way the grass bends, grass.vert).
        vec2 slant = vec2(0.8, 0.6) * 0.6 * ubo.storm.x;
        base.xz += slant * (base.y - cam.y);
        if (snow) {
            float phase = inPosition.x * 37.0 + inPosition.z * 23.0;
            base.xz += vec2(sin(ubo.water.x * 0.9 + phase), cos(ubo.water.x * 0.7 + phase * 1.3)) * 0.35;
        }
        vec3 toCamera = cam - base;
        vec3 right = normalize(cross(vec3(0.0, 1.0, 0.0), toCamera) + vec3(1e-4, 0.0, 0.0));
        float drops = inColor.r;
        float dropLength = (0.35 + 0.25 * inColor.g) * (1.0 + 0.6 * ubo.storm.x);
        vec3 world = base + right * (inTexCoord.x - 0.5) * 0.03 + vec3(slant.x, 1.0, slant.y) * inTexCoord.y * dropLength;
        if (snow) {
            // A flake: a small square facing the camera (shader.frag rounds it off).
            vec3 up = normalize(cross(toCamera, right) + vec3(0.0, 1e-4, 0.0));
            float flake = 0.035 + 0.03 * inColor.g;
            world = base + right * (inTexCoord.x - 0.5) * flake + up * (inTexCoord.y - 0.5) * flake;
        }
        // Only as many drops as it rains hard, and none under a roof, a ceiling or the ground (it keeps raining outside the
        // window of a house one is in, and none falls inside).
        if (drops > (snow ? ubo.season.y : ubo.water.z) || base.y < shelterTop(base.xz)) {
            world = cam + vec3(0.0, -1.0e5, 0.0);
        }
        fragWorld = world;
        vec4 viewPosition = ubo.view * vec4(world - cam, 1.0);
        gl_Position = ubo.proj * viewPosition;
        fragDistance = length(viewPosition.xyz);
        fragDirection = vec3(0.0);
        fragColor = inColor;
        fragTexCoord = inTexCoord;
        fragNormal = vec3(0.0);
        fragShadow = vec4(0.0);
        fragOverlay = 0.0;
        fragFade = 0.0;
        fragSky = 0.0;
        return;
    }
    // Where the vertex is from the camera, and in the world (from the pattern origin, see the top).
    vec3 relativePosition = (inModel * vec4(inPosition, 1.0)).xyz;
    vec4 worldPosition = vec4(relativePosition + ubo.camera.xyz, 1.0);
    // Waves on lakes and ponds: the surface of water (green 2, blue 0: not a waterfall's sheet) moves up and down. The lake's
    // sheet (red 0) fully, poured water as it is deep (red: 0.3 + meters) and not where it runs (the normal's x and z are
    // its flow), so its shore and a stream stay on the ground. The 1.5 must match shader.frag (still water).
    if (inColor.g > 1.5 && inColor.g < 2.5 && inColor.b < 0.5 && inColor.r < 1.42) {
        // (The lake's sheet: red 0 to 0.2, from waving fully to not at all, as the lake is deep there.)
        float amount = 1.0 - clamp(inColor.r / 0.2, 0.0, 1.0);
        if (inColor.r > 0.2) {
            float speed = inNormal.y > 0.001 ? length(inNormal.xz) / inNormal.y : 0.0;
            amount = smoothstep(0.08, 0.5, inColor.r - 0.3) * (1.0 - smoothstep(0.03, 0.35, speed));
        }
        float wave = waveHeight(worldPosition.xz, ubo.water.x) * 1.5 * (1.0 + 1.3 * ubo.water.z) * amount;
        worldPosition.y += wave;
        relativePosition.y += wave;
    }
    // The HUD and the menus (inMarks, see CommandBuffers::record).
    fragOverlay = inMarks.w > 1.5 ? 1.0 : 0.0;
    fragFade = inMarks.x;
    fragSky = inMarks.y;
    // What is far off (a sky island, the land past the drawn terrain, the ground under a camera high over it) is drawn
    // nearer than the sky (900 m) and the far plane: past 700 m the distance is squeezed into the 180 m beyond, along the
    // line of sight, so it looks the same and stays behind what is nearer. Everything in the world is, so what is far
    // keeps its order (the voxels 800 m under a griffin stay in front of the hills 3 km off); not the sky's dome (red above
    // 1.5), which stays behind it all, nor the HUD. fragWorld and fragDistance stay where the point really is (its light
    // and its haze).
    vec3 drawnPosition = relativePosition;
    if (fragOverlay < 0.5 && inColor.r <= 1.5) {
        float far = length(relativePosition);
        if (far > 700.0) {
            drawnPosition *= (700.0 + 180.0 * (1.0 - exp(-(far - 700.0) / 2500.0))) / far;
        }
    }
    vec4 viewPosition = ubo.view * vec4(drawnPosition, 1.0);
    fragWorld = worldPosition.xyz;
    gl_Position = ubo.proj * viewPosition;
    fragDistance = length(relativePosition);
    // The sky dome is a unit sphere: its position is the direction of the sky there.
    fragDirection = inPosition;
    fragColor = inColor;
    fragTexCoord = inTexCoord;
    // World space normal, correct also for non-uniformly scaled objects.
    fragNormal = mat3(normalAxis(inAxisX), normalAxis(inAxisY), normalAxis(inAxisZ)) * inNormal;
    // Where the point is in the shadow map, moved a little out along its normal against self shadowing.
    vec3 offset = dot(fragNormal, fragNormal) > 0.0001 ? normalize(fragNormal) * 0.12 : vec3(0.0);
    fragShadow = ubo.lightViewProj * vec4(worldPosition.xyz + offset, 1.0);
}
