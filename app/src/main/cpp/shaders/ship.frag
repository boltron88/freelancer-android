#version 450
layout(set = 0, binding = 0) uniform sampler2D albedo;
layout(location = 0) in vec3 vNormal;
layout(location = 1) in vec2 vUv;
layout(location = 2) in vec4 vColor;
layout(location = 0) out vec4 outColor;
void main() {
    vec3 n = normalize(vNormal);
    vec3 lightDir = normalize(vec3(0.35, 0.65, -0.65));
    float ndl = max(dot(n, lightDir), 0.0);
    vec3 lit = texture(albedo, vUv).rgb * vColor.rgb * (0.35 + 0.65 * ndl);
    outColor = vec4(lit, 1.0);
}
