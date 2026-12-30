#version 330
in vec2 fragTexCoord;
uniform sampler2D texture0;
uniform float sampleWeight;
out vec4 finalColor;

void main() {
    finalColor = vec4(texture(texture0, fragTexCoord).rgb * sampleWeight, 1.0);
}
