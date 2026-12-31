#version 330
in vec2 fragTexCoord;
uniform sampler2D texture0;
uniform sampler2D previousLight;
uniform float sampleWeight;
out vec4 finalColor;

void main() {
    // Scene materials use a gamma-2.2 display function. Undo that transfer
    // before integration, retaining above-one highlights in the float buffer.
    vec3 incoming = pow(max(texture(texture0, fragTexCoord).rgb, vec3(0)), vec3(2.2));
    vec3 history = texture(previousLight, fragTexCoord).rgb;
    finalColor = vec4(history + incoming * sampleWeight, 1.0);
}
