#version 330
in vec2 fragTexCoord;
uniform sampler2D texture0;
uniform float elapsed;
uniform float sensorGain;
uniform bool sceneLinear;
out vec4 finalColor;

void main() {
    vec3 light = max(texture(texture0, fragTexCoord).rgb, vec3(0));
    light *= sensorGain / max(elapsed, 0.000001);
    if (sceneLinear) {
        vec3 excess = max(light - .58, vec3(0));
        light = min(light, vec3(.58)) + excess / (1. + excess / .42);
    }
    vec3 display = pow(light, vec3(1.0 / 2.2));
    finalColor = vec4(clamp(display, 0.0, 1.0), 1.0);
}
