#version 330 core

in vec3 position;
in vec3 normal;
uniform vec3 eye;
uniform vec2 elevations;
uniform int mode;
uniform bool contours;
out vec4 finalColor;

float isoline(float interval, float width, float footprint) {
    float offset = abs(fract(position.y / interval + 0.5) - 0.5) * interval;
    float pixel = max(footprint, 0.0001);
    float ink = 1.0 - smoothstep(width - 0.5, width + 0.5, offset / pixel);
    return ink * smoothstep(0.0001, 0.001, footprint)
               * (1.0 - smoothstep(0.18, 0.45, footprint / interval));
}

void main() {
    vec3 n = normalize(normal);
    float height = (position.y - elevations.x) / max(0.001, elevations.y - elevations.x);
    float sun = max(dot(n, normalize(vec3(-0.88, 0.52, -0.37))), 0.0);
    vec3 color;
    if (mode == 0) {
        vec3 base = mix(vec3(0.44, 0.54, 0.52), vec3(0.63, 0.68, 0.57), height);
        vec3 light = vec3(0.34, 0.43, 0.54) + sun * vec3(1.10, 0.99, 0.84);
        float haze = 1.0 - exp(-0.0025 * distance(eye.xz, position.xz));
        color = mix(base * light, vec3(0.81, 0.86, 0.89), haze);
    } else if (mode == 1) {
        color = mix(vec3(0.12, 0.28, 0.47), vec3(0.33, 0.72, 0.64), smoothstep(0.0, 0.53, height));
        color = mix(color, vec3(1.0, 0.85, 0.56), smoothstep(0.48, 1.0, height));
        color *= 0.84 + 0.30 * sun;
    } else if (mode == 2) {
        float grade = length(n.xz) / n.y;
        color = mix(vec3(0.20, 0.46, 0.55), vec3(0.51, 0.76, 0.54), smoothstep(0.04, 0.06, grade));
        color = mix(color, vec3(0.96, 0.76, 0.41), smoothstep(0.14, 0.16, grade));
        color = mix(color, vec3(0.83, 0.34, 0.28), smoothstep(0.29, 0.31, grade));
    } else {
        color = n * 0.5 + 0.5;
    }
    if (contours) {
        float footprint = fwidth(position.y);
        float lines = max(0.46 * isoline(2.0, 0.65, footprint), 0.83 * isoline(10.0, 1.1, footprint));
        color = mix(color, vec3(0.07, 0.13, 0.19), lines);
    }
    finalColor = vec4(color, 1.0);
}
