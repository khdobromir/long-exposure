#version 330 core

in vec3 position;
in vec4 color;
uniform vec3 eye;
out vec4 finalColor;

void main() {
    vec3 n = normalize(cross(dFdx(position), dFdy(position)));
    float sun = max(dot(n, normalize(vec3(0.65, 0.82, 0.34))), 0.0);
    vec3 ambient = vec3(0.61, 0.66, 0.72) + 0.06*n.y;
    vec3 lit = color.rgb * (ambient + sun*vec3(0.46, 0.40, 0.32));
    float haze = 1.0 - exp(-0.0037*distance(eye, position));
    finalColor = vec4(mix(lit, vec3(0.80, 0.86, 0.90), haze), 1.0);
}
