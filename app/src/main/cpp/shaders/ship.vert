#version 450
layout(location = 0) in vec3 inPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUv;
layout(push_constant) uniform Push {
    mat4 mvp;
    vec4 color;
    vec4 n0;
    vec4 n1;
    vec4 n2;
} pc;
layout(location = 0) out vec3 vNormal;
layout(location = 1) out vec2 vUv;
layout(location = 2) out vec4 vColor;
void main() {
    vec3 n = vec3(dot(pc.n0.xyz, inNormal), dot(pc.n1.xyz, inNormal), dot(pc.n2.xyz, inNormal));
    vNormal = n;
    vUv = inUv;
    vColor = pc.color;
    gl_Position = pc.mvp * vec4(inPos, 1.0);
}
