#pragma usage opaque shadow probe
uniform sampler2D uData;
uniform sampler2D uRegion;
uniform sampler2D uMask;
uniform sampler2D uShade;
uniform vec4 uWeather;
uniform int uRegional;
uniform int uPlanted;
uniform vec2 uCrossings;
flat varying int layer;
varying vec4 bands;
varying vec4 marking;
varying vec4 inset;
void vertex() {
    layer=int(TEXCOORD.y/4096.);
    if (layer==1 || layer==3 || layer==4) {
        ivec2 key=ivec2(TEXCOORD.x*2.,mod(TEXCOORD.y,4096.));
        bands=texelFetch(uData,key,0);
        marking=texelFetch(uData,key+ivec2(1,0),0);
    }
    inset=(vec4(C_LinearToSrgb(COLOR.rgb),COLOR.a)*255.-128.)/vec4(63,63,63,40);
    COLOR=vec4(1);
}
#ifdef STAGE_FRAG
@MASONRY@
float lineAA(float d,float w) {
    float a=max(fwidth(d)*.55,.001);
    return (1.-smoothstep(w-a,w+a,abs(d)))*min(1.,w/a);
}
float joinRoads(vec3 d) {
    float a=max(d.y,d.z);
    float h=max(0.,2.4-abs(d.y-d.z));
    a+=h*h/9.6;
    h=max(0.,2.4-abs(d.x-a));
    return max(a,d.x)+h*h/9.6;
}
float grain(vec2 p) {
    vec3 t=fract(p.xyx*vec3(.1031,.11369,.13787));
    t+=dot(t,t.yzx+19.19);
    return fract((t.x+t.y)*t.z);
}
float pools(vec2 p) {
    vec2 cell=floor(p);
    vec2 q=smoothstep(vec2(0),vec2(1),fract(p));
    return mix(mix(grain(cell),grain(cell+vec2(1,0)),q.x),
               mix(grain(cell+vec2(0,1)),grain(cell+1.),q.x),q.y);
}
#endif
void fragment() {
    vec3 p=POSITION;
    vec2 uv=p.xz*.0025+.5;
    vec4 climate=uRegional!=0 ? texture(uRegion,p.xz/1025.+.5) : uWeather;
    float wet=clamp(climate.z*1.95,0.,1.);
    float metal=0.;
    float rough=.82;
    vec3 base=mix(vec3(.33,.38,.28),vec3(.47,.49,.35),.5+.5*sin(p.z*.12+p.x*.03));
    float shelter=uPlanted!=0 ? texture(uShade,uv).r : 0.;
    if (layer<2) {
        float path=texture(uMask,uv).b;
        float px=max(.018,fwidth(path));
        base=mix(base,vec3(.57,.56,.52),smoothstep(.44-px,.44+px,path));
    }
    if (layer==1) {
        float primary=joinRoads(bands.xyz);
        float path=min(inset.z+.12,1.-abs(inset.w));
        float minor=max(inset.x,inset.y);
        float border=max(primary,max(minor,path));
        float edge=joinRoads(bands.xyz-vec3(2.,.56,.30));
        float mouth=smoothstep(-.02,.16,minor);
        float verge=(1.-smoothstep(-.04,.04,edge))*(1.-mouth);
        vec3 paving=vec3(.62,.63,.61)-.11*lineAA(mod(p.x,2.)-1.,.012);
        vec3 asphalt=mix(vec3(.29,.33,.37),vec3(.34,.37,.39),1.-smoothstep(-1.,1.5,max(bands.x,bands.y)));
        vec3 lane=mix(asphalt,paving,verge);
        if (primary<0.) lane=mix(vec3(.33,.35,.37),paving,smoothstep(.03,.16,path)*(1.-mouth));
        lane=mix(lane,vec3(.22,.26,.29),lineAA(edge+.06,.045)*(1.-mouth));
        vec3 ivory=vec3(.91,.89,.79);
        lane=mix(lane,ivory,lineAA(edge-.18,.055)*(1.-mouth));
        if (bands.y>=0. && marking.w>6. && bands.x< -1.)
            lane=mix(lane,ivory,lineAA(marking.x,.065)*lineAA(mod(marking.y,8.)-4.,1.65));
        if (bands.x>=0.) {
            float lateral=8.-bands.x;
            float rail=abs(lateral-@TRACK_OFFSET@)-@RAIL_OFFSET@;
            lane=mix(lane,vec3(.44,.47,.49),1.-smoothstep(2.83,2.91,lateral));
            lane=mix(lane,ivory,lineAA(lateral-2.92,.066));
            lane=mix(lane,vec3(.14,.18,.22),lineAA(rail,.094));
            metal=.92*lineAA(rail,.039);
            lane=mix(lane,vec3(.79,.81,.82),metal);
        }
        base=mix(base,lane,smoothstep(-.03,.03,border));
        rough=mix(.75,mix(.18,.32,verge),wet);
        rough=mix(rough,.14,metal);
        float fade=1.-smoothstep(.014,.15,length(fwidth(p.xz)));
        vec2 cell=floor(p.xz*38.);
        vec2 g=vec2(grain(cell),grain(cell+2.))-.5;
        float patchiness=pools(p.xz*1.6)+.5*pools(p.xz*5.)-.75;
        base*=1.-wet*.18+fade*g.x*.12;
        rough=clamp(rough+.14*patchiness*wet+g.y*.13*fade,.09,.95);
        vec2 ripple=vec2(pools(p.xz*9.),pools(p.zx*11.))-.5;
        NORMAL_MAP=vec3(.5+fade*g*(.065-.035*wet)*(1.-metal)+wet*ripple*.036,1.);
    } else if (layer==2) {
        float deck=TEXCOORD.x;
        base=NORMAL.y>.5 ? mix(vec3(.44,.45,.44),vec3(.72,.70,.64),smoothstep(.01,.08,deck)) :
             vec3(.32,.33,.34)+.14*deck+.19*smoothstep(.86,.94,deck);
    } else if (layer==3) {
        int kind=int(round(bands.x));
        vec2 q=p.xz/(kind<2?.46:.88);
        float seam=max(lineAA(fract(q.x+.5)-.5,.008),lineAA(fract(q.y+.5)-.5,.008));
        base=mix(vec3(.58,.58,.56),vec3(.82,.77,.68),bands.y)*(1.-.21*seam);
        if (kind==4) {
            bool stone=bands.y<.64;
            base=(stone ? vec3(.43,.46,.48) : vec3(.67,.65,.60))*courses(p,NORMAL,stone)*(.78+.22*exp(-bands.w*.85));
        }
        rough=.84-.44*wet;
        if (NORMAL.y>.9) base*=texture(uMask,uv).a;
    } else if (layer==4) base=bands.rgb;
    else if (layer==5) {
        base=mix(vec3(.18,.32,.25),vec3(.38,.47,.30),.5+.5*sin(p.x*.024+p.z*.018));
        base=mix(vec3(.42,.43,.40),base,smoothstep(.54,.84,NORMAL.y));
    }
    if (layer==5 && abs(p.x)>200.) {
        float run=abs(p.x)-200.;
        float lateral=abs(p.z+172.-smoothstep(188.,290.,run)*40.);
        float d=8.-length(vec2(lateral,max(0.,run-296.)));
        float rail=abs(lateral-@TRACK_OFFSET@)-@RAIL_OFFSET@;
        vec3 lane=mix(vec3(.59,.61,.61),vec3(.29,.33,.37),smoothstep(1.95,2.05,d));
        lane=mix(lane,vec3(.91,.89,.79),lineAA(d-2.18,.055));
        if (run<292.) {
            lane=mix(lane,vec3(.91,.89,.79),lineAA(lateral-2.92,.066));
            lane=mix(lane,vec3(.14,.18,.22),lineAA(rail,.094));
            lane=mix(lane,vec3(.76,.79,.80),lineAA(rail,.039));
        }
        base=mix(base,lane,smoothstep(-.05,.05,d));
    }
    if ((layer<2 && p.z< -180.) || (layer==4 && bands.w>.5 && bands.w<1.5)) {
        vec2 gap=abs(p.x-uCrossings);
        float edge=min(gap.x,gap.y);
        float drain=lineAA(edge-1.33,.092);
        float bars=lineAA(fract(p.z*11.)-.5,.15);
        float joint=lineAA(fract(p.z*.65)-.5,.012);
        vec3 paving=vec3(.72,.68,.59)*(1.-.24*joint-drain*(.36+.42*bars));
        base=mix(base,paving,1.-smoothstep(1.46,1.54,edge));
    }
    if (layer<4) base*=1.-.35*shelter;
    base=mix(base,vec3(.84,.9,.95),climate.w*smoothstep(.45,.94,NORMAL.y));
    ALBEDO=pow(max(base,vec3(0)),vec3(2.2));
    ROUGHNESS=rough;
    METALNESS=metal;
    SPECULAR=.45+.21*wet;
}
