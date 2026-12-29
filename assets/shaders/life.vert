#version 330 core
in vec3 vertexPosition;
in vec3 vertexNormal;
in vec4 vertexColor;
uniform mat4 mvp, matModel, matNormal;
out vec3 position;
out vec3 normal;
out vec4 finishColor;

void main() {
    position=(matModel*vec4(vertexPosition,1.0)).xyz;
    normal=normalize((matNormal*vec4(vertexNormal,0.0)).xyz);
    finishColor=vertexColor;
    gl_Position=mvp*vec4(vertexPosition,1.0);
}
