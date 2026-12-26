#version 330 core

in vec3 vertexPosition;
in vec4 vertexColor;
uniform mat4 mvp;
out vec3 position;
out vec4 color;

void main() {
    position = vertexPosition;
    color = vertexColor;
    gl_Position = mvp * vec4(vertexPosition, 1.0);
}
