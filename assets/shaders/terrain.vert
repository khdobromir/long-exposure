#version 330 core

in vec3 vertexPosition;
in vec4 vertexColor;
out vec4 finishColor;
out vec3 localInset;
out float pathOffset;
out float deck;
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
    finishColor = vertexColor;
    localInset = (255.0 * vertexColor.rgb - 128.0) / 63.0;
    pathOffset = (255.0 * vertexColor.a - 128.0) / 40.0;
    // Stair deck quads are ordered across the nosing, then across the back.
    deck = float((gl_VertexID % 4) / 2);
    position = vertexPosition;
    normal = vertexNormal;
    bands = vertexTangent;
    paint = vertexTexCoord;
    grading = vertexTexCoord2;
    gl_Position = mvp * vec4(position, 1.0);
}
