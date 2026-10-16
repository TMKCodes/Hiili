#version 450

// Set 0: per-frame data, the same block as in shader.vert.
layout(set = 0, binding = 0) uniform UniformBufferObject {
    mat4 view;
    mat4 proj;
    // xyz: the direction to the sun in world space (it is night when y is below 0).
    // w: how far under a roof the camera is, 0 in the open, 1 in a cave or dungeon.
    vec4 sun;
    mat4 lightViewProj;
    vec4 camera;
    // x: time in seconds, y: 1 when the camera is under water, z: how hard it rains (0 to 1).
    vec4 water;
    // x: how many torches are in pointPos. xyz is the flame, w the radius in meters. pointColor is rgb.
    vec4 pointCount;
    vec4 pointPos[16];
    vec4 pointColor[16];
} ubo;

// The shadow map of the sun or the moon, looked up with a depth to compare to.
layout(set = 0, binding = 1) uniform sampler2DShadow shadowMap;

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

layout(location = 0) out vec4 outColor;

// Distance fog for lit things (the world), in the horizon color of the sky: it hides the terrain
// streaming in at the edge of the view (160 m). The HUD has no normals, so no fog.
const float fogStart = 60.0;
const float fogEnd = 165.0;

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

// In the rain everything in the sky and the fog goes grey and darker.
vec3 rainTint(vec3 c) {
    return mix(c, vec3(dot(c, vec3(0.333))) * 0.62, ubo.water.z * 0.85);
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

// The whole sky in one direction: the gradient, the glow around the sun, the sun and the moon, the stars.
vec3 skyColor(vec3 direction, vec3 texel) {
    vec3 sunDir = normalize(ubo.sun.xyz);
    float sunHeight = sunDir.y;
    float day = dayFactor(sunHeight);
    float up = clamp(direction.y, 0.0, 1.0);
    vec3 horizon = horizonColor(sunHeight);
    vec3 color = mix(horizon, zenithColor(sunHeight), pow(up, 0.55));
    // Below the horizon: the horizon colour, darkening.
    color = mix(color, horizon * 0.55, smoothstep(0.0, -0.35, direction.y));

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

    // Clouds: the white patches of textures/sky.png, lit by the sun and dark at night.
    float whiteness = 1.0 - clamp((texel.b - texel.r) * 3.2, 0.0, 1.0);
    float cloud = smoothstep(0.55, 0.9, whiteness) * smoothstep(0.04, 0.28, direction.y);
    // In the rain the whole sky is cloud.
    cloud = max(cloud, ubo.water.z * 0.95 * smoothstep(-0.1, 0.25, direction.y));
    vec3 cloudColor = rainTint(mix(vec3(0.07, 0.08, 0.13), vec3(1.0), day) * mix(vec3(1.0), vec3(1.0, 0.68, 0.52), low));
    color = mix(color, cloudColor, cloud * 0.92);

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
    vec3 n = dot(normal, normal) > 0.0001 ? normalize(normal) : vec3(0.0, 1.0, 0.0);
    for (int i = 0; i < 16; i++) {
        if (i >= count) {
            break;
        }
        vec3 toLight = ubo.pointPos[i].xyz - world;
        float dist = length(toLight);
        float atten = clamp(1.0 - dist / max(ubo.pointPos[i].w, 0.001), 0.0, 1.0);
        atten *= atten;
        float shade = 0.22 + 0.78 * max(dot(n, toLight / max(dist, 0.001)), 0.0);
        sum += ubo.pointColor[i].rgb * atten * shade;
    }
    return sum;
}

void main() {
    // The wall around a land parcel (texture coordinate u marked above 8192, v from its foot to its top, see
    // Application::rebuildParcelWalls): the owner's shirt colour, see-through and dim, fading out going up, close to the
    // camera (walking through it) and into the fog. Slow bands drift up it.
    if (fragTexCoord.x > 8192.0) {
        float up = clamp(fragTexCoord.y, 0.0, 1.0);
        float sunHeight = normalize(ubo.sun.xyz).y;
        float day = dayFactor(sunHeight);
        float bands = 0.82 + 0.18 * sin((fragWorld.y - ubo.water.x * 0.35) * 5.0);
        float alpha = 0.55 * pow(1.0 - up, 0.85) * bands;
        alpha *= smoothstep(0.4, 2.0, fragDistance) * (1.0 - smoothstep(fogStart, fogEnd, fragDistance));
        alpha *= 1.0 - 0.6 * ubo.water.y;
        if (alpha < 0.01) {
            discard;
        }
        vec3 color = fragColor * mix(0.45, 1.0, day) * mix(1.0, 0.3, ubo.sun.w);
        outColor = vec4(color, alpha);
        return;
    }
    // The ground (its texture coordinate is marked with an offset in v) is mapped from three sides by where a point is in
    // the world and blended by the way the surface faces: a steep wall keeps the texture's size instead of streaking.
    vec4 texel;
    if (fragTexCoord.y > 2048.0) {
        vec3 weights = pow(abs(normalize(fragNormal)), vec3(4.0));
        weights /= weights.x + weights.y + weights.z;
        const float groundScale = 0.3;
        texel = texture(texSampler, fragWorld.zy * groundScale) * weights.x
              + texture(texSampler, fragWorld.xz * groundScale) * weights.y
              + texture(texSampler, fragWorld.xy * groundScale) * weights.z;
    } else {
        texel = texture(texSampler, fragTexCoord);
    }
    // A torch flame marks itself with red in (1.42, 1.5). Leaves stay at or under 1.4, the sky is above 1.5.
    vec3 tint = fragColor;
    float flame = 0.0;
    if (fragColor.r > 1.42 && fragColor.r < 1.5 && fragColor.g < 1.5 && fragColor.b < 2.5) {
        flame = 1.0;
        tint.r = 1.0;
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
        outColor = vec4(skyColor(normalize(fragDirection), texture(texSampler, fragTexCoord).rgb) * mix(1.0, 0.004, ubo.sun.w), 1.0);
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
        if (alpha < 0.02) {
            discard;
        }
        outColor = vec4(vec3(0.75, 0.82, 0.95) * mix(0.12, 1.0, dayFactor(normalize(ubo.sun.xyz).y)), alpha);
        return;
    }
    vec3 sunDirection = normalize(ubo.sun.xyz);
    // The water marks itself with a vertex colour green above 1. The top is a moving surface that shows the
    // sky and the sun. A side (blue above 0) is the body of the column, lit by its real normal.
    if (fragColor.g > 1.5) {
        float day = dayFactor(sunDirection.y);
        vec3 deep = mix(vec3(0.004, 0.015, 0.03), vec3(0.03, 0.17, 0.23), day);
        // Falling water (blue above 1.5): a waterfall's sheet (Terrain::buildWaterMesh) or the stream from a bucket. A soft
        // strand with the light on its real face, not a mirror and not a hard square: it fades out at its sides (u at 0
        // and 1; sheets side by side meet at u 0.5), streaks run down it, and it foams at its foot (v near 1).
        if (fragColor.b > 1.5 && fragColor.b < 2.5) {
            float across = smoothstep(0.0, 0.28, fragTexCoord.x) * smoothstep(0.0, 0.28, 1.0 - fragTexCoord.x);
            float alpha = 0.78 * across;
            float streak = noise2(vec2(fragTexCoord.x * 6.0 + (fragWorld.x + fragWorld.z) * 2.0, fragWorld.y * 1.6 + ubo.water.x * 3.2));
            float foam = smoothstep(0.72, 1.0, fragTexCoord.y);
            vec3 n = dot(fragNormal, fragNormal) > 0.0001 ? normalize(fragNormal) : vec3(0.0, 0.0, 1.0);
            vec3 lightDirection = sunDirection.y > -0.03 ? sunDirection : -sunDirection;
            float light = 0.55 + 0.45 * abs(dot(n, lightDirection));
            vec3 body = deep * light * 1.9 * (0.85 + 0.3 * streak);
            body = mix(body, vec3(0.86, 0.91, 0.93) * mix(0.12, 1.0, day), clamp(smoothstep(0.62, 0.9, streak) * 0.45 + foam * 0.7, 0.0, 1.0));
            body += pointLight(fragWorld, n) * 0.5;
            body = mix(body, horizonColor(sunDirection.y), smoothstep(fogStart, fogEnd, fragDistance));
            alpha = max(alpha, 0.9 * foam * across);
            if (alpha < 0.03) {
                discard;
            }
            outColor = vec4(body, mix(alpha, 1.0, smoothstep(fogStart, fogEnd, fragDistance)));
            return;
        }
        if (fragColor.b > 0.5 && dot(fragNormal, fragNormal) > 0.0001) {
            vec3 n = normalize(fragNormal);
            vec3 lightDirection = sunDirection.y > -0.03 ? sunDirection : -sunDirection;
            float light = 0.5 + 0.5 * max(dot(n, lightDirection), 0.0);
            vec3 body = deep * light * 1.6;
            body = mix(body, horizonColor(sunDirection.y), smoothstep(fogStart, fogEnd, fragDistance));
            float alpha = 0.8;
            outColor = vec4(body, mix(alpha, 1.0, smoothstep(fogStart, fogEnd, fragDistance)));
            return;
        }
        vec3 toCamera = normalize(ubo.camera.xyz - fragWorld);
        // Poured water (red above 0.2, see Terrain::buildWaterMesh): how deep it is over the ground (red - 0.3 meters) and
        // which way it runs (the normal's x and z). The lake's sheet has neither.
        bool poured = fragColor.r > 0.2;
        float depth = poured ? fragColor.r - 0.3 : 10.0;
        vec2 flow = poured && fragNormal.y > 0.001 ? fragNormal.xz / fragNormal.y : vec2(0.0);
        float speed = length(flow);
        float running = smoothstep(0.03, 0.35, speed);
        // Running water: streaks drawn out along the flow that move with it, foam on their crests.
        vec2 along = speed > 1e-4 ? flow / speed : vec2(1.0, 0.0);
        vec2 across = vec2(-along.y, along.x);
        vec2 q = vec2(dot(fragWorld.xz, across), dot(fragWorld.xz, along));
        float rate = 1.5 + 4.0 * min(speed, 1.0);
        float streaks = noise2(vec2(q.x * 5.0, q.y * 1.3 - ubo.water.x * rate)) * 0.6
                      + noise2(vec2(q.x * 12.0, q.y * 2.8 - ubo.water.x * rate * 1.7)) * 0.4;
        float foam = smoothstep(0.58, 0.86, streaks) * running;
        // The storm makes the waves choppier, and every drop makes a ring.
        vec3 ripples = rainRipples(fragWorld.xz, ubo.water.x, ubo.water.z);
        // (The waves shader.vert moves the surface by are 1.5 times these: the same here on still water.)
        vec2 slope = waveSlope(fragWorld.xz, ubo.water.x) * (1.0 + 1.3 * ubo.water.z) * mix(1.5, 0.4, running) + ripples.xy;
        slope += across * (streaks - 0.5) * 0.45 * running;
        vec3 n = normalize(vec3(-slope.x, 1.0, -slope.y));
        float fresnel = 0.04 + 0.96 * pow(1.0 - max(dot(n, toCamera), 0.0), 4.0);
        vec3 reflected = skyColor(reflect(-toCamera, n), vec3(0.2, 0.4, 0.9));
        vec3 water = mix(deep, reflected, clamp(fresnel * 1.2, 0.0, 1.0));
        // The glint of the sun (or the moon) on the waves.
        vec3 lightDirection = sunDirection.y > -0.03 ? sunDirection : -sunDirection;
        float glint = pow(max(dot(reflect(-lightDirection, n), toCamera), 0.0), 90.0) * smoothstep(0.0, 0.15, lightDirection.y);
        water += vec3(1.0, 0.9, 0.7) * glint * (sunDirection.y > -0.03 ? 1.0 : 0.15) * (1.0 - ubo.water.z);
        water += vec3(0.55, 0.62, 0.7) * clamp(ripples.z, 0.0, 1.0) * 0.5 * mix(0.15, 1.0, day);
        // Running water is stirred up (lighter) and white where it foams.
        water = mix(water, vec3(0.16, 0.22, 0.22) * mix(0.15, 1.0, day), running * 0.3);
        water = mix(water, vec3(0.86, 0.91, 0.93) * mix(0.12, 1.0, day), foam * 0.75);
        water += pointLight(fragWorld, n);
        water = mix(water, horizonColor(sunDirection.y), smoothstep(fogStart, fogEnd, fragDistance));
        float alpha = mix(0.62, 0.96, clamp(fresnel * 1.3, 0.0, 1.0));
        // Shallow water shows the ground through it and has no hard edge: it fades out where it thins to nothing.
        // (Only the last 2.5 cm: a pond a few centimetres deep is still plainly water.)
        float shallow = smoothstep(0.0, 0.025, depth);
        alpha = mix(alpha * shallow, max(alpha * shallow, 0.85), foam * smoothstep(-0.01, 0.015, depth));
        if (alpha < 0.01) {
            discard;
        }
        outColor = vec4(water, mix(alpha, 1.0, smoothstep(fogStart, fogEnd, fragDistance)));
        return;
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
        vec3 ambient = mix(vec3(0.10, 0.12, 0.21), vec3(0.35), day);
        vec3 light = mix(moonLight * 0.45, sunLight * 0.65, day);
        // Moonlight is dimmer than the sun and goes out when the moon is under the horizon too.
        float source = sunHeight > -0.03 ? 1.0 : smoothstep(0.03, 0.2, -sunHeight);
        float diffuse = max(dot(normalize(fragNormal), lightDirection), 0.0);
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
        // Under a roof the sky gives no ambient light either: caves are dark.
        ambient *= mix(1.0, 0.12, roofed) * (1.0 - 0.2 * ubo.water.z);
        light *= 1.0 - 0.6 * ubo.water.z;
        vec3 lighting = ambient + light * diffuse * source;
        if (fragOverlay < 0.5) {
            lighting += pointLight(fragWorld, fragNormal);
        }
        // The flame itself stays bright at night, and flickers. On the hotbar it is only a hint.
        vec3 emission = vec3(0.0);
        if (flame > 0.5) {
            float flick = 0.84 + 0.16 * sin(ubo.water.x * 13.0 + fragWorld.y * 9.0);
            emission = vec3(1.15, 0.52, 0.10) * flick * (fragOverlay > 0.5 ? 0.22 : 1.0);
        }
        // Lava (ground with u below 0, see Terrain::buildChunkMesh): plates of dark crust drifting slowly over a melt that
        // glows by itself, brightest in the cracks between them. It blends out over the edge of a pool.
        float lava = fragTexCoord.y > 2048.0 ? clamp(-fragTexCoord.x, 0.0, 1.0) : 0.0;
        if (lava > 0.0) {
            float t = ubo.water.x;
            vec2 p = fragWorld.xz + vec2(fragWorld.y * 0.7, -fragWorld.y * 0.4);
            float churn = noise2(p * 1.1 + vec2(t * 0.06, t * 0.04)) * 0.65 + noise2(p * 2.9 - vec2(t * 0.09, -t * 0.07)) * 0.35;
            float crust = smoothstep(0.5, 0.7, churn);
            vec3 melt = mix(vec3(0.95, 0.18, 0.02), vec3(1.25, 0.72, 0.18), smoothstep(0.25, 0.5, churn) * (1.0 - crust));
            float pulse = 0.88 + 0.12 * sin(t * 1.7 + churn * 9.0);
            albedo.rgb *= mix(1.0, 0.35, crust);
            emission += melt * (1.0 - 0.85 * crust) * pulse * 1.5 * lava;
        }
        // (Colours here are linear: the screen shows them much brighter, so the fog of a cave must be nearly black.)
        vec3 fogColor = horizonColor(sunHeight) * mix(1.0, 0.004, roofed);
        color = mix(albedo.rgb * lighting + emission, fogColor, smoothstep(fogStart, fogEnd, fragDistance));
        // Under water everything is tinted green blue even close by and fades into the murk quickly (in a cave, a dark
        // murk: no daylight comes down to it).
        vec3 murk = underwaterColor(sunHeight) * mix(1.0, 0.15, roofed);
        color *= mix(vec3(1.0), vec3(0.45, 0.8, 0.9), ubo.water.y);
        color = mix(color, murk, ubo.water.y * (0.2 + 0.8 * (1.0 - exp(-fragDistance * 0.22))));
    } else {
        color = albedo.rgb;
    }
    outColor = vec4(color, albedo.a);
}
