#version 450
layout(location = 0) in vec3 inPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUv;
layout(push_constant) uniform Push {
    mat4 mvp;
    vec4 color;
    float yaw;
} pc;
layout(location = 0) out vec3 vNormal;
layout(location = 1) out vec2 vUv;
layout(location = 2) out vec4 vColor;
void main() {
    float c = cos(pc.yaw), s = sin(pc.yaw);
    vec3 n = vec3(c * inNormal.x + s * inNormal.z, inNormal.y,
                  -s * inNormal.x + c * inNormal.z);
    vNormal = n;
    vUv = inUv;
    vColor = pc.color;
    gl_Position = pc.mvp * vec4(inPos, 1.0);
}
