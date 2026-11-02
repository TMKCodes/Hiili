#version 450

// A blade of grass (grass.vert): only what has to be per pixel, as there are many of them over each other. One lookup in the
// shadow map (shader.frag's soft 3 x 3 would be nine).

layout(set = 0, binding = 1) uniform sampler2DShadow shadowMap;

layout(location = 0) in vec3 fragLit;
layout(location = 1) in vec3 fragSun;
layout(location = 2) in vec4 fragShadow;
layout(location = 3) in float fragSide;
layout(location = 4) in vec2 fragShadowing;

layout(location = 0) out vec4 outColor;

void main() {
    float lit = 1.0;
    if (fragShadowing.y > 0.5) {
        vec3 p = fragShadow.xyz / fragShadow.w;
        float edge = 1.0 - smoothstep(0.82, 1.0, max(abs(p.x), abs(p.y)));
        lit = fragShadowing.x;
        if (p.z > 0.0 && p.z < 1.0 && edge > 0.0) {
            lit = mix(lit, texture(shadowMap, vec3(p.xy * 0.5 + 0.5, p.z - 0.0001)), edge);
        }
    }
    // Rounded across: its edges a little darker.
    outColor = vec4((fragLit + fragSun * lit) * (1.0 - 0.16 * fragSide * fragSide), 1.0);
}
