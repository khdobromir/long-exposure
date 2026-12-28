#version 330 core

in vec3 vertexPosition;
uniform mat4 mvp;
uniform vec3 forward, right, up;
out vec3 ray;

void main() {
    gl_Position = mvp * vec4(vertexPosition, 1.0);
    ray = forward + right * gl_Position.x + up * gl_Position.y;
}
