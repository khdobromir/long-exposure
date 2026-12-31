#pragma usage opaque probe
uniform float uSeconds;
uniform float uWind;
void fragment() {
    vec2 p=POSITION.xz;
    float t=uSeconds*6.2831853/128.;
    vec2 phase=vec2(dot(p,vec2(.34,.67))+27.*t,dot(p,vec2(1.7,-2.15))+51.*t);
    vec2 ripple=vec2(dot(p,vec2(-1.6,6.9))-85.*t,dot(p,vec2(7.7,10.8))+114.*t);
    vec2 slope=.019*cos(phase)+.036*cos(ripple+sin(phase))*(1.-smoothstep(vec2(.65),vec2(3),fwidth(ripple)));
    NORMAL=normalize(vec3(slope.x*(1.+uWind),1.,slope.y*(1.+uWind)));
    vec3 sea=mix(vec3(.006,.095,.18),vec3(.008,.22,.24),TEXCOORD.x);
    ALBEDO=sea*(.94+.14*sin(phase.x)+.05*cos(phase.y)+.07*ALBEDO.r)*mix(.48,1.,smoothstep(0.,2.4,TEXCOORD.y));
    ROUGHNESS=.16;
    SPECULAR=.58;
}
