#version 330 core
in vec3 vertexPosition;
in vec4 vertexColor;
in vec2 vertexTexCoord;
uniform mat4 mvp;
out vec2 uv;
out float kind;
void main() {
    gl_Position=mvp*vec4(vertexPosition,1.);
    uv=vertexTexCoord;
    kind=vertexColor.a*255.;
}
