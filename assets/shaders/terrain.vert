#version 330 core

in vec3 vertexPosition;
in vec3 vertexNormal;
in vec4 vertexTangent;
in vec2 vertexTexCoord;
in vec2 vertexTexCoord2;
uniform mat4 mvp;
out vec4 bands;
out vec2 paint;
out vec2 grading;
out vec3 position;
out vec3 normal;

void main() {
    position = vertexPosition;
    normal = vertexNormal;
    bands = vertexTangent;
    paint = vertexTexCoord;
    grading = vertexTexCoord2;
    gl_Position = mvp * vec4(position, 1.0);
}
