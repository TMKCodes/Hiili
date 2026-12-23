#version 450

// The grass: a blade per instance and no mesh at all, its points worked out here from gl_VertexIndex (a triangle strip of
// two points a segment and one at the tip, see CommandBuffers::record). What a blade is comes from Tomulo::GrassBlade,
// made on the terrain workers (TerrainView::plantTrees). The blades are in the order of their rank, so a far column draws
// only the first of them.
//
// The light is shader.frag's, worked out for the whole blade here except the shadow map, which is looked up per pixel
// (grass.frag). The helpers below are shader.frag's too.

layout(set = 0, binding = 0) uniform UniformBufferObject {
    mat4 view;
    mat4 proj;
    vec4 sun;
    mat4 lightViewProj;
    vec4 camera;
    vec4 water;
    vec4 pointCount;
    vec4 pointPos[16];
    vec4 pointColor[16];
    vec4 storm;
    // (shader.vert's, up to the season: only that is read here.)
    vec4 rainShelter;
    vec4 rainTops[576];
    vec4 skyInfo;
    vec4 skyA[16];
    vec4 skyB[16];
    uvec4 skyC[16];
    vec4 skyReach[4];
    vec4 holeInfo;
    uvec4 holeBits[32];
    vec4 fixedShift;
    vec4 holdInfo;
    vec4 holdA[8];
    vec4 holdB[8];
    // x: how much snow lies on what faces up (Christmas, Renderer::setSeason).
    vec4 season;
} ubo;

// corner: xyz the column's corner from the camera; w the segments of a blade of this column. reach: how far the grass goes
// (Renderer::setGrassReach; distances count as divided by it).
layout(set = 0, binding = 2) uniform sampler2D cloudField;

layout(push_constant) uniform Column {
    vec4 corner;
    float reach;
} column;

// x and z in the column, 0 to 1 over its 16 m.
layout(location = 0) in vec2 inFoot;
layout(location = 1) in float inFootY;
// How tall, which way it leans, its rank, and the ground's normal x (0.5 is 0).
layout(location = 2) in vec4 inShape;
// Its colour, and the ground's normal z.
layout(location = 3) in vec4 inColor;

// What does not depend on the shadow map, and what the sun gives where it is not in shadow.
layout(location = 0) out vec3 fragLit;
layout(location = 1) out vec3 fragSun;
layout(location = 2) out vec4 fragShadow;
// -1 to 1 across the blade.
layout(location = 3) out float fragSide;
// What it is outside the shadow map (1 in the open, 0 under a roof), and whether there is a shadow map (0: none).
layout(location = 4) out vec2 fragShadowing;

float hash31(vec3 p) {
    p = fract(p * 0.3183099 + vec3(0.71, 0.113, 0.419));
    p *= 17.0;
    return fract(p.x * p.y * p.z * (p.x + p.y + p.z));
}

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

float dayFactor(float sunHeight) {
    return smoothstep(-0.14, 0.22, sunHeight);
}

vec3 rainTint(vec3 c) {
    return mix(c, vec3(dot(c, vec3(0.333))) * 0.62, ubo.water.z * 0.85) * (1.0 - 0.55 * ubo.storm.x) + vec3(0.42, 0.46, 0.6) * ubo.storm.y;
}

vec3 horizonColor(float sunHeight) {
    float day = dayFactor(sunHeight);
    vec3 horizon = mix(vec3(0.035, 0.045, 0.10), vec3(0.74, 0.85, 0.96), day);
    float twilight = 1.0 - smoothstep(0.0, 0.32, abs(sunHeight + 0.02));
    return rainTint(mix(horizon, vec3(0.95, 0.52, 0.34), twilight * 0.55));
}

float fogAmount(vec3 world) {
    vec3 d = world - ubo.camera.xyz;
    float floorY = min(ubo.camera.w, ubo.camera.y);
    float off = world.y - clamp(world.y, floorY, ubo.camera.y);
    float fogEnd = ubo.pointCount.w > 1.0 ? ubo.pointCount.w : 165.0;
    // (As shader.frag's: with the land far off drawn only a cave's dark, which no grass grows in, is left of the fog.)
    bool farLand = ubo.skyInfo.z > 0.5;
    float fog = farLand ? 0.0 : smoothstep(fogEnd * 0.36, fogEnd, length(vec3(d.x, off, d.z)));
    float haze = (1.0 - exp(-pow(length(d) * (farLand ? 1.0 : 1.5) / 2600.0, 1.35))) * (1.0 - ubo.sun.w);
    return 1.0 - (1.0 - fog) * (1.0 - haze);
}

// shader.frag's.
vec3 hazeColor(float sunHeight, float amount) {
    return horizonColor(sunHeight) * mix(vec3(0.60, 0.77, 1.0), vec3(1.0), amount);
}
vec3 skyLight(float up, float day) {
    vec3 above = mix(vec3(0.10, 0.12, 0.21), vec3(0.31, 0.36, 0.45), day);
    vec3 below = mix(vec3(0.07, 0.08, 0.13), vec3(0.23, 0.21, 0.17), day);
    return mix(below, above, smoothstep(-1.0, 1.0, up));
}
// How deep the grass's colour is, of what the mesh and the blades have (shader.frag's depthOfColor).
const vec3 grassDepth = vec3(0.58, 0.69, 0.45);

const float cloudBase = 2200.0;
const float cloudTop = 2500.0;

vec2 cloudWind(vec2 xz) {
    return xz + vec2(ubo.water.w, 0.5 * ubo.water.w);
}

// How much of the sky the clouds cover where the weather's noise is this, and the shadow they cast: the same as shader.frag's,
// from the same pattern of the clouds (Renderer's CloudField), so the grass and the ground under it are shaded alike. (It
// used to work out two of the pattern's noises itself, a dozen hashes for each of a blade's points.)
float cloudCoverOf(float weather) {
    float fair = clamp(0.2 + 0.42 * weather + 0.6 * ubo.water.z, 0.0, 0.97);
    return mix(fair, 1.25, smoothstep(0.0, 0.25, ubo.water.z));
}

float cloudShadow(vec3 world, vec3 lightDirection) {
    if (world.y > cloudBase || lightDirection.y < 0.05) {
        return 1.0;
    }
    float middle = cloudBase + 0.4 * (cloudTop - cloudBase);
    vec2 q = cloudWind(world.xz + lightDirection.xz * ((middle - world.y) / lightDirection.y));
    vec2 field = textureLod(cloudField, q / 16384.0, 0.0).rg;
    return 1.0 - 0.6 * smoothstep(0.0, 0.08, field.r - (1.0 - cloudCoverOf(field.g)));
}

vec3 pointLight(vec3 world, vec3 n) {
    vec3 sum = vec3(0.0);
    int count = int(ubo.pointCount.x);
    // (As shader.frag's: none past the furthest any of them reaches from the camera, nor from one out of its reach.)
    vec3 fromCamera = world - ubo.camera.xyz;
    if (count == 0 || dot(fromCamera, fromCamera) > ubo.pointColor[0].w * ubo.pointColor[0].w) {
        return sum;
    }
    for (int i = 0; i < 16; i++) {
        if (i >= count) {
            break;
        }
        vec3 toLight = ubo.pointPos[i].xyz - world;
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

// The share of the blades drawn at a distance from the camera: all near by, then fewer and fewer (the ones left grow wider),
// and none from 60 m (at reach 1), before the columns stop having blades (TerrainView::bladesOf). Must match grassKept in
// commandbuffer.cpp.
float kept(float dist) {
    return mix(1.0, 0.14, smoothstep(10.0, 46.0, dist)) * (1.0 - smoothstep(50.0, 60.0, dist));
}

void main() {
    vec3 foot = column.corner.xyz + vec3(inFoot.x * 16.0, inFootY, inFoot.y * 16.0);
    float away = length(foot);
    float reached = away / column.reach;
    // A blade over its share shrinks away, and is not drawn at all when it is gone. (The rank's step is 1/255.)
    float room = kept(reached) - inShape.z;
    float size = smoothstep(0.0, 0.05, room);
    if (size <= 0.0) {
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
        fragLit = vec3(0.0);
        fragSun = vec3(0.0);
        fragShadow = vec4(0.0);
        fragSide = 0.0;
        fragShadowing = vec2(0.0);
        return;
    }
    float along = float(gl_VertexIndex / 2) / column.corner.w;
    float side = along >= 1.0 ? 0.0 : float(gl_VertexIndex & 1) * 2.0 - 1.0;

    vec3 footWorld = foot + ubo.camera.xyz;
    // (Numbers that make whole waves in Renderer::PatternStep. The wind blows as the clouds go.)
    const float tau = 6.2831853;
    float t = ubo.water.x;
    vec2 windAt = footWorld.xz;
    // Waves of wind going over the meadow, and between them long spells when it blows harder or dies down.
    float waves = 0.5 + 0.5 * sin(dot(windAt, vec2(0.8, 0.6)) * tau / 12.8 + t * 2.1);
    waves = waves * 0.72 + 0.28 * (0.5 + 0.5 * sin(dot(windAt, vec2(-0.6, 0.8)) * tau / 6.4 + t * 3.3));
    float spells = 0.5 + 0.5 * sin(dot(windAt, vec2(0.8, 0.6)) * tau / 51.2 + t * 0.55);
    float gusts = waves * (0.35 + 0.65 * spells);
    float storm = 1.0 + 1.6 * ubo.water.z + 1.1 * ubo.storm.x;
    float yaw = inShape.y * tau;
    float own = fract(inShape.y * 37.0 + inShape.x * 11.0);
    // Each blade trembles too, at its own pace.
    float pace = t * (4.5 + 3.5 * own) + own * tau;
    vec2 flutter = vec2(sin(pace), cos(pace * 0.77)) * (0.05 + 0.13 * gusts);

    float height = mix(0.14, 0.46, inShape.x) * size;
    vec2 leanTo = vec2(cos(yaw), sin(yaw));
    vec2 bend = leanTo * (0.1 + 0.28 * own) + vec2(-0.8, -0.6) * (0.08 + 0.85 * gusts) * storm + flutter;
    float bent = min(length(bend), 1.1);
    bend *= height;

    // Its width turns mostly to the camera, so that no blade is seen edge on.
    vec2 toCamera = -foot.xz / max(away, 0.1);
    vec2 facing = vec2(-toCamera.y, toCamera.x);
    vec2 own2 = vec2(-leanTo.y, leanTo.x);
    vec2 across = normalize(facing * 0.8 + own2 * (dot(facing, own2) < 0.0 ? -0.2 : 0.2));
    float wide = mix(0.022, 0.048, own) * size * (1.0 + clamp((reached - 7.0) / 20.0, 0.0, 2.2));
    float taper = pow(1.0 - along, 0.8);

    vec3 point = foot;
    point.xz += bend * along * along + across * side * wide * taper;
    // (Shorter as it bends: it does not stretch.)
    point.y += height * along * (1.0 - 0.32 * bent * bent) - 0.03;
    vec3 world = point + ubo.camera.xyz;
    gl_Position = ubo.proj * ubo.view * vec4(point, 1.0);
    fragSide = side;

    // As the ground under it: the same patches, from lush to dry (shader.frag), and on average as light.
    vec2 slanted = vec2(footWorld.x + 0.7 * footWorld.y, footWorld.z - 0.4 * footWorld.y);
    float patches = tiledNoise(slanted / 16.0, 5120.0, 5.3) * 0.62 + tiledNoise(slanted / 5.0, 16384.0, 6.7) * 0.38;
    patches = smoothstep(0.22, 0.78, patches);
    float broadPatches = smoothstep(0.2, 0.8, tiledNoise(slanted / 64.0, 1280.0, 2.7));
    // Dark among the roots, light at the tips and a little yellower; far off, where the roots do not show, less of it.
    float roots = mix(0.5, 0.82, smoothstep(14.0, 50.0, reached));
    vec3 albedo = inColor.rgb * mix(vec3(0.86, 1.0, 0.9), vec3(1.1, 1.03, 0.84), patches);
    albedo *= grassDepth * mix(vec3(0.78, 0.92, 0.86), vec3(1.24, 1.07, 0.84), broadPatches);
    albedo *= 0.69 * mix(roots, 1.22, pow(along, 1.25)) * mix(vec3(1.0), vec3(1.05, 1.03, 0.92), along);
    // A gust shows as a lighter wave going over the meadow.
    albedo *= 1.0 + 0.34 * (gusts - 0.3) * along;
    // At Christmas the snow on the meadow frosts the blades, the tips the most, in the ground's drifts (shader.frag).
    if (ubo.season.x > 0.001) {
        float drifts = tiledNoise(slanted / 9.0, 16384.0, 3.1) * 0.6 + tiledNoise(slanted / 2.3, 16384.0, 9.4) * 0.4;
        albedo = mix(albedo, vec3(0.8, 0.83, 0.88), ubo.season.x * smoothstep(0.3, 0.55, drifts) * (0.35 + 0.5 * along));
    }

    // The ground's normal, leaning a little as the blade does.
    vec2 groundSlope = vec2(inShape.w, inColor.a) * 2.0 - 1.0;
    vec3 n = normalize(vec3(groundSlope.x + bend.x * 0.5, 1.0 - dot(groundSlope, groundSlope) * 0.5, groundSlope.y + bend.y * 0.5));

    vec3 sunDirection = normalize(ubo.sun.xyz);
    float sunHeight = sunDirection.y;
    float day = dayFactor(sunHeight);
    vec3 lightDirection = sunHeight > -0.03 ? sunDirection : -sunDirection;
    vec3 sunLight = mix(vec3(1.0, 0.62, 0.38), vec3(1.0, 0.99, 0.95), smoothstep(0.0, 0.45, sunHeight));
    vec3 moonLight = vec3(0.30, 0.38, 0.62);
    vec3 ambient = skyLight(n.y, day);
    vec3 light = mix(moonLight * 0.45, sunLight * 0.76, day);
    float source = sunHeight > -0.03 ? 1.0 : smoothstep(0.03, 0.2, -sunHeight);
    float roofed = ubo.sun.w;
    float diffuse = max(dot(n, lightDirection), 0.0) * smoothstep(0.0, 0.1, lightDirection.y) * cloudShadow(world, lightDirection);
    // The sun through a blade seen against it.
    vec3 toEye = -normalize(point);
    float through = pow(max(dot(-toEye, lightDirection), 0.0), 3.0) * along * 0.45;
    ambient *= mix(1.0, 0.12, roofed) * (1.0 - 0.2 * ubo.water.z);
    light *= 1.0 - 0.6 * ubo.water.z;
    ambient *= 1.0 - 0.35 * ubo.storm.x;
    light *= 1.0 - 0.35 * ubo.storm.x;
    ambient += vec3(0.62, 0.68, 0.88) * ubo.storm.y * (0.4 + 0.6 * max(n.y, 0.0)) * (1.0 - roofed);

    float fog = fogAmount(world);
    vec3 fogColor = hazeColor(sunHeight, fog) * mix(1.0, 0.004, roofed);
    // Under water: as shader.frag.
    vec3 underwater = vec3(0.015, 0.11, 0.17) * (0.12 + 0.88 * day) * mix(1.0, 0.15, roofed);
    float murk = ubo.water.y * (0.2 + 0.8 * (1.0 - exp(-length(point) * 0.22)));
    vec3 keep = (1.0 - fog) * mix(vec3(1.0), vec3(0.45, 0.8, 0.9), ubo.water.y) * (1.0 - murk);
    fragLit = albedo * (ambient + pointLight(world, n)) * keep + fogColor * fog * mix(vec3(1.0), vec3(0.45, 0.8, 0.9), ubo.water.y) * (1.0 - murk) + underwater * murk;
    fragSun = albedo * light * (diffuse + through) * source * keep;

    fragShadow = ubo.lightViewProj * vec4(world + vec3(0.0, 0.12, 0.0), 1.0);
    fragShadowing = vec2(1.0 - roofed, ubo.pointCount.y > 0.5 ? 1.0 : 0.0);
}
