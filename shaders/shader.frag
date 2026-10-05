#version 450

// Set 1: per-material texture.
layout(set = 1, binding = 0) uniform sampler2D texSampler;

layout(location = 0) in vec3 fragColor;
layout(location = 1) in vec2 fragTexCoord;
layout(location = 2) in vec3 fragNormal;
layout(location = 3) in float fragDistance;

layout(location = 0) out vec4 outColor;

const vec3 lightDirection = normalize(vec3(0.4, 1.0, 0.6));
const float ambient = 0.35;
// Distance fog for lit things (the world), in the horizon color of textures/sky.png: it hides the terrain
// streaming in at the edge of the view (160 m). The sky and the HUD have no normals, so no fog.
const vec3 fogColor = vec3(0.74, 0.85, 0.96);
const float fogStart = 60.0;
const float fogEnd = 165.0;

void main() {
    vec4 albedo = texture(texSampler, fragTexCoord) * vec4(fragColor, 1.0);
    // Fully transparent texels (the background of names in the world) draw nothing, not even depth.
    if (albedo.a < 0.1) {
        discard;
    }
    // Simple directional light. Models without normals are drawn unlit.
    float lighting = 1.0;
    vec3 color;
    if (dot(fragNormal, fragNormal) > 0.0001) {
        lighting = ambient + (1.0 - ambient) * max(dot(normalize(fragNormal), lightDirection), 0.0);
        color = mix(albedo.rgb * lighting, fogColor, smoothstep(fogStart, fogEnd, fragDistance));
    } else {
        color = albedo.rgb;
    }
    outColor = vec4(color, albedo.a);
}
