#version 330
in vec2 fragTexCoord;
uniform sampler2D texture0;
uniform float elapsed;
uniform float sensorGain;
out vec4 finalColor;
@OUTPUT@

void main() {
    vec3 light = texture(texture0, fragTexCoord).rgb;
    finalColor = vec4(displayRGB(light * (sensorGain / max(elapsed, 0.000001))), 1.0);
}
