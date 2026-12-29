#version 330 core

in vec3 position;
in vec3 normal;
in vec4 finishColor;
in vec2 paint;
uniform sampler2D texture0;
uniform vec3 eye;
uniform bool coastal;
out vec4 finalColor;

void main() {
    int kind = int(round(255.0*finishColor.a));
    vec3 n = normalize(normal);
    vec3 light = normalize(vec3(-.88,.82,-.37));
    float sun = dot(n,light);
    vec3 color = finishColor.rgb;
    if (kind==1 || kind==2) {
        vec3 leaf = texture(texture0,paint).rgb;
        if (leaf.r<.40) discard;
        color *= .38 + leaf.g*.98;
        if (kind==2) color=mix(color,vec3(.99,.74,.72),smoothstep(.35,.8,leaf.b));
        float transmission = max(dot(normalize(position-eye),light),0.0);
        color *= vec3(.41,.51,.63) + vec3(.76,.65,.43)*smoothstep(-.4,.95,sun)
                 + vec3(.22,.18,.04)*transmission*transmission;
    } else {
        if (kind==3) {
            vec2 grain = vec2(dot(position.xz,vec2(119,78)),position.y*4.0);
            color *= 1.0+.053*sin(grain.x+sin(grain.y))*exp(-length(fwidth(grain))*.36);
        }
        color *= vec3(.54,.61,.7)+vec3(.71,.61,.48)*max(sun,0.0);
    }
    float d = distance(position.xz,eye.xz);
    vec3 fog = coastal ? mix(vec3(.48,.69,.88),vec3(.84,.905,.93),smoothstep(600.,6100.,d))
                       : vec3(.81,.86,.89);
    finalColor = vec4(mix(fog,color,exp(-(coastal?.00052:.0025)*d)),1.0);
}
