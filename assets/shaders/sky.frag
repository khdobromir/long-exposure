#version 330 core

in vec3 ray;
out vec4 finalColor;

void main() {
    vec3 d = normalize(ray);
    float elevation = max(d.y, 0.0);
    vec3 sky = mix(vec3(0.84,0.905,0.93), vec3(0.16,0.49,0.77), 1.0-exp(-3.2*elevation));
    float glow = max(dot(d,normalize(vec3(-0.88,0.82,-0.37))),0.0);
    sky += vec3(0.17,0.125,0.07) * pow(glow,6.0) * smoothstep(0.0,0.4,elevation);
    finalColor = vec4(sky, 1.0);
}
