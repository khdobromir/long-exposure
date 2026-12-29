#version 330 core

in vec3 vertexPosition;
in vec3 vertexNormal; // derivative of the span, in world space
in vec2 vertexTexCoord; // bank sign and radius in metres
in vec4 vertexColor;
uniform mat4 mvp;
uniform vec3 viewport; // width, height, focal length in pixels
out vec3 position;
out vec3 tint;
out float edge;
out float radius;

void main() {
    position = vertexPosition;
    tint = vertexColor.rgb;
    radius = vertexTexCoord.y * viewport.z;
    vec4 p = mvp * vec4(position,1);
    vec4 d = mvp * vec4(vertexNormal,0);
    // Homogeneous tangent. Never divide by the depth of a point behind the eye.
    vec2 t = (d.xy*p.w - p.xy*d.w) * viewport.xy;
    vec2 side = vec2(-t.y,t.x) * inversesqrt(max(dot(t,t),1e-12));
    edge = vertexTexCoord.x * (radius + .82*p.w);
    p.xy += side * (2.0*edge / viewport.xy);
    gl_Position = p;
}
