#version 450

// Set 0: per-frame data, the same block as in shader.vert.
layout(set = 0, binding = 0) uniform UniformBufferObject {
    mat4 view;
    mat4 proj;
    // xyz: the direction to the sun in world space (it is night when y is below 0).
    // w: how far under a roof the camera is, 0 in the open, 1 in a cave or dungeon.
    vec4 sun;
    mat4 lightViewProj;
    // xyz: the camera. w: the bottom of the view, meters (the ground under a camera high over it, see fogAmount).
    vec4 camera;
    // x: time in seconds, y: 1 when the camera is under water, z: how hard it rains (0 to 1), w: how far the wind has
    // carried the clouds (meters, see cloudWind).
    vec4 water;
    // x: how many torches are in pointPos. xyz is the flame, w the radius in meters. pointColor is rgb.
    // y: shadows on, z: the shadow map's texel size, w: where the fog ends (meters, the render distance).
    vec4 pointCount;
    vec4 pointPos[16];
    vec4 pointColor[16];
    // x: how hard the storm is (0 to 1), y: how bright the lightning's flash is now (0 to 1), zw: which way it is (x and z).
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
    // The columns of chunks around the camera whose ground is not drawn yet (TerrainView::holeMask): holeInfo xz the corner of
    // the first (from the pattern origin), y a column's size, w the columns a side (0: none); a bit each, row by row.
    vec4 holeInfo;
    uvec4 holeBits[32];
    // (shader.vert's.)
    vec4 fixedShift;
    // The holds of the ships near (Renderer::setShipHolds): holdInfo x how many; holdA the middle (x, z) and half the length
    // and breadth; holdB the way it heads (x, z), its bottom and its top. From the pattern origin.
    vec4 holdInfo;
    vec4 holdA[8];
    vec4 holdB[8];
    // x: how much snow lies on what faces up, y: how many of the rain's drops are snowflakes (Renderer::setSeason).
    vec4 season;
} ubo;

// The shadow map of the sun or the moon, looked up with a depth to compare to.
layout(set = 0, binding = 1) uniform sampler2DShadow shadowMap;

// The pattern of the clouds (Renderer's CloudField), repeating every 16384 m. Red: how far towards a cloud a point of the
// pattern is (0 to 1), green: the weather's noise there.
layout(set = 0, binding = 2) uniform sampler2D cloudField;
// The lumps on the clouds: the lattices of their two noises (64 m and 32 m cells; across, up, across), see cloudLump.
layout(set = 0, binding = 3) uniform sampler3D cloudLumpsCoarse;
layout(set = 0, binding = 4) uniform sampler3D cloudLumpsFine;

// Set 1: per-material texture.
layout(set = 1, binding = 0) uniform sampler2D texSampler;

layout(location = 0) in vec3 fragColor;
layout(location = 1) in vec2 fragTexCoord;
layout(location = 2) in vec3 fragNormal;
layout(location = 3) in float fragDistance;
layout(location = 4) in vec3 fragDirection;
layout(location = 5) in vec4 fragShadow;
layout(location = 6) in vec3 fragWorld;
layout(location = 7) in float fragOverlay;
layout(location = 8) in float fragFade;
layout(location = 9) in float fragSky;

layout(location = 0) out vec4 outColor;

// The cloud layer: the clouds lie in the air between these heights (meters; the ground around spawn is at 0, the top of
// the world at 6079.5). Over the high mountains (about 1.5 km at most), so peaks stand under them.
const float cloudBase = 2200.0;
const float cloudTop = 2500.0;

// How much light reaches this point: 1 in the light, 0 in a shadow. 3 x 3 compared lookups, each already
// filtered by the hardware, make a soft edge. Outside the map and near its edge it fades to the value outside
// (1 in the open, 0 under a roof: far parts of a dungeon are out of the map, and they are dark).
float shadowAmount(vec4 clip, float outside, float texel) {
    vec3 p = clip.xyz / clip.w;
    if (p.z >= 1.0 || p.z <= 0.0) {
        return outside;
    }
    float edge = 1.0 - smoothstep(0.82, 1.0, max(abs(p.x), abs(p.y)));
    if (edge <= 0.0) {
        return outside;
    }
    vec2 uv = p.xy * 0.5 + 0.5;
    float lit = 0.0;
    for (int y = -1; y <= 1; y++) {
        for (int x = -1; x <= 1; x++) {
            lit += texture(shadowMap, vec3(uv + vec2(float(x), float(y)) * texel, p.z - 0.0001));
        }
    }
    return mix(outside, lit / 9.0, edge);
}

// How much of the day it is: 0 in the night, 1 in the daylight, a quick change around the horizon.
float dayFactor(float sunHeight) {
    return smoothstep(-0.14, 0.22, sunHeight);
}

// The top of what shelters a point from the rain (ubo.rainShelter; shader.vert's): far below for none, or out of the map.
float shelterTop(vec2 xz) {
    int n = int(ubo.rainShelter.w);
    if (n <= 0) {
        return -1.0e9;
    }
    ivec2 cell = clamp(ivec2(floor((xz - ubo.rainShelter.xz) / ubo.rainShelter.y)), ivec2(0), ivec2(n - 1));
    if (any(lessThan(xz, ubo.rainShelter.xz)) || any(greaterThanEqual(xz, ubo.rainShelter.xz + ubo.rainShelter.y * float(n)))) {
        return -1.0e9;
    }
    int i = cell.y * n + cell.x;
    return ubo.rainTops[i >> 2][i & 3];
}

// In the rain everything in the sky and the fog goes grey and darker, in a storm darker still, and the lightning lights it all.
vec3 rainTint(vec3 c) {
    return mix(c, vec3(dot(c, vec3(0.333))) * 0.62, ubo.water.z * 0.85) * (1.0 - 0.55 * ubo.storm.x) + vec3(0.42, 0.46, 0.6) * ubo.storm.y;
}

// The sky's colour at the horizon (also the fog) and at the top, without the glow of the sun.
vec3 horizonColor(float sunHeight) {
    float day = dayFactor(sunHeight);
    vec3 horizon = mix(vec3(0.035, 0.045, 0.10), vec3(0.74, 0.85, 0.96), day);
    // Dusk and dawn: a warm band while the sun is close to the horizon.
    float twilight = 1.0 - smoothstep(0.0, 0.32, abs(sunHeight + 0.02));
    return rainTint(mix(horizon, vec3(0.95, 0.52, 0.34), twilight * 0.55));
}
vec3 zenithColor(float sunHeight) {
    float day = dayFactor(sunHeight);
    vec3 zenith = mix(vec3(0.006, 0.010, 0.04), vec3(0.20, 0.42, 0.84), day);
    float twilight = 1.0 - smoothstep(0.0, 0.32, abs(sunHeight + 0.02));
    return rainTint(mix(zenith, vec3(0.20, 0.22, 0.45), twilight * 0.4));
}

float hash31(vec3 p) {
    p = fract(p * 0.3183099 + vec3(0.71, 0.113, 0.419));
    p *= 17.0;
    return fract(p.x * p.y * p.z * (p.x + p.y + p.z));
}

// Distance fog for lit things (the world), in the horizon color of the sky: 0 clear, 1 all fog. It hides the edge of the
// drawn terrain (the render distance, pointCount.w): the chunks around the line from the camera down to the bottom of the
// view (camera.w; TerrainView::scan), so high over the ground the ground below stays clear. Over long distances a faint haze
// besides, which the air gives everything far off (not in a cave). The HUD has no normals, so no fog.
//
// With the land far off drawn (skyInfo.z; Client/fargroundview.hpp) the drawn terrain does not end in fog: it is dithered
// out over the last of its view (viewEdge, main) and the far land in, so the ground goes on. Then only a cave's dark is
// left of this fog (under a roof the far land is not drawn), and the haze is the far land's and the sky islands'.
float viewEdge(vec3 world) {
    vec3 d = world - ubo.camera.xyz;
    float floorY = min(ubo.camera.w, ubo.camera.y);
    float off = world.y - clamp(world.y, floorY, ubo.camera.y);
    float fogEnd = ubo.pointCount.w > 1.0 ? ubo.pointCount.w : 165.0;
    // (The chunks a chunk and a half short of the view are all there: TerrainView::scan.)
    float end = fogEnd - 29.0;
    return smoothstep(end - max(24.0, 0.15 * fogEnd), end, length(vec3(d.x, off, d.z)));
}
// The fog on the land far off: none at the edge of the drawn terrain's view, thicker the further past it the land lies
// (63% of it at farFogMeters past the edge), so the far land sinks into the fog by its distance and is not only paler.
const float farFogMeters = 2200.0;
float farFog(vec3 world) {
    vec3 d = world - ubo.camera.xyz;
    float floorY = min(ubo.camera.w, ubo.camera.y);
    float off = world.y - clamp(world.y, floorY, ubo.camera.y);
    float fogEnd = ubo.pointCount.w > 1.0 ? ubo.pointCount.w : 165.0;
    return 1.0 - exp(-max(length(vec3(d.x, off, d.z)) - (fogEnd - 29.0), 0.0) / farFogMeters);
}
// What the air between gives a thing this far off: next to nothing over the first hundred meters, so what is near keeps its
// colours, then faster (5% at 300 m, 38% at 1.5 km, 70% at 3 km).
float airHaze(float meters) {
    return 1.0 - exp(-pow(meters / 2600.0, 1.35));
}
// The colour of that air: the horizon's where it hides all, bluer (the sky's light scattered on the way) where it is thin.
vec3 hazeColor(float sunHeight, float amount) {
    return horizonColor(sunHeight) * mix(vec3(0.60, 0.77, 1.0), vec3(1.0), amount);
}
// The light of the open sky on a surface facing this way (up 1, down -1): blue from above, and what the ground throws back,
// warmer and dimmer, from below. As much on level ground as an even light would give it. (grass.vert has it too.)
vec3 skyLight(float up, float day) {
    vec3 above = mix(vec3(0.10, 0.12, 0.21), vec3(0.31, 0.36, 0.45), day);
    vec3 below = mix(vec3(0.07, 0.08, 0.13), vec3(0.23, 0.21, 0.17), day);
    return mix(below, above, smoothstep(-1.0, 1.0, up));
}
float fogAmount(vec3 world) {
    vec3 d = world - ubo.camera.xyz;
    float fog;
    float haze;
    if (ubo.skyInfo.z > 0.5) {
        fog = viewEdge(world) * ubo.sun.w;
        haze = airHaze(length(d)) * (1.0 - ubo.sun.w);
    } else {
        float floorY = min(ubo.camera.w, ubo.camera.y);
        float off = world.y - clamp(world.y, floorY, ubo.camera.y);
        float fogEnd = ubo.pointCount.w > 1.0 ? ubo.pointCount.w : 165.0;
        fog = smoothstep(fogEnd * 0.36, fogEnd, length(vec3(d.x, off, d.z)));
        haze = airHaze(length(d) * 1.5) * (1.0 - ubo.sun.w);
    }
    return 1.0 - (1.0 - fog) * (1.0 - haze);
}

// Value noise in 0..1 that repeats every period cells (a whole number): the ground's patches.
float tiledNoise(vec2 p, float period, float seed) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
    vec2 j = mod(i + 1.0, period);
    i = mod(i, period);
    float a = hash31(vec3(i, seed));
    float b = hash31(vec3(j.x, i.y, seed));
    float c = hash31(vec3(i.x, j.y, seed));
    float d = hash31(vec3(j, seed));
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

// Where a point of the world is in the pattern of the clouds, which the wind carries towards (-2, -1). Every noise of the
// clouds repeats every 16384 m, and the drift every 32768 m (Application::cloudDrift), so it wraps without a jump.
vec2 cloudWind(vec2 xz) {
    return xz + vec2(ubo.water.w, 0.5 * ubo.water.w);
}

// The pattern of the clouds at a point of it (the texture's red and green; the noises it holds repeat every 16384 m, so
// the wind carries the clouds on without end).
vec2 cloudFieldAt(vec2 q) {
    return textureLod(cloudField, q / 16384.0, 0.0).rg;
}

// How much of the sky the clouds cover where the weather's noise is this: weather that comes and goes over kilometers,
// and the whole sky in the rain. Rain falls only from cloud: from the first drops on the gaps close (past 1 every point is
// inside a cloud, cloudExcess) and the clouds swell thick and low, a grey overcast from horizon to horizon.
float cloudCoverOf(float weather) {
    float fair = clamp(0.2 + 0.42 * weather + 0.6 * ubo.water.z, 0.0, 0.97);
    return mix(fair, 1.25, smoothstep(0.0, 0.25, ubo.water.z));
}
float cloudCover(vec2 q) {
    return cloudCoverOf(cloudFieldAt(q).g);
}

// How far into a cloud a point of the pattern is: below 0 in the clear sky, 0 at a cloud's edge, more inside (where it is
// thicker).
float cloudExcess(vec2 q, float cover) {
    return cloudFieldAt(q).r - (1.0 - cover);
}

// 3D value noise in 0..1 that repeats every period cells across (x and z, a whole number), not up (y): the lumps on the
// clouds, which drift with them. Its lattice is a texture (period across, layers up from firstLayer: the ones the cloud
// layer reaches, Renderer's CloudField); looked up between the lattice's points as far along as the noise's smooth step
// is, the texture's own filter gives the noise.
float cloudLump(sampler3D lattice, vec3 p, float period, float layers, float firstLayer) {
    vec3 i = floor(p);
    vec3 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    i.xz = mod(i.xz, period);
    return textureLod(lattice, (vec3(i.x, i.y - firstLayer, i.z) + f + 0.5) / vec3(period, layers, period), 0.0).r;
}

// The cloud at a point of the layer: 0 in clear air, up to 1 inside. A cloud swells up and down from the middle of the
// layer, more up than down, round at its edges (as the square root of how far into it a point is), and never reaches the
// top or the bottom of the layer, which would cut it flat. Lumps (cloudLump, 64 m and 32 m) make its surface uneven.
// depth: how far under the cloud's top the point is (in heights of the layer).
float cloudDensity(vec3 p, float cover, out float depth) {
    float h = (p.y - cloudBase) / (cloudTop - cloudBase);
    vec2 q = cloudWind(p.xz);
    float swell = 1.0 - exp(-sqrt(max(cloudExcess(q, cover), 0.0)) * 3.5);
    float top = 0.4 + 0.55 * swell;
    float bottom = 0.4 - 0.33 * swell;
    depth = top - h;
    float inside = min(top - h, h - bottom);
    if (swell <= 0.0 || inside < -0.12) {
        return 0.0;
    }
    // Deep inside the lumps don't matter: only near the surface are they worth working out.
    if (inside < 0.15) {
        vec3 r = vec3(q.x, p.y, q.y);
        float lumps = cloudLump(cloudLumpsCoarse, r / 64.0, 256.0, 8.0, 34.0) * 0.67 + cloudLump(cloudLumpsFine, r / 32.0, 512.0, 12.0, 68.0) * 0.33;
        inside -= (lumps - 0.45) * 0.2;
    }
    return smoothstep(0.0, 0.07, inside);
}

// The colour of a cloud lit from straight above: white by day, warm at dusk and dawn, dark at night, grey in the rain.
vec3 cloudLight(float sunHeight) {
    float day = dayFactor(sunHeight);
    float low = 1.0 - smoothstep(0.0, 0.45, abs(sunHeight));
    return rainTint(mix(vec3(0.07, 0.08, 0.13), vec3(1.0), day) * mix(vec3(1.0), vec3(1.0, 0.68, 0.52), low));
}

// The clouds on a ray from origin along direction (a unit vector), up to maxDistance: their colour, already weighed by how
// much of them shows (rgb), and how much of what is behind them still shows (a). steps samples through the layer.
vec4 clouds(vec3 origin, vec3 direction, float maxDistance, int steps) {
    const vec4 none = vec4(0.0, 0.0, 0.0, 1.0);
    // (Past this the clouds have faded into the horizon.)
    const float far = 24000.0;
    float t0, t1;
    if (abs(direction.y) < 1e-4) {
        if (origin.y < cloudBase || origin.y > cloudTop) {
            return none;
        }
        t0 = 0.0;
        t1 = maxDistance;
    } else {
        float a = (cloudBase - origin.y) / direction.y;
        float b = (cloudTop - origin.y) / direction.y;
        t0 = max(min(a, b), 0.0);
        t1 = min(max(a, b), maxDistance);
    }
    if (t1 <= t0 || t0 >= far || ubo.sun.w > 0.99) {
        return none;
    }
    // A ray that grazes the layer would cross kilometers of it: only the near part, the rest is haze by then.
    t1 = min(t1, min(t0 + 4000.0, far));
    vec3 sunDir = normalize(ubo.sun.xyz);
    vec3 light = cloudLight(sunDir.y);
    vec3 horizon = horizonColor(sunDir.y);
    // Light through the thin edge of a cloud towards the sun (a silver lining).
    float lining = 1.0 + 0.6 * pow(max(dot(direction, sunDir), 0.0), 8.0) * dayFactor(sunDir.y);
    float cover = cloudCover(cloudWind((origin + direction * t0).xz));
    float dt = (t1 - t0) / float(steps);
    // Each pixel starts at its own place in the first step (a fixed pattern), so the steps don't show as bands.
    float jitter = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    vec3 sum = vec3(0.0);
    float transmit = 1.0;
    for (int i = 0; i < steps; i++) {
        float t = t0 + (float(i) + jitter) * dt;
        float depth;
        float density = cloudDensity(origin + direction * t, cover, depth);
        if (density <= 0.0) {
            continue;
        }
        // Lit from above: bright on top, greyer the deeper under the top (the flat base of a thick cloud is darkest).
        vec3 color = light * mix(0.52, 1.0, exp(-depth * 3.0)) * lining;
        // Far off the air between hazes them into the horizon, and they thin out.
        color = mix(color, horizon, smoothstep(3000.0, far, t) * 0.75);
        float a = 1.0 - exp(-density * (1.0 - smoothstep(9000.0, far, t)) * 0.03 * dt);
        sum += transmit * a * color;
        transmit *= 1.0 - a;
        if (transmit < 0.02) {
            break;
        }
    }
    // Under a roof (a cave seen out of its mouth) the sky's light is dimmed the same way (see the sky in main).
    float open = 1.0 - ubo.sun.w;
    return vec4(sum * open, mix(1.0, transmit, open));
}

// What is at a point of the world (colour and alpha as it would be drawn) as the camera sees it through the clouds between.
vec4 seenThroughClouds(vec3 color, float alpha, vec3 world) {
    vec3 toPoint = world - ubo.camera.xyz;
    float reach = length(toPoint);
    if (ubo.water.y > 0.5 || reach < 0.5) {
        return vec4(color, alpha);
    }
    vec4 cloud = clouds(ubo.camera.xyz, toPoint / reach, reach, 12);
    // Over a see-through surface the clouds in front cover what is behind it as well.
    float shown = 1.0 - cloud.a * (1.0 - alpha);
    return vec4((cloud.rgb + cloud.a * alpha * color) / max(shown, 1e-4), shown);
}

// How much of the sun's (or the moon's) light the clouds let through to a point under them: 1 in the clear.
float cloudShadow(vec3 world, vec3 lightDirection) {
    if (world.y > cloudBase || lightDirection.y < 0.05) {
        return 1.0;
    }
    float middle = cloudBase + 0.4 * (cloudTop - cloudBase);
    vec2 q = cloudWind(world.xz + lightDirection.xz * ((middle - world.y) / lightDirection.y));
    vec2 field = cloudFieldAt(q);
    return 1.0 - 0.6 * smoothstep(0.0, 0.08, field.r - (1.0 - cloudCoverOf(field.g)));
}

// ---- Sky islands (Terrain::SkyIsland): the ubo's skyInfo, skyA, skyB and skyC. ----
// Terrain's hash of a lattice cell (integer, the same bits as on the CPU).
uint skyHash(int x, int z, uint seed) {
    uint h = seed ^ 0x9E3779B9u;
    h ^= uint(x) * 0x85EBCA6Bu;
    h = ((h << 13) | (h >> 19)) * 0xC2B2AE35u;
    h ^= uint(z) * 0x27D4EB2Fu;
    h = ((h << 15) | (h >> 17)) * 0x165667B1u;
    h ^= h >> 16;
    h *= 0x7FEB352Du;
    h ^= h >> 15;
    h *= 0x846CA68Bu;
    h ^= h >> 16;
    return h;
}
// How far out a point is (x, z) against island i's edge there: below 1 inside (SkyIsland::spanAt's t, its edge's noise
// in floating point).
float skyEdge(int i, vec2 xz) {
    vec2 d = xz - ubo.skyA[i].xy;
    float cell = float(ubo.skyC[i].w) * 0.001;
    vec2 local = (xz - ubo.skyB[i].xy) / cell;
    vec2 base = floor(local);
    vec2 f = local - base;
    f = f * f * (3.0 - 2.0 * f);
    int x = int(ubo.skyC[i].x) + int(base.x);
    int z = int(ubo.skyC[i].y) + int(base.y);
    uint salt = ubo.skyC[i].z;
    float v00 = float(skyHash(x, z, salt) % 1001u), v10 = float(skyHash(x + 1, z, salt) % 1001u);
    float v01 = float(skyHash(x, z + 1, salt) % 1001u), v11 = float(skyHash(x + 1, z + 1, salt) % 1001u);
    float wobble = mix(mix(v00, v10, f.x), mix(v01, v11, f.x), f.y);
    return length(d) / (ubo.skyA[i].z * (0.75 + wobble * 0.0005));
}
// How far from the camera (across the ground) an island's reach may be and still take in this point: the point's own
// distance, and for a shadow as far again as the light leans over the height between them. The islands come nearest
// reach first (ubo.skyReach, Renderer::drawFrame), so the loops below stop at the first that is further: the land far
// from every island looks at none of them.
float skyBudget(vec3 world, float lean) {
    vec3 d = world - ubo.camera.xyz;
    return length(d.xz) + lean * abs(d.y);
}
float skyReachOf(int i) {
    return ubo.skyReach[i >> 2][i & 3];
}
// How much of the sun's (or the moon's) light the islands leave a point: their shadows, soft at the edge, cast from their
// rims (they are widest there).
float skyShade(vec3 world, vec3 lightDirection) {
    if (lightDirection.y < 0.05) {
        return 1.0;
    }
    float lit = 1.0;
    int count = int(ubo.skyInfo.x);
    float budget = skyBudget(world, length(lightDirection.xz) / lightDirection.y);
    for (int i = 0; i < count; i++) {
        if (skyReachOf(i) > budget) {
            break;
        }
        float rim = ubo.skyA[i].w;
        if (world.y > rim - 0.5) {
            continue;
        }
        vec2 q = world.xz + lightDirection.xz * ((rim - world.y) / lightDirection.y);
        vec2 d = q - ubo.skyA[i].xy;
        float r = ubo.skyA[i].z * 1.3;
        if (dot(d, d) > r * r) {
            continue;
        }
        lit = min(lit, smoothstep(0.9, 1.06, skyEdge(i, q)));
    }
    return lit;
}
// How much of the sky an island hides over a point under it (the sky's own light, the ambient), softly round its edge.
float skyAmbient(vec3 world) {
    float open = 1.0;
    int count = int(ubo.skyInfo.x);
    float budget = skyBudget(world, 0.0);
    for (int i = 0; i < count; i++) {
        if (skyReachOf(i) > budget) {
            break;
        }
        vec2 d = world.xz - ubo.skyA[i].xy;
        float r = ubo.skyA[i].z * 1.6;
        if (world.y > ubo.skyB[i].w || dot(d, d) > r * r) {
            continue;
        }
        // (The higher over the point, the less of the sky it hides.)
        float under = ubo.skyB[i].w - world.y;
        float hides = (1.0 - smoothstep(0.8, 1.5, skyEdge(i, world.xz))) * mix(0.32, 0.12, smoothstep(150.0, 900.0, under));
        open = min(open, 1.0 - hides);
    }
    return open;
}
// Is the point part of an island near (in the box round it)? Its ground is hazed by its distance, not cut off by the fog
// at the edge of the drawn terrain: its far mesh (drawn where its voxels are not) goes on past it.
bool onSkyIsland(vec3 world) {
    int count = int(ubo.skyInfo.x);
    float budget = skyBudget(world, 0.0);
    for (int i = 0; i < count; i++) {
        if (skyReachOf(i) > budget) {
            break;
        }
        vec2 d = world.xz - ubo.skyA[i].xy;
        float r = ubo.skyA[i].z * 1.3;
        if (dot(d, d) < r * r && world.y > ubo.skyB[i].w - 2.0 && world.y < ubo.skyB[i].z + 30.0) {
            return true;
        }
    }
    return false;
}
// Where the terrain's voxels are drawn round the camera (TerrainView::scan's view, a chunk and a half less): the chunks
// round the line from the camera down to the bottom of the view, reaching four times as far up. An island's far mesh is
// left out there (its voxels are drawn), but not past 700 m, where the far mesh is drawn nearer than it is.
// Is the ground of this column not drawn yet (on its way: being meshed, or its area not told by the server)? The land far
// off is drawn there whole, so what is loading is no hole to the sky.
bool terrainHole(vec3 world) {
    float side = ubo.holeInfo.w;
    if (side < 0.5) {
        return false;
    }
    vec2 cell = floor((world.xz - ubo.holeInfo.xz) / ubo.holeInfo.y);
    if (cell.x < 0.0 || cell.y < 0.0 || cell.x >= side || cell.y >= side) {
        return false;
    }
    int index = int(cell.y) * int(side) + int(cell.x);
    uint word = ubo.holeBits[index / 128][(index / 32) % 4];
    return ((word >> uint(index % 32)) & 1u) != 0u;
}

// In a ship's hold (Renderer::setShipHolds): the water round the hull, higher than the hold's floor, is not drawn there.
bool inShipHold(vec3 world) {
    int count = int(ubo.holdInfo.x + 0.5);
    for (int i = 0; i < count; i++) {
        vec4 a = ubo.holdA[i];
        vec4 b = ubo.holdB[i];
        if (world.y < b.z || world.y > b.w) {
            continue;
        }
        vec2 d = world.xz - a.xy;
        if (abs(dot(d, b.xy)) <= a.z && abs(dot(d, vec2(-b.y, b.x))) <= a.w) {
            return true;
        }
    }
    return false;
}

bool inTerrainView(vec3 world) {
    vec3 d = world - ubo.camera.xyz;
    if (dot(d, d) > 700.0 * 700.0) {
        return false;
    }
    float floorY = min(ubo.camera.w, ubo.camera.y);
    float off = max(world.y - ubo.camera.y, 0.0) / 64.0 + max(floorY - world.y, 0.0) / 16.0;
    float across = length(d.xz) / 16.0;
    float reach = ubo.skyInfo.y - 1.5;
    return across * across + off * off < reach * reach;
}

// The whole sky in one direction: the gradient, the glow around the sun, the sun and the moon, the stars (the clouds go
// over it: clouds()).
vec3 skyColor(vec3 direction) {
    vec3 sunDir = normalize(ubo.sun.xyz);
    float sunHeight = sunDir.y;
    float day = dayFactor(sunHeight);
    float up = clamp(direction.y, 0.0, 1.0);
    vec3 horizon = horizonColor(sunHeight);
    // (Below the horizon it stays the horizon colour: the fog's, so the edge of the drawn ground fades into it seen from
    // high up.)
    vec3 color = mix(horizon, zenithColor(sunHeight), pow(up, 0.55));

    float towardsSun = max(dot(direction, sunDir), 0.0);
    // The sun, the moon and the stars hide behind the rain clouds.
    float clear = 1.0 - ubo.water.z * 0.92;
    float low = 1.0 - smoothstep(0.0, 0.45, abs(sunHeight));
    color += vec3(1.0, 0.55, 0.25) * pow(towardsSun, 6.0) * low * 0.75 * clear * (1.0 - smoothstep(0.0, 0.7, up));
    color += vec3(1.0, 0.9, 0.7) * pow(towardsSun, 48.0) * day * 0.35 * clear;

    // Sun disc.
    float sunAmount = smoothstep(0.9992, 0.9997, dot(direction, sunDir)) * smoothstep(-0.08, 0.0, sunHeight) * clear;
    color = mix(color, vec3(1.0, 0.95, 0.78) * 1.4, sunAmount);
    // Moon disc opposite to the sun, with a little glow.
    float towardsMoon = dot(direction, -sunDir);
    float night = 1.0 - day;
    float moonAmount = smoothstep(0.9994, 0.9997, towardsMoon) * night * smoothstep(-0.05, 0.05, -sunHeight) * clear;
    color += vec3(0.55, 0.62, 0.8) * pow(max(towardsMoon, 0.0), 80.0) * night * 0.25 * clear;
    color = mix(color, vec3(0.88, 0.92, 1.0), moonAmount);

    // In the rain the whole sky is overcast, over the clouds of the layer.
    float overcast = ubo.water.z * 0.95 * smoothstep(-0.1, 0.25, direction.y);
    color = mix(color, cloudLight(sunHeight) * 0.8, overcast * 0.92);

    // Stars: sparse dots on a grid over the sky, fading in with the night and out at the horizon.
    vec3 cell = floor(direction * 130.0);
    float star = hash31(cell);
    float twinkle = 0.6 + 0.4 * hash31(cell + 7.0);
    float stars = smoothstep(0.9965, 1.0, star) * twinkle;
    vec3 inside = fract(direction * 130.0) - 0.5;
    stars *= 1.0 - smoothstep(0.1, 0.35, length(inside));
    color += vec3(0.85, 0.9, 1.0) * stars * night * night * clear * smoothstep(0.0, 0.2, direction.y);
    return color;
}

// The colour of the water around the camera when it is under: murky green blue, dark at night.
vec3 underwaterColor(float sunHeight) {
    return vec3(0.015, 0.11, 0.17) * (0.12 + 0.88 * dayFactor(sunHeight));
}

// Wave slope: a few sine waves crossing each other (the height is never needed, only the tilt of the surface).
vec2 waveSlope(vec2 p, float t) {
    vec2 slope = vec2(0.0);
    slope += vec2(0.55, 0.20) * cos(dot(p, vec2(0.55, 0.20)) * 1.7 + t * 1.3) * 0.06;
    slope += vec2(-0.30, 0.60) * cos(dot(p, vec2(-0.30, 0.60)) * 2.3 + t * 1.7) * 0.05;
    slope += vec2(0.85, -0.45) * cos(dot(p, vec2(0.85, -0.45)) * 3.1 + t * 2.1) * 0.035;
    slope += vec2(-0.20, -0.95) * cos(dot(p, vec2(-0.20, -0.95)) * 5.3 + t * 2.9) * 0.02;
    return slope;
}

// Smooth value noise in 0..1 (for the streaks of running water).
float noise2(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = hash31(vec3(i, 3.1));
    float b = hash31(vec3(i + vec2(1.0, 0.0), 3.1));
    float c = hash31(vec3(i + vec2(0.0, 1.0), 3.1));
    float d = hash31(vec3(i + vec2(1.0, 1.0), 3.1));
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

// Which way smooth noise (noise2's, 0..1) rises at a point: the tilt of small waves of no one direction.
vec2 noiseSlope(vec2 p, float seed) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    vec2 du = 6.0 * f * (1.0 - f);
    float a = hash31(vec3(i, seed));
    float b = hash31(vec3(i + vec2(1.0, 0.0), seed));
    float c = hash31(vec3(i + vec2(0.0, 1.0), seed));
    float d = hash31(vec3(i + vec2(1.0, 1.0), seed));
    return du * vec2(mix(b - a, d - c, u.y), mix(c - a, d - b, u.x));
}

// The ripples the wind raises on open water, over the long waves of waveSlope: three sizes of them, each crossing its own
// way, in patches where a gust touches down and slicks between. Each size is left out where it is smaller than a pixel.
vec2 windRipples(vec2 p, float t, float meters) {
    if (meters > 420.0) {
        return vec2(0.0);
    }
    vec2 slope = noiseSlope(p * 0.55 + vec2(t * 0.45, t * 0.30), 1.7) * 0.10 * (1.0 - smoothstep(140.0, 420.0, meters));
    float middle = 1.0 - smoothstep(45.0, 130.0, meters);
    if (middle > 0.0) {
        float gust = mix(0.35, 1.0, smoothstep(0.3, 0.7, noise2(p * 0.045 + vec2(t * 0.11, t * 0.07))));
        // (Turned, so the lattices of the noises do not line up.)
        vec2 q = vec2(0.8 * p.x + 0.6 * p.y, 0.8 * p.y - 0.6 * p.x) * 1.7;
        vec2 s = noiseSlope(q + vec2(-t * 0.8, t * 1.1), 4.3);
        slope += vec2(0.8 * s.x - 0.6 * s.y, 0.6 * s.x + 0.8 * s.y) * 0.075 * middle * gust;
        float small = 1.0 - smoothstep(12.0, 40.0, meters);
        if (small > 0.0) {
            slope += noiseSlope(p * 4.6 + vec2(t * 1.9, -t * 1.4), 8.9) * 0.05 * small * gust;
        }
    }
    return slope;
}

// The pattern on running water at p, drawn out along the way it runs and carried that way: 0 to 1, high on a crest. The way it
// runs turns from point to point, so the pattern cannot simply be laid along it (a point some kilometers from the origin
// would swing round it, and the streaks shear to nothing in every bend) nor pushed on for ever (it would wind up where fast
// water passes slow). It is laid along the two nearest of 16 fixed ways, and carried on for two seconds at a time: two of
// them half a spell apart, each faded out as it starts over.
float flowStreaks(vec2 p, vec2 way, float rate, float t) {
    float turn = atan(way.y, way.x) * (16.0 / 6.2831853);
    float first = floor(turn);
    float toNext = smoothstep(0.0, 1.0, turn - first);
    // (Each place starts over in its own time, or the whole stream would pulse.)
    float spell = t * 0.5 + noise2(p * 0.35) * 2.0;
    float sum = 0.0;
    float squares = 0.0;
    for (int k = 0; k < 2; k++) {
        float share = k == 0 ? 1.0 - toNext : toNext;
        if (share < 0.02) {
            continue;
        }
        float angle = mod(first + float(k), 16.0) * (6.2831853 / 16.0);
        vec2 d = vec2(cos(angle), sin(angle));
        vec2 q = vec2(dot(p, vec2(-d.y, d.x)), dot(p, d));
        for (int h = 0; h < 2; h++) {
            float at = spell + 0.5 * float(h);
            float phase = fract(at);
            float weight = share * (1.0 - abs(2.0 * phase - 1.0));
            // (Another part of the pattern each time.)
            float jump = 17.31 * mod(floor(at), 64.0) + 7.7 * float(h);
            float on = (phase - 0.5) * 2.0 * rate;
            sum += weight * (noise2(vec2(q.x * 3.4 + jump, (q.y - on) * 0.9)) * 0.6
                           + noise2(vec2(q.x * 8.5 - jump, (q.y - on * 1.25) * 2.3)) * 0.4 - 0.5);
            squares += weight * weight;
        }
    }
    // (Noises added up even each other out: as strong as one of them again.)
    return clamp(0.5 + sum / sqrt(max(squares, 1e-4)), 0.0, 1.0);
}

// Raindrops landing on the water: rings that spread from random points and die away. Returns the slope they add (xy) and
// how bright their crests are (z). Only where it rains, as many as it rains hard.
vec3 rainRipples(vec2 p, float t, float rain) {
    vec3 result = vec3(0.0);
    if (rain <= 0.01) {
        return result;
    }
    for (int k = 0; k < 3; k++) {
        vec2 q = p * (0.8 + 0.45 * float(k)) + vec2(17.3 * float(k), 5.1 * float(k));
        vec2 id = floor(q);
        vec2 f = fract(q) - 0.5;
        float h = hash31(vec3(id, float(k)));
        float on = step(hash31(vec3(id, float(k) + 9.0)), rain * 0.9);
        float age = fract(t * (0.7 + 0.5 * h) + h * 7.0);
        float r = length(f);
        float radius = age * 0.48;
        float ring = exp(-pow((r - radius) * 16.0, 2.0)) * (1.0 - age) * on;
        result.xy += normalize(f + vec2(1e-4)) * ring * 0.6;
        result.z += ring;
    }
    return result;
}

// Light from torches. normal need not be normalized. The HUD (fragOverlay) does not call this.
vec3 pointLight(vec3 world, vec3 normal) {
    vec3 sum = vec3(0.0);
    int count = int(ubo.pointCount.x + 0.5);
    if (count > 16) {
        count = 16;
    }
    // Past the furthest any of them reaches from the camera (pointColor[0].w, Renderer's gatherPointLights) none lights
    // anything: most of a town's pixels, which looked through all sixteen for nothing.
    vec3 fromCamera = world - ubo.camera.xyz;
    if (count == 0 || dot(fromCamera, fromCamera) > ubo.pointColor[0].w * ubo.pointColor[0].w) {
        return sum;
    }
    vec3 n = dot(normal, normal) > 0.0001 ? normalize(normal) : vec3(0.0, 1.0, 0.0);
    for (int i = 0; i < 16; i++) {
        if (i >= count) {
            break;
        }
        vec3 toLight = ubo.pointPos[i].xyz - world;
        // (Out of its reach: nothing, and no square root.)
        float reach = ubo.pointPos[i].w;
        if (dot(toLight, toLight) >= reach * reach) {
            continue;
        }
        float dist = length(toLight);
        float atten = clamp(1.0 - dist / max(ubo.pointPos[i].w, 0.001), 0.0, 1.0);
        atten *= atten;
        float shade = 0.22 + 0.78 * max(dot(n, toLight / max(dist, 0.001)), 0.0);
        sum += ubo.pointColor[i].rgb * atten * shade;
    }
    return sum;
}

void main() {
    // A bolt of lightning (blue below -0.5, see shader.vert): a white core in a blue glow, as bright as its strokes (GameObject::fade
    // holds that here). The branches go out before the trunk does.
    if (fragColor.b < -0.5) {
        float across = abs(fragTexCoord.x * 2.0 - 1.0);
        float core = 1.0 - smoothstep(0.08, 0.2, across);
        float glow = pow(1.0 - across, 3.0) * 0.5;
        float strength = clamp((fragFade - (1.0 - fragColor.r) * 0.45) * 1.7, 0.0, 1.0);
        float alpha = max(core, glow) * strength * fragTexCoord.y * exp(-fragDistance / 12000.0) * mix(1.0, 0.35, ubo.water.y);
        if (alpha < 0.004) {
            discard;
        }
        outColor = vec4(mix(vec3(0.62, 0.7, 1.0), vec3(1.0), core), alpha);
        return;
    }
    // A sky island's far mesh where its voxels are drawn.
    if (fragSky > 0.5 && fragSky < 1.5 && inTerrainView(fragWorld)) {
        discard;
    }
    // The edge of the drawn terrain, with the land far off drawn past it: over the last of the view the world is dithered
    // out (a fixed noise per screen pixel) and the far land in, on a few more pixels than the world leaves (the two are not
    // at the same spot on a pixel, and the nearer one covers the other). Not under a roof, where the far land is left out
    // and the fog is the cave's dark; not the sky's dome, the rain, the sky islands, nor what has no normal and is no
    // wall or pane (a nameplate, a waypoint's beam, smoke).
    if (ubo.skyInfo.z > 0.5 && fragOverlay < 0.5) {
        float noise = fract(52.9829189 * fract(dot(gl_FragCoord.xy + vec2(31.0, 17.0), vec2(0.06711056, 0.00583715))));
        if (fragSky > 1.5) {
            float edge = viewEdge(fragWorld) * (1.0 - ubo.sun.w);
            // Where the voxels are still on their way, the far land stands in for them (not under a roof: see above).
            if (ubo.sun.w < 0.5 && terrainHole(fragWorld)) {
                edge = 1.0;
            }
            if (edge <= 0.0 || noise >= edge * 1.5 + 0.05 || length(fragWorld.xz - ubo.camera.xz) > ubo.skyInfo.z) {
                discard;
            }
        } else if (fragSky < 0.5 && fragColor.r <= 1.5 && fragColor.b <= 2.5 && (dot(fragNormal, fragNormal) > 0.0001 || fragTexCoord.x > 4096.0)) {
            float edge = viewEdge(fragWorld) * (1.0 - ubo.sun.w);
            if (edge > 0.0 && noise < edge && !onSkyIsland(fragWorld)) {
                discard;
            }
        }
    }
    // Fading in or out (GameObject::fade): a fixed noise per screen pixel, so a mesh fading in and the one it replaces,
    // at minus its share, cover each pixel between them exactly once.
    if (fragFade != 0.0) {
        float noise = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
        if (fragFade > 0.0 ? noise >= fragFade : noise < -fragFade) {
            discard;
        }
    }
    // The wall around a land parcel (texture coordinate u marked above 8192, v from its foot to its top, see
    // Application::rebuildParcelWalls): the owner's shirt colour, see-through and dim, fading out going up, close to the
    // camera (walking through it) and into the fog. Slow bands drift up it.
    if (fragTexCoord.x > 8192.0) {
        float up = clamp(fragTexCoord.y, 0.0, 1.0);
        float sunHeight = normalize(ubo.sun.xyz).y;
        float day = dayFactor(sunHeight);
        float bands = 0.82 + 0.18 * sin((fragWorld.y - ubo.water.x * 0.35) * 5.0);
        float alpha = 0.55 * pow(1.0 - up, 0.85) * bands;
        alpha *= smoothstep(0.4, 2.0, fragDistance) * (1.0 - fogAmount(fragWorld));
        alpha *= 1.0 - 0.6 * ubo.water.y;
        if (alpha < 0.01) {
            discard;
        }
        vec3 color = fragColor * mix(0.45, 1.0, day) * mix(1.0, 0.3, ubo.sun.w);
        outColor = vec4(color, alpha);
        return;
    }
    // Window glass (u marked between 4096 and 8192, see Primitives::windowGlass; u - 5000 and v run 0 to 1 across the
    // pane), seen from either side: nearly clear with a faint green-blue tint, mirroring the sky more the more slanting the
    // view, a glint of the sun, and a few soft diagonal streaks of light so it reads as glass and not as a hole.
    if (fragTexCoord.x > 4096.0 && fragTexCoord.x < 8192.0) {
        vec3 sunDirection = normalize(ubo.sun.xyz);
        float day = dayFactor(sunDirection.y);
        vec3 toCamera = normalize(ubo.camera.xyz - fragWorld);
        vec3 n = dot(fragNormal, fragNormal) > 0.0001 ? normalize(fragNormal) : vec3(0.0, 0.0, 1.0);
        if (dot(n, toCamera) < 0.0) {
            n = -n;
        }
        float fresnel = 0.05 + 0.95 * pow(1.0 - max(dot(n, toCamera), 0.0), 5.0);
        // Seen from indoors there is no sky behind the camera to mirror, only the dim room.
        vec3 reflected = mix(skyColor(reflect(-toCamera, n)), vec3(0.03, 0.028, 0.025), ubo.sun.w);
        float across = fragTexCoord.x - 5000.0 + fragTexCoord.y * 0.8;
        float streak = smoothstep(0.8, 1.0, sin(across * 9.0)) * 0.6 + smoothstep(0.92, 1.0, sin(across * 23.0 + 1.3)) * 0.4;
        vec3 lightDirection = sunDirection.y > -0.03 ? sunDirection : -sunDirection;
        float glint = pow(max(dot(reflect(-lightDirection, n), toCamera), 0.0), 120.0) * smoothstep(0.0, 0.15, lightDirection.y)
                    * (1.0 - ubo.water.z) * (sunDirection.y > -0.03 ? 1.0 : 0.15);
        vec3 glass = fragColor * mix(0.10, 0.75, day) * mix(1.0, 0.3, ubo.sun.w) + pointLight(fragWorld, n) * 0.3;
        glass = mix(glass, reflected, clamp(fresnel * 1.5, 0.0, 1.0));
        glass += vec3(0.9) * streak * 0.15 * mix(0.2, 1.0, day);
        glass += vec3(1.0, 0.92, 0.75) * glint;
        float alpha = clamp(0.12 + 0.6 * fresnel + streak * 0.1 + glint, 0.0, 0.92);
        float fog = fogAmount(fragWorld);
        glass *= mix(vec3(1.0), vec3(0.45, 0.8, 0.9), ubo.water.y);
        alpha *= 1.0 - fog;
        if (alpha < 0.01) {
            discard;
        }
        outColor = seenThroughClouds(glass, alpha, fragWorld);
        return;
    }
    // The ground (its texture coordinate is marked with an offset in v) is mapped from three sides by where a point is in
    // the world and blended by the way the surface faces: a steep wall keeps the texture's size instead of streaking.
    // A shiny hybrid's part (u marked between 2048 and 4096, 3072 over the texture's, see Tomulo::beastShapeModel): drawn
    // with its own texture, and shimmering (below).
    vec2 texCoord = fragTexCoord;
    bool shiny = fragTexCoord.x > 2048.0 && fragTexCoord.x < 4096.0 && fragTexCoord.y <= 2048.0;
    if (shiny) {
        texCoord.x -= 3072.0;
    }
    vec4 texel;
    // A torch flame marks itself with red in (1.42, 1.5). Leaves stay at or under 1.4, the sky is above 1.5.
    vec3 tint = fragColor;
    float flame = 0.0;
    if (fragColor.r > 1.42 && fragColor.r < 1.5 && fragColor.g < 1.5 && fragColor.b < 2.5) {
        flame = 1.0;
        tint.r = 1.0;
    }
    vec3 litNormal = fragNormal;
    // How high the ground's surface stands here (0 to 1, the ground's texture; 0.5 for anything else).
    float surfaceHeight = 0.5;
    if (fragTexCoord.y > 2048.0) {
        vec3 weights = pow(abs(normalize(fragNormal)), vec3(4.0));
        weights /= weights.x + weights.y + weights.z;
        // A side that gives less than a hundredth is left out (the others share its part): on level ground, most of it, only
        // the lookup from above is made. Each is a filtered (anisotropic) lookup, and the three were half a millisecond of
        // a town's frame. (The slopes of the texture coordinates are taken for all three first: a lookup that some pixels
        // of a quad skip has none of its own.)
        weights *= step(vec3(0.01), weights);
        weights /= weights.x + weights.y + weights.z;
        // (Both scales are whole numbers of repeats in Renderer::PatternStep, and so are the turned ones below.)
        const float groundScale = 0.3125;
        const float broadScale = 0.078125;
        vec2 alongX = fragWorld.zy * groundScale;
        vec2 alongY = fragWorld.xz * groundScale;
        vec2 alongZ = fragWorld.xy * groundScale;
        vec2 dxX = dFdx(alongX), dyX = dFdy(alongX);
        vec2 dxY = dFdx(alongY), dyY = dFdy(alongY);
        vec2 dxZ = dFdx(alongZ), dyZ = dFdy(alongZ);
        vec4 fine = vec4(0.0);
        if (weights.x > 0.0) {
            fine += textureGrad(texSampler, alongX, dxX, dyX) * weights.x;
        }
        if (weights.y > 0.0) {
            fine += textureGrad(texSampler, alongY, dxY, dyY) * weights.y;
        }
        if (weights.z > 0.0) {
            fine += textureGrad(texSampler, alongZ, dxZ, dyZ) * weights.z;
        }
        // The same texture four times as large and turned, once, on a slant through the world so no wall streaks: what
        // repeats every 3.2 m never lines up with itself.
        vec2 slanted = vec2(fragWorld.x + 0.7 * fragWorld.y, fragWorld.z - 0.4 * fragWorld.y);
        vec4 broad = texture(texSampler, vec2(0.8 * slanted.x + 0.6 * slanted.y, 0.8 * slanted.y - 0.6 * slanted.x) * broadScale);
        // Which kind of ground this is (the mesh's uv, see Terrain::groundUv): grass, lumps, cracks or grains. Each channel of
        // the texture is the height of the surface of one (tools/generate_terrain_textures.py; alpha from 0.2).
        // (The far land's water is marked with v past 4097, see below: grains under it.)
        vec2 kindMark = vec2(max(fragTexCoord.x, 0.0), min(fragTexCoord.y - 4096.0, 1.0));
        // Where grass meets another ground the mesh blends the two over a cell (half a meter, 8 m on the land far off): instead
        // of a smear the one grows into the other in tufts and patches, by the heights of both and the patches below. The colour
        // follows: out of the blend the mesh gave it into the new one, by the two grounds' own colours (their ratio, so a
        // biome's tint and the shade in a hole stay).
        vec4 heights = fine * 0.6 + broad * 0.4;
        heights.a = (heights.a - 0.2) / 0.8;
        float smallPatches = tiledNoise(slanted / 5.0, 16384.0, 6.7);
        float other = max(kindMark.x, kindMark.y);
        if (other > 0.01 && other < 0.99 && fragTexCoord.x >= 0.0) {
            vec2 toward = kindMark / other;
            float grains = min(toward.x, toward.y);
            float otherHeight = heights.g * (toward.x - grains) + heights.b * (toward.y - grains) + heights.a * grains;
            float ragged = (otherHeight - heights.r) * 0.9 + (smallPatches - 0.5) * 0.7;
            float sharp = smoothstep(0.36, 0.64, other + ragged * 4.0 * other * (1.0 - other));
            // (Soil against rock runs through the same marks as grass does: it is not green.)
            sharp = mix(other, sharp, smoothstep(-0.06, -0.02, fragColor.g - fragColor.r));
            vec3 grainsColor = mix(vec3(0.86, 0.78, 0.52), vec3(0.93, 0.95, 0.98), smoothstep(0.72, 0.88, fragColor.b / max(fragColor.r, 0.01)));
            vec3 otherColor = vec3(0.52, 0.37, 0.24) * (toward.x - grains) + vec3(0.55, 0.55, 0.57) * (toward.y - grains) + grainsColor * grains;
            const vec3 grassColor = vec3(0.40, 0.62, 0.26);
            tint *= mix(grassColor, otherColor, sharp) / mix(grassColor, otherColor, other);
            kindMark = toward * sharp;
        }
        vec4 kinds = vec4((1.0 - kindMark.x) * (1.0 - kindMark.y), kindMark.x * (1.0 - kindMark.y), (1.0 - kindMark.x) * kindMark.y, kindMark.x * kindMark.y);
        float height = dot(heights, kinds);
        surfaceHeight = height;
        // Patches of tens of meters and of a few: nothing repeats in them, so a meadow seen from afar is not one flat colour.
        // Grass goes from lush to dry, anything else a little lighter or darker.
        float patches = tiledNoise(slanted / 16.0, 5120.0, 5.3) * 0.62 + smallPatches * 0.38;
        patches = smoothstep(0.22, 0.78, patches);
        // And over a whole hillside: a deep green one beside a dry one, rock and sand darker and lighter. (With the blades'
        // in grass.vert: the two must be the same.)
        float broadPatches = smoothstep(0.2, 0.8, tiledNoise(slanted / 64.0, 1280.0, 2.7));
        // (Snow keeps its white: its drifts are drawn by the light below.)
        vec3 plain = tint;
        tint *= mix(vec3(mix(0.88, 1.1, broadPatches)), mix(vec3(0.78, 0.92, 0.86), vec3(1.24, 1.07, 0.84), broadPatches), kinds.x);
        tint *= mix(vec3(mix(0.9, 1.1, patches)), mix(vec3(0.86, 1.0, 0.9), vec3(1.1, 1.03, 0.84), patches) * mix(vec3(0.84, 1.0, 0.92), vec3(1.08, 1.02, 0.92), height), kinds.x);
        // Blade tips and the tops of stones are lighter than what lies between them (the old texture's mean, so the ground
        // is as bright as before from afar). Snow is white all over: it keeps only a little of it.
        float pale = smoothstep(0.62, 0.8, min(fragColor.r, min(fragColor.g, fragColor.b)));
        tint = mix(tint, plain * mix(0.96, 1.02, patches), pale);
        texel = vec4(vec3(mix(0.69, mix(0.36, 1.02, height), mix(1.0, 0.3, pale))), 1.0);
        // The mesh's colours are pale ones (the screen shows them much brighter, see the end of main): each ground is taken down
        // to its own depth here, near and far alike. Grass the most (grass.vert's grassDepth is the same), snow up to white.
        vec3 depthOfColor = vec3(0.58, 0.69, 0.45) * kinds.x + vec3(0.66, 0.60, 0.54) * kinds.y + vec3(0.68, 0.64, 0.59) * kinds.z
                          + mix(vec3(0.96, 0.84, 0.64), vec3(0.80), smoothstep(0.72, 0.88, fragColor.b / max(fragColor.r, 0.01))) * kinds.w;
        texel.rgb *= mix(depthOfColor, vec3(1.24), pale * kinds.w);
        // The light falls on those heights too (near by; afar they are smaller than a pixel). The slope is read off the screen,
        // as far as the height changes from pixel to pixel, against how far the ground moves (the mesh's own numbers, which
        // are small anywhere in the world; a chunk's mesh is only moved).
        float reliefHere = (1.0 - smoothstep(14.0, 48.0, fragDistance)) * mix(1.0, 0.4, pale);
        // Snow and sand lie in drifts besides, some meters from one to the next, which show much further off.
        float drifts = (1.0 - smoothstep(90.0, 260.0, fragDistance)) * kinds.w;
        if ((reliefHere > 0.0 || drifts > 0.0) && dot(fragNormal, fragNormal) > 0.0001) {
            // (Rock's cracks are deeper than what lies between blades or grains.)
            float reliefMeters = mix(0.05, 0.08, kinds.z) * reliefHere;
            float driftMeters = 0.42 * drifts;
            vec3 n = normalize(fragNormal);
            vec3 stepX = dFdx(fragDirection);
            vec3 stepY = dFdy(fragDirection);
            vec3 acrossX = cross(stepY, n);
            vec3 acrossY = cross(n, stepX);
            float area = dot(stepX, acrossX);
            float raisedX = dFdx(height) * reliefMeters + dFdx(smallPatches) * driftMeters;
            float raisedY = dFdy(height) * reliefMeters + dFdy(smallPatches) * driftMeters;
            litNormal = abs(area) * n - sign(area) * (raisedX * acrossX + raisedY * acrossY);
            if (dot(litNormal, litNormal) < 1.0e-16) {
                litNormal = n;
            }
        }
    } else {
        texel = texture(texSampler, texCoord);
        // A tree of the land far off (Terrain's appendFarTree): the vertices' colours are its own. Its facets are lit flat, as
        // the near trees' are, as long as one is some pixels wide (its slope is read off the screen).
        if (fragTexCoord.x < -4.0 && fragSky > 0.5) {
            texel = vec4(1.0);
            float flatly = 1.0 - smoothstep(450.0, 900.0, fragDistance);
            vec3 face = cross(dFdx(fragDirection), dFdy(fragDirection));
            float size = length(face);
            if (flatly > 0.0 && size > 1.0e-9) {
                face *= (dot(face, fragNormal) < 0.0 ? -1.0 : 1.0) / size;
                litNormal = mix(normalize(fragNormal), face, flatly * 0.7);
            }
        }
    }
    vec4 albedo = texel * vec4(tint, 1.0);
    // Fully transparent texels (the background of names in the world) draw nothing, not even depth.
    if (albedo.a < 0.1) {
        discard;
    }
    // The sky dome marks itself with a vertex colour above 1: it is painted from the time of day.
    if (fragColor.r > 1.5) {
        // Under a roof the sky seen through the far end of a tunnel (past the distance the world is drawn to) is as
        // dark as the fog there, so the end of a long corridor doesn't glow.
        vec3 direction = normalize(fragDirection);
        vec4 cloud = clouds(ubo.camera.xyz, direction, 1.0e9, 14);
        // The lightning lights the clouds the most on its own side of the sky.
        float towardsFlash = max(dot(normalize(direction.xz + vec2(1e-4, 0.0)), ubo.storm.zw), 0.0);
        vec3 flash = vec3(0.7, 0.76, 1.0) * ubo.storm.y * pow(towardsFlash, 4.0) * smoothstep(-0.05, 0.2, direction.y);
        outColor = vec4((skyColor(direction) * cloud.a + cloud.rgb + flash) * mix(1.0, 0.004, ubo.sun.w), 1.0);
        return;
    }
    // A drop of rain (vertex colour blue above 2.5, see shader.vert): a thin soft streak, bright at the bottom, that fades
    // out near the camera and at the edges of the box of rain.
    if (fragColor.b > 2.5) {
        float edge = 1.0 - smoothstep(0.15, 1.0, abs(fragTexCoord.x * 2.0 - 1.0));
        float fade = (1.0 - smoothstep(7.0, 11.0, abs(fragWorld.y - ubo.camera.y)))
                   * smoothstep(1.5, 3.5, fragDistance)
                   * (1.0 - smoothstep(10.0, 15.0, length(fragWorld.xz - ubo.camera.xz)));
        float alpha = edge * (1.0 - 0.7 * fragTexCoord.y) * fade * 0.6 * (1.0 - ubo.sun.w) * (1.0 - ubo.water.y);
        vec3 tone = vec3(0.75, 0.82, 0.95);
        if (ubo.season.y > 0.0) {
            // A snowflake (Christmas): a soft white dot.
            float round = 1.0 - smoothstep(0.25, 0.5, length(fragTexCoord - vec2(0.5)));
            alpha = round * fade * 0.9 * (1.0 - ubo.sun.w) * (1.0 - ubo.water.y);
            tone = vec3(0.95, 0.97, 1.0);
        }
        if (alpha < 0.02) {
            discard;
        }
        outColor = vec4(tone * mix(0.12, 1.0, dayFactor(normalize(ubo.sun.xyz).y)), alpha);
        return;
    }
    vec3 sunDirection = normalize(ubo.sun.xyz);
    // The water marks itself with a vertex colour green above 1. The top is a moving surface that shows the
    // sky and the sun. A side (blue above 0) is the body of the column, lit by its real normal.
    if (fragColor.g > 1.5) {
        if (inShipHold(fragWorld)) {
            discard;
        }
        float day = dayFactor(sunDirection.y);
        vec3 deep = mix(vec3(0.004, 0.015, 0.03), vec3(0.03, 0.17, 0.23), day);
        // Falling water (blue above 1.5): a waterfall's sheet (Terrain::buildWaterMesh) or the stream from a bucket. A soft
        // strand with the light on its real face, not a mirror and not a hard square: it fades out at its sides (u at 0
        // and 1; sheets side by side meet at u 0.5), streaks run down it, and it foams at its foot (v near 1).
        if (fragColor.b > 1.5 && fragColor.b < 2.5) {
            float across = smoothstep(0.0, 0.28, fragTexCoord.x) * smoothstep(0.0, 0.28, 1.0 - fragTexCoord.x);
            float alpha = 0.78 * across;
            // (Along the sheet, whichever way it faces: x and z both run along one on the slant.)
            float beside = fragTexCoord.x * 6.0 + (fragWorld.x + fragWorld.z) * 2.6;
            float drop = ubo.water.x;
            float streak = noise2(vec2(beside * 1.0, fragWorld.y * 0.55 + drop * 2.9)) * 0.45
                         + noise2(vec2(beside * 2.7 + 9.0, fragWorld.y * 1.1 + drop * 5.1)) * 0.35
                         + noise2(vec2(beside * 6.1 + 3.0, fragWorld.y * 2.6 + drop * 9.0)) * 0.2;
            // It boils up white where it lands, in clots that come and go.
            float boil = noise2(vec2(beside * 1.9, fragWorld.y * 3.0 - drop * 1.7)) * 0.5 + noise2(vec2(beside * 4.3, fragWorld.y * 5.0 + drop * 3.1)) * 0.5;
            float foam = smoothstep(0.55, 1.0, fragTexCoord.y + (boil - 0.5) * 0.5);
            vec3 n = dot(fragNormal, fragNormal) > 0.0001 ? normalize(fragNormal) : vec3(0.0, 0.0, 1.0);
            vec3 lightDirection = sunDirection.y > -0.03 ? sunDirection : -sunDirection;
            float light = 0.55 + 0.45 * abs(dot(n, lightDirection));
            vec3 body = mix(vec3(0.004, 0.014, 0.02), vec3(0.045, 0.15, 0.18), day) * light * (0.85 + 0.6 * streak);
            // Strands of white with clear water between them.
            float strand = smoothstep(0.46, 0.74, streak);
            body = mix(body, vec3(0.80, 0.88, 0.92) * light * mix(0.12, 1.1, day), clamp(strand * 0.72 + foam * 0.8, 0.0, 1.0));
            alpha *= mix(0.72, 1.12, max(strand, foam));
            body += pointLight(fragWorld, n) * 0.5;
            float fog = fogAmount(fragWorld);
            body = mix(body, hazeColor(sunDirection.y, fog), fog);
            alpha = max(alpha, 0.9 * foam * across);
            if (alpha < 0.03) {
                discard;
            }
            outColor = seenThroughClouds(body, mix(alpha, 1.0, fog), fragWorld);
            return;
        }
        if (fragColor.b > 0.5 && dot(fragNormal, fragNormal) > 0.0001) {
            vec3 n = normalize(fragNormal);
            vec3 lightDirection = sunDirection.y > -0.03 ? sunDirection : -sunDirection;
            float light = 0.5 + 0.5 * max(dot(n, lightDirection), 0.0);
            vec3 body = deep * light * 1.6;
            float fog = fogAmount(fragWorld);
            body = mix(body, hazeColor(sunDirection.y, fog), fog);
            float alpha = 0.8;
            outColor = seenThroughClouds(body, mix(alpha, 1.0, fog), fragWorld);
            return;
        }
        vec3 toCamera = normalize(ubo.camera.xyz - fragWorld);
        // Poured water (red above 0.2, see Terrain::buildWaterMesh): how deep it is over the ground (red - 0.3 meters) and
        // which way it runs (the normal's x and z). The lake's sheet: how deep it is near its shore (green - 2.2 meters, see
        // TerrainView::buildWaterColumn), and it does not run.
        bool poured = fragColor.r > 0.2;
        float depth = poured ? fragColor.r - 0.3 : fragColor.g - 2.2;
        vec2 flow = poured && fragNormal.y > 0.001 ? fragNormal.xz / fragNormal.y : vec2(0.0);
        float speed = length(flow);
        float running = smoothstep(0.03, 0.35, speed);
        // Running water: streaks drawn out along the flow that move with it, foam on their crests.
        vec2 along = speed > 1e-4 ? flow / speed : vec2(1.0, 0.0);
        vec2 across = vec2(-along.y, along.x);
        float rate = 0.7 + 2.6 * min(speed, 1.3);
        // (Only where it runs: on a lake, the sea and a still pool there are none, and their noise is not worked out.)
        float streaks = 0.5;
        if (running > 0.0) {
            streaks = flowStreaks(fragWorld.xz, along, rate, ubo.water.x);
        }
        // White on the crests, more of it the faster it runs: a brook on a gentle slope is clear, a rapid is white.
        float rapid = smoothstep(0.15, 1.2, speed);
        float foam = smoothstep(mix(0.72, 0.50, rapid), mix(0.92, 0.74, rapid), streaks) * running;
        // A lake's shore: a line of foam that washes in and out over the last decimeter, broken up along the way.
        if (!poured && depth < 0.17 && fragDistance < 160.0) {
            float wash = 0.055 + 0.035 * sin(ubo.water.x * 0.9 + noise2(fragWorld.xz * 0.25) * 9.0);
            float lace = noise2(fragWorld.xz * 5.0 + vec2(ubo.water.x * 0.32, -ubo.water.x * 0.27)) * 0.5 + noise2(fragWorld.xz * 13.0 - ubo.water.x * 0.3) * 0.5;
            // (Sharp towards the shore, thinning out behind.)
            float line = smoothstep(0.0, 0.015, depth - wash + 0.03) * (1.0 - smoothstep(0.0, 0.07, depth - wash));
            foam = max(foam, line * smoothstep(0.38, 0.7, lace) * 0.6 * (1.0 - smoothstep(40.0, 160.0, fragDistance)));
        }
        // The storm makes the waves choppier, and every drop makes a ring.
        vec3 ripples = rainRipples(fragWorld.xz, ubo.water.x, ubo.water.z);
        // (The waves shader.vert moves the surface by are 1.5 times these: the same here on still water.)
        // (Their light is broken up by the wind's ripples: alone they are four straight sines, which showed as stripes from
        // shore to shore. So they fade first, the further off the more of them lie in one look.)
        float rough = 1.0 + 1.3 * ubo.water.z;
        vec2 slope = waveSlope(fragWorld.xz, ubo.water.x) * rough * mix(1.5, 0.4, running) * mix(0.75, 0.12, smoothstep(10.0, 90.0, fragDistance));
        slope += windRipples(fragWorld.xz, ubo.water.x, fragDistance) * rough * mix(poured ? 0.6 : 1.0, 0.35, running) + ripples.xy;
        slope += across * (streaks - 0.5) * 0.55 * running;
        // Far off the waves are smaller than a pixel: they would only flicker in a pattern, so the water lies flat there.
        slope *= 1.0 - smoothstep(160.0, 420.0, fragDistance);
        vec3 n = normalize(vec3(-slope.x, 1.0, -slope.y));
        float fresnel = 0.04 + 0.96 * pow(1.0 - max(dot(n, toCamera), 0.0), 4.0);
        // (Seen aslant, it is the near sides of the waves one sees, and they mirror the sky higher up than flat water would:
        // blue, not the white of the horizon.)
        vec3 mirrored = reflect(-toCamera, n);
        mirrored = normalize(vec3(mirrored.x, max(abs(mirrored.y), 0.02) + 0.13, mirrored.z));
        vec4 reflectedClouds = clouds(fragWorld, mirrored, 1.0e9, 4);
        // (Running water is too broken up to mirror a cloud: only shreds of their edges showed in it.)
        reflectedClouds = mix(reflectedClouds, vec4(0.0, 0.0, 0.0, 1.0), running);
        vec3 reflected = skyColor(mirrored) * reflectedClouds.a + reflectedClouds.rgb;
        // The lake's own colour, by how deep it is (u, see TerrainView::buildWaterColumn): green over the shallows, blue and dark
        // over the deep.
        float meters = poured ? max(depth, 0.0) : max(fragTexCoord.x, 0.0);
        vec3 body = mix(mix(vec3(0.005, 0.02, 0.03), vec3(0.035, 0.20, 0.21), day), mix(vec3(0.002, 0.008, 0.02), vec3(0.010, 0.075, 0.14), day), 1.0 - exp(-meters * 0.45));
        vec3 water = mix(body, reflected, clamp(fresnel * 1.2, 0.0, 1.0));
        // The glint of the sun (or the moon) on the waves.
        vec3 lightDirection = sunDirection.y > -0.03 ? sunDirection : -sunDirection;
        float glint = pow(max(dot(reflect(-lightDirection, n), toCamera), 0.0), 260.0) * smoothstep(0.0, 0.15, lightDirection.y);
        water += vec3(1.0, 0.9, 0.7) * 1.5 * glint * (sunDirection.y > -0.03 ? 1.0 : 0.15) * (1.0 - ubo.water.z);
        water += vec3(0.55, 0.62, 0.7) * clamp(ripples.z, 0.0, 1.0) * 0.5 * mix(0.15, 1.0, day);
        // Running water is stirred up (lighter) and white where it foams.
        water = mix(water, vec3(0.075, 0.18, 0.20) * mix(0.15, 1.0, day), running * 0.45);
        // (Steep and fast it is full of air: paler, as the falls it turns into.)
        water = mix(water, vec3(0.42, 0.54, 0.58) * mix(0.12, 1.0, day), rapid * running * (0.12 + 0.35 * streaks));
        water = mix(water, vec3(0.86, 0.91, 0.93) * mix(0.12, 1.0, day), foam * 0.75);
        water += pointLight(fragWorld, n);
        float fog = fogAmount(fragWorld);
        water = mix(water, hazeColor(sunDirection.y, fog), fog);
        // The bed shows through clear shallows and is lost some three meters down.
        float murky = poured ? 0.55 + 0.1 * running : mix(0.42, 0.97, 1.0 - exp(-meters * 0.85));
        float alpha = max(murky, mix(0.62, 0.96, clamp(fresnel * 1.3, 0.0, 1.0)) * smoothstep(0.02, 0.3, fresnel));
        // Shallow water shows the ground through it and has no hard edge: it fades out where it thins to nothing.
        // (Only the last 2.5 cm: a pond a few centimetres deep is still plainly water.)
        float shallow = smoothstep(0.0, mix(0.025, 0.06, running), depth);
        alpha = mix(alpha * shallow, max(alpha * shallow, 0.85), foam * smoothstep(-0.01, 0.015, depth));
        if (alpha < 0.01) {
            discard;
        }
        outColor = seenThroughClouds(water, mix(alpha, 1.0, fog), fragWorld);
        return;
    }
    // Christmas's snow (ubo.season.x): a white dusting on what faces up (the ground, roofs, the tops of leaves and stones), in
    // drifts and with bare patches, none on what something shelters near the camera (the rain's shelter map: a floor under a
    // roof, a cave), and none on the HUD.
    if (ubo.season.x > 0.001 && fragOverlay < 0.5 && flame < 0.5 && dot(fragNormal, fragNormal) > 0.0001) {
        float facing = smoothstep(0.5, 0.86, normalize(fragNormal).y);
        if (facing > 0.0) {
            vec2 slantedSnow = vec2(fragWorld.x + 0.7 * fragWorld.y, fragWorld.z - 0.4 * fragWorld.y);
            // Fields of it some 50 m wide, broken up in drifts of 9 m and 2: each size only as far off as it is wider than some
            // pixels (seen aslant, a few hundred meters off, the small ones ran together into streaks and a grey flicker).
            float drifts = 0.5 + (tiledNoise(slantedSnow / 51.2, 1600.0, 4.6) - 0.5) * 0.75;
            float near9 = 1.0 - smoothstep(400.0, 1500.0, fragDistance);
            float near2 = 1.0 - smoothstep(60.0, 220.0, fragDistance);
            if (near9 > 0.0) {
                drifts += (tiledNoise(slantedSnow / 9.0, 16384.0, 3.1) - 0.5) * 0.5 * near9;
            }
            if (near2 > 0.0) {
                drifts += (tiledNoise(slantedSnow / 2.3, 16384.0, 9.4) - 0.5) * 0.35 * near2;
            }
            // (On the ground its edge runs between the stones and the blades, the hollows filled first; far off, softly.)
            float edge = mix(0.045, 0.075, smoothstep(20.0, 120.0, fragDistance));
            float lying = drifts + (0.5 - surfaceHeight) * 0.22;
            float cover = ubo.season.x * facing * smoothstep(0.415 - edge, 0.415 + edge, lying);
            if (fragWorld.y < shelterTop(fragWorld.xz) - 0.6) {
                cover = 0.0;
            }
            // (The far trees keep their colour through it: on the near ones it lies in caps, with the needles dark between.)
            if (fragSky > 0.5 && fragTexCoord.x < -4.0) {
                cover *= 0.5;
            }
            albedo.rgb = mix(albedo.rgb, vec3(0.86, 0.89, 0.94), cover * 0.94);
            // It lies over the cracks and the stones: smooth.
            litNormal = mix(normalize(litNormal), normalize(fragNormal), cover * 0.75);
        }
    }
    vec3 color;
    if (dot(fragNormal, fragNormal) > 0.0001) {
        // The sun by day and the moon by night light the world from above; around dusk neither does much.
        vec3 sunDir = normalize(ubo.sun.xyz);
        float sunHeight = sunDir.y;
        float day = dayFactor(sunHeight);
        vec3 lightDirection = sunHeight > -0.03 ? sunDir : -sunDir;
        vec3 sunLight = mix(vec3(1.0, 0.62, 0.38), vec3(1.0, 0.99, 0.95), smoothstep(0.0, 0.45, sunHeight));
        vec3 moonLight = vec3(0.30, 0.38, 0.62);
        // (What is on the HUD is lit evenly.)
        vec3 ambient = fragOverlay < 0.5 ? skyLight(normalize(litNormal).y, day) : mix(vec3(0.10, 0.12, 0.21), vec3(0.35), day);
        vec3 light = mix(moonLight * 0.45, sunLight * (fragOverlay < 0.5 ? 0.76 : 0.65), day);
        // Moonlight is dimmer than the sun and goes out when the moon is under the horizon too.
        float source = sunHeight > -0.03 ? 1.0 : smoothstep(0.03, 0.2, -sunHeight);
        float diffuse = max(dot(normalize(litNormal), lightDirection), 0.0);
        // Shadows from things in the light's way: the ground over a dungeon keeps the sun out, a hole lets it in.
        // The light goes out before it grazes the horizon (its shadows would be streaks).
        diffuse *= smoothstep(0.0, 0.1, lightDirection.y);
        float roofed = ubo.sun.w;
        // (Not for what is held up to the eyes: the HUD's icons, which would flicker in the shadow map.)
        // The options menu's shadow setting: y is 1 when shadows are on, z the map's texel size (1 / its
        // resolution), both packed into the otherwise unused end of pointCount (see Renderer::drawFrame).
        if (ubo.pointCount.y > 0.5 && diffuse > 0.0 && fragDistance > 0.5) {
            diffuse *= shadowAmount(fragShadow, 1.0 - roofed, ubo.pointCount.z);
        }
        // The shadows of the clouds drift over the ground, and the sky islands' lie on it.
        if (diffuse > 0.0 && fragOverlay < 0.5) {
            diffuse *= cloudShadow(fragWorld, lightDirection) * skyShade(fragWorld, lightDirection);
        }
        // Under an island less of the sky lights the ground.
        if (fragOverlay < 0.5 && ubo.skyInfo.x > 0.5) {
            ambient *= skyAmbient(fragWorld);
        }
        // Under a roof the sky gives no ambient light either: caves are dark.
        ambient *= mix(1.0, 0.12, roofed) * (1.0 - 0.2 * ubo.water.z);
        light *= 1.0 - 0.6 * ubo.water.z;
        // A storm darkens the land (not the HUD), and the lightning lights what faces up the most, wherever it is off.
        if (fragOverlay < 0.5) {
            ambient *= 1.0 - 0.35 * ubo.storm.x;
            light *= 1.0 - 0.35 * ubo.storm.x;
        }
        vec3 lighting = ambient + light * diffuse * source;
        if (fragOverlay < 0.5) {
            lighting += pointLight(fragWorld, normalize(litNormal));
            lighting += vec3(0.62, 0.68, 0.88) * ubo.storm.y * (0.4 + 0.6 * max(normalize(litNormal).y, 0.0)) * (1.0 - roofed);
        }
        // The flame itself stays bright at night, and flickers. On the hotbar it is only a hint.
        vec3 emission = vec3(0.0);
        if (flame > 0.5) {
            float flick = 0.84 + 0.16 * sin(ubo.water.x * 13.0 + fragWorld.y * 9.0);
            emission = vec3(1.15, 0.95 * fragColor.g, 0.85 * fragColor.b) * flick * (fragOverlay > 0.5 ? 0.22 : 1.0);
        }
        // Lava (ground with u below 0, see Terrain::groundUv): a melt that runs. The whole pattern moves downhill along the
        // surface (the ground's normal leans that way), faster the steeper, and drifts slowly on a level pool; on it plates
        // of dark crust, broken up the more it runs, with the melt glowing between them, white hot in the cracks along
        // their edges; the melt's heat wanders in it and pulses, and here and there a bubble swells bright and bursts. The
        // melt is glassy (the sun or the moon glints on it); none of the ground's texture (sand's grains) is on it, and
        // it is lit by its own glow, not by the day. It blends out over the edge of a pool, where the ground's own look
        // comes back.
        float lava = fragTexCoord.y > 2048.0 ? clamp(-fragTexCoord.x, 0.0, 1.0) : 0.0;
        if (lava > 0.0) {
            float t = ubo.water.x;
            vec3 n = normalize(fragNormal);
            float slope = length(n.xz) / max(n.y, 0.05);
            vec2 downhill = slope > 1.0e-3 ? normalize(n.xz) : vec2(0.6, 0.8);
            // (Slow: 1 to 16 cm a second, about as fast as the flow's front creeps, Terrain::LavaFrontPasses. At 3 to 48 it
            // looked like running water.)
            float run = 0.01 + 0.1 * min(slope, 1.5);
            vec2 p = fragWorld.xz + vec2(fragWorld.y * 0.7, -fragWorld.y * 0.4) - downhill * (t * run);
            // The plates (two sizes of them) drift with the melt; the finer churn of the heat moves a little faster, and
            // across them, so the melt is seen running under the crust.
            float plates = noise2(p * 0.9) * 0.6 + noise2(p * 2.4 + vec2(7.1, 3.3) - downhill * (t * run * 0.3)) * 0.4;
            float breakUp = min(slope, 1.0);
            float crust = smoothstep(0.44 - 0.1 * breakUp, 0.6, plates);
            float crack = (1.0 - smoothstep(0.0, 0.06, abs(plates - 0.5))) * (1.0 - 0.6 * breakUp);
            float heat = noise2(p * 3.5 - downhill * (t * run * 0.6) + vec2(0.0, t * 0.05)) * 0.55
                       + noise2(p * 8.0 - downhill * (t * run * 1.3) + vec2(t * 0.06, 0.0)) * 0.45;
            float pulse = 0.9 + 0.1 * sin(t * 0.6 + plates * 12.0);
            float seed = hash31(vec3(floor(p * 1.6), 7.0));
            float bubble = pow(max(sin(t * (1.2 + seed) * 0.7 + seed * 40.0), 0.0), 16.0) * step(0.78, seed) * (1.0 - crust);
            vec3 cool = vec3(0.5, 0.05, 0.0);
            vec3 hot = vec3(1.0, 0.42, 0.05);
            vec3 white = vec3(1.4, 1.05, 0.6);
            vec3 melt = mix(cool, hot, smoothstep(0.3, 0.7, heat));
            melt = mix(melt, white, smoothstep(0.72, 0.95, heat) * 0.5 + bubble);
            vec3 crustColor = vec3(0.1, 0.07, 0.06);
            // The glint of the light on the glassy melt, not on the crust.
            vec3 toCamera = normalize(ubo.camera.xyz - fragWorld);
            float glint = pow(max(dot(reflect(-lightDirection, n), toCamera), 0.0), 36.0) * smoothstep(0.0, 0.15, lightDirection.y) * source;
            vec3 surface = mix(melt * 0.25, crustColor, crust);
            albedo.rgb = mix(albedo.rgb, surface, lava);
            vec3 glow = melt * (1.0 - crust) * pulse * 1.7
                      + white * crack * 0.9
                      // (The crust is thin: the melt under it shows through a little, and lights it from below.)
                      + melt * crust * 0.12
                      + vec3(1.0, 0.8, 0.5) * glint * (1.0 - crust) * 0.35;
            emission += glow * lava;
        }
        // Snow glitters in the light close by: a crystal here and there that happens to face right.
        if (fragTexCoord.y > 4096.5 && fragTexCoord.x > 0.5 && fragSky < 0.5 && diffuse > 0.0 && fragDistance < 30.0) {
            float white = smoothstep(0.72, 0.9, min(fragColor.r, min(fragColor.g, fragColor.b)));
            vec3 crystal = floor(fragDirection * 36.0);
            float turned = hash31(crystal + floor(dot(normalize(ubo.camera.xyz - fragWorld), vec3(31.0, 17.0, 23.0))));
            float spark = smoothstep(0.994, 1.0, turned) * (1.0 - smoothstep(0.2, 0.5, length(fract(fragDirection * 36.0) - 0.5)));
            emission += light * diffuse * source * spark * white * 1.6 * (1.0 - smoothstep(12.0, 30.0, fragDistance));
        }
        // A shiny hybrid: its coat takes on colours that run over it as it moves and turns, brightest at its edges, with
        // glints that twinkle here and there; it glows a little by itself, so it is seen at night too.
        if (shiny) {
            vec3 n = normalize(fragNormal);
            vec3 toCamera = normalize(ubo.camera.xyz - fragWorld);
            float facing = max(dot(n, toCamera), 0.0);
            float t = ubo.water.x;
            float hue = fract(0.35 * dot(fragWorld, vec3(0.7, 1.0, 0.5)) + 0.8 * (1.0 - facing) + 0.07 * t);
            vec3 sheen = 0.55 + 0.45 * cos(6.2831853 * (hue + vec3(0.0, 0.33, 0.67)));
            albedo.rgb = mix(albedo.rgb, albedo.rgb * sheen * 1.6, 0.55);
            float rim = pow(1.0 - facing, 3.0);
            float seed = hash31(floor(fragWorld * 14.0));
            float twinkle = pow(max(sin(t * 3.0 + seed * 40.0), 0.0), 12.0) * step(0.9, seed);
            emission += sheen * (0.06 + 0.5 * rim) + vec3(1.0, 0.97, 0.9) * twinkle * 1.6;
        }
        // (Colours here are linear: the screen shows them much brighter, so the fog of a cave must be nearly black.)
        // A sky island (its far mesh, or its voxels near) is hazed by its distance alone, a little less than the land's haze.
        float fog = fragSky > 0.5 || (ubo.skyInfo.x > 0.5 && onSkyIsland(fragWorld)) ? airHaze(fragDistance) * (1.0 - roofed) : fogAmount(fragWorld);
        // The land far off goes into the haze altogether where it ends.
        if (fragSky > 1.5) {
            fog = 1.0 - (1.0 - fog) * (1.0 - farFog(fragWorld)) * (1.0 - smoothstep(0.6, 0.97, length(fragWorld.xz - ubo.camera.xz) / ubo.skyInfo.z));
        }
        vec3 fogColor = hazeColor(sunHeight, fog) * mix(1.0, 0.004, roofed);
        vec3 lit = albedo.rgb * lighting + emission;
        // The water of the land far off (Terrain::buildFarGroundMesh: its bed's colour, v from 4097 to 4099 over the shore):
        // as a lake's sheet from here, flat: the deep's colour and the sky mirrored in it by the slant of the view, the bed
        // showing through from above.
        if (fragSky > 1.5 && fragTexCoord.y > 4097.0) {
            vec3 toCamera = normalize(ubo.camera.xyz - fragWorld);
            float fresnel = 0.04 + 0.96 * pow(1.0 - max(toCamera.y, 0.0), 4.0);
            vec3 deep = mix(vec3(0.004, 0.015, 0.03), vec3(0.03, 0.17, 0.23), day);
            // (Over the shore's cell from its shallows' colour to its deep's; the sky as the waves mirror it, see the lakes.)
            float offshore = clamp((fragTexCoord.y - 4097.0) * 0.5, 0.0, 1.0);
            deep = mix(mix(vec3(0.005, 0.02, 0.03), vec3(0.035, 0.20, 0.21), day), mix(vec3(0.002, 0.008, 0.02), vec3(0.012, 0.085, 0.15), day), offshore);
            vec3 mirrored = reflect(-toCamera, vec3(0.0, 1.0, 0.0));
            vec3 sheet = mix(deep, skyColor(normalize(vec3(mirrored.x, abs(mirrored.y) + 0.13, mirrored.z))), clamp(fresnel * 1.2, 0.0, 1.0));
            float cover = mix(0.6, 0.97, offshore);
            lit = mix(lit, mix(lit, sheet, cover), clamp((fragTexCoord.y - 4097.0) * 0.5, 0.0, 1.0));
        }
        color = mix(lit, fogColor, fog);
        // Under water everything is tinted green blue even close by and fades into the murk quickly (in a cave, a dark
        // murk: no daylight comes down to it).
        vec3 murk = underwaterColor(sunHeight) * mix(1.0, 0.15, roofed);
        color *= mix(vec3(1.0), vec3(0.45, 0.8, 0.9), ubo.water.y);
        color = mix(color, murk, ubo.water.y * (0.2 + 0.8 * (1.0 - exp(-fragDistance * 0.22))));
        if (fragOverlay < 0.5) {
            outColor = seenThroughClouds(color, albedo.a, fragWorld);
            return;
        }
    } else {
        color = albedo.rgb;
    }
    outColor = vec4(color, albedo.a);
}
