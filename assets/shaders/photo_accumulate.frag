#version 330
in vec2 fragTexCoord;
uniform sampler2D texture0;
uniform sampler2D previousLight;
uniform float sampleWeight;
uniform bool sceneLinear;
out vec4 finalColor;

void main() {
    // Native materials use a gamma-2.2 display function. Undo that transfer
    // before integration, retaining above-one highlights in the float buffer.
    vec3 incoming = max(texture(texture0, fragTexCoord).rgb, vec3(0));
    if (!sceneLinear) incoming = pow(incoming, vec3(2.2));
    vec3 history = texture(previousLight, fragTexCoord).rgb;
    finalColor = vec4(history + incoming * sampleWeight, 1.0);
}
