#version 450

// Depth only pass from the light's point of view: the shadow map (src/Renderer/shadows.cpp).
layout(push_constant) uniform PushConstants {
    mat4 lightViewProj;
} push;

layout(location = 0) in vec3 inPosition;
layout(location = 4) in mat4 inModel;

void main() {
    gl_Position = push.lightViewProj * inModel * vec4(inPosition, 1.0);
}
