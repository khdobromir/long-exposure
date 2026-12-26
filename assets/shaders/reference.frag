#version 330 core

in vec3 position;
in vec4 color;
out vec4 finalColor;

void main() {
    // Flat shading also works for immediate-mode primitives without vertex normals.
    vec3 normal = normalize(cross(dFdx(position), dFdy(position)));
    float diffuse = max(dot(normal, normalize(vec3(-0.4, 1.0, 0.6))), 0.0);
    finalColor = vec4(color.rgb * (0.55 + 0.45 * diffuse), color.a);
}
