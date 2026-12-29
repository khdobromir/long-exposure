#version 330 core

in vec3 position;
in vec3 tint;
in float edge;
in float radius;
uniform vec3 eye;
uniform bool coastal;
out vec4 finalColor;

void main() {
    // Convolve both edges with the same pixel filter, including subpixel strands.
    float x = abs(edge)*gl_FragCoord.w;
    float r = radius*gl_FragCoord.w;
    float coverage = smoothstep(-.82,.82,r-x) - smoothstep(-.82,.82,-r-x);
    float d = distance(eye.xz,position.xz);
    vec3 air = coastal ? vec3(.48,.69,.88) : vec3(.81,.86,.89);
    float transmission = exp(-(coastal ? .00052 : .0025)*d);
    finalColor = vec4(mix(air,tint,transmission),coverage);
}
