#pragma usage opaque shadow probe
uniform sampler2D uRegion;
uniform sampler2D uLeaves;
uniform int uRegional;
uniform vec4 uWeather;
uniform vec3 uTint;
uniform float uBlossom;
void fragment() {
    int kind=int(round(ALPHA*255.));
    ALPHA=1.;
    if (kind==1 || kind==2 || kind==4 || kind==5) {
        vec3 leaf=texture(uLeaves,TEXCOORD).rgb;
        if (leaf.r<.40) discard;
        float autumn=smoothstep(.22,.68,uTint.r-uTint.g);
        float weight=kind==4 ? 1. : kind==1 ? .24 : 0.;
        ALBEDO=mix(ALBEDO,vec3(.67,.16,.022),autumn*weight)*(.34+leaf.g*1.23);
        if (kind==2) ALBEDO=mix(ALBEDO,vec3(.98,.51,.49),smoothstep(.35,.8,leaf.b)*uBlossom);
        ALBEDO*=mix(vec3(1),uTint,kind==4?.54:.22);
        vec4 climate=uRegional!=0 ? texture(uRegion,POSITION.xz/1025.+.5) : uWeather;
        ALBEDO=mix(ALBEDO,vec3(.55,.65,.71),climate.w*smoothstep(.45,.94,NORMAL.y)*.65);
    }
    ROUGHNESS=.84;
    SPECULAR=.16;
}
