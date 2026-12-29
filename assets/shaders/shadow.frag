#version 330 core
in vec2 uv;
in float kind;
uniform sampler2D texture0;
uniform bool cutout;
out vec4 finalColor;
void main() {
    bool leaf=(kind>.5 && kind<2.5) || (kind>3.5 && kind<5.5);
    if(cutout && leaf && texture(texture0,uv).r<.4) discard;
    vec2 packedDepth=fract(min(gl_FragCoord.z,.99999)*vec2(1.,255.));
    packedDepth.x-=packedDepth.y/255.;
    finalColor=vec4(packedDepth,0.,1.);
}
