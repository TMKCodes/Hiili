#version 450

// Set 1: per-material texture.
layout(set = 1, binding = 0) uniform sampler2D texSampler;

layout(location = 0) in vec3 fragColor;
layout(location = 1) in vec2 fragTexCoord;
layout(location = 2) in vec3 fragNormal;

layout(location = 0) out vec4 outColor;

const vec3 lightDirection = normalize(vec3(0.4, 1.0, 0.6));
const float ambient = 0.35;

void main() {
    vec4 albedo = texture(texSampler, fragTexCoord) * vec4(fragColor, 1.0);
    // Simple directional light. Models without normals are drawn unlit.
    float lighting = 1.0;
    if (dot(fragNormal, fragNormal) > 0.0001) {
        lighting = ambient + (1.0 - ambient) * max(dot(normalize(fragNormal), lightDirection), 0.0);
    }
    outColor = vec4(albedo.rgb * lighting, albedo.a);
}
