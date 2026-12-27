#version 330 core

in vec3 vertexPosition;
in vec3 vertexNormal;
uniform mat4 mvp;
out vec3 position;
out vec3 normal;

void main() {
    position = vertexPosition;
    normal = vertexNormal;
    gl_Position = mvp * vec4(position, 1.0);
}
