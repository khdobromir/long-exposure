#version 330 core
in vec3 position;
in vec3 tint;
in float edge;
in float radius;
uniform vec3 eye;
uniform bool coastal;
uniform bool sceneLinear;
out vec4 finalColor;
@LIGHTING@
void main() {
    float x=abs(edge)*gl_FragCoord.w;
    float r=radius*gl_FragCoord.w;
    float coverage=smoothstep(-.82,.82,r-x)-smoothstep(-.82,.82,-r-x);
    vec3 light=ambientLight+sunlight*.37*cloudLight(position.xz);
    vec3 color=displayRGB(linearRGB(tint)*light);
    color=atmospheric(color,position,eye,coastal);
    finalColor=vec4(sceneLinear ? linearRGB(color) : color,coverage);
}
