#version 450

layout(location = 0) in vec3 vNormal;
layout(location = 0) out vec4 outColor;

void main() {
    vec3 base = vec3(0.80, 0.75, 0.70);
    float len = length(vNormal);
    if (len < 1e-6) { outColor = vec4(base * 0.3, 1.0); return; }

    vec3 n = vNormal / len;
    vec3 lightDir = normalize(vec3(0.4, 0.8, 0.6));
    // abs() = two-sided lighting: works even if the OBJ's winding is inconsistent
    float diffuse = abs(dot(n, lightDir));

    outColor = vec4(base * (0.15 + 0.85 * diffuse), 1.0);
}
