#pragma usage opaque shadow probe

uniform float uNight;
uniform vec4 uWeather;
uniform int uRegional;
uniform sampler2D uRegion;

flat varying int vFinish;
varying vec3 vToEye;

void vertex() {
    // Alpha carries a finish index, including zero on opaque trim.
    vFinish = int(round(255.0 * COLOR.a));
    COLOR.a = 1.0;
    vToEye = MATRIX_INV_VIEW[3].xyz - (MATRIX_MODEL * vec4(POSITION, 1.0)).xyz;
}

#ifdef STAGE_FRAG
@FINISHES@
@MASONRY@

float rule(float x, float width, float pixel) {
    return 1.0 - smoothstep(width - .5*pixel, width + .5*pixel, abs(x));
}

float repeatLine(float x, float width) {
    float pixel = max(.0001, fwidth(x));
    return rule(fract(x+.5)-.5, width, pixel) * (1.0-smoothstep(.17,.6,pixel));
}

float occupancy(vec2 p) {
    vec3 t = fract(p.xyx * vec3(.1031,.11369,.13787));
    t += dot(t,t.yzx+19.19);
    return fract((t.x+t.y)*t.z);
}

// Recesses have opaque backings. Let R3D reflect the street over the lit surface.
void glazing(int kind, vec2 paint, vec3 position, vec3 n, vec3 v,
             inout vec3 base, out vec3 glow, out float rough) {
    bool shop = kind==display || kind==shop_glass;
    vec2 uv = vec2(fract(paint.x), paint.y);
    vec2 px = max(fwidth(paint), vec2(.0001));
    float x = min(uv.x,1.0-uv.x), y = min(uv.y,1.0-uv.y);
    float jamb = rule(x,.034,px.x);
    float rail = rule(y,shop ? .052 : .038,px.y);
    if(shop || kind==lattice) rail = max(rail,rule(uv.y-.81,.013,px.y));
    if(kind==privacy || kind==balcony_door) rail = max(rail,rule(uv.y-.46,.015,px.y));

    vec3 across = vec3(n.z,0,-n.x);
    vec2 room = paint - vec2(dot(v,across),.48*v.y)*.45/max(.48,dot(v,n));
    vec2 address = vec2(floor(paint.x)+71.*floor(dot(position.xz,n.xz)*.28),
                        floor(position.y*.38+.21)+11.*floor(dot(position,across)*.21));
    float tenant = occupancy(address);
    vec3 lamp = mix(vec3(1.,.43,.13),vec3(1.,.75,.48),smoothstep(.76,.97,tenant));
    float light = uNight*smoothstep(.58,.68,tenant);
    vec3 backing = vec3(.016,.036,.057);
    float depth = .34 + .30*smoothstep(.0,.8,uv.y);
    if(shop) {
        float slot = room.x*10.;
        float top = .33 + .14*occupancy(vec2(floor(slot),address.y));
        float shelf = rule(room.y-.31,.016,px.y);
        float goods = rule(fract(slot)-.5,.32,px.x*10.) *
                      smoothstep(.29,.32,room.y) * (1.-smoothstep(top-px.y,top+px.y,room.y));
        float silhouette = max(shelf,max(goods*.82,1.-smoothstep(.18,.24,room.y)));
        silhouette = mix(silhouette,.24,smoothstep(.02,.07,px.x));
        float strip = rule(room.y-.84,.022,px.y)*step(.15,fract(room.x*.76));
        depth = (.33+.71*smoothstep(.08,.74,room.y))*(1.-.81*silhouette)
                *(1.-.68*repeatLine(room.x*.67,.049)) + strip*1.9;
        backing = vec3(.11,.055,.022)*depth + vec3(.016,.026,.032);
        lamp = kind==display ? vec3(1.,.74,.41) : vec3(1.,.45,.14);
        light = 1.22*uNight;
    } else if(kind==frosted || (kind==privacy && uv.y<.46)) {
        backing = vec3(.11,.17,.19);
        light *= .67;
    } else if(kind==curtain || kind==balcony_door) {
        float fold = .83+.11*sin(room.x*57.)+.06*sin(room.x*32.);
        float shade = 1.-smoothstep(.18,.24,fract(room.x));
        depth *= fold*(1.-.42*shade);
        backing = mix(backing,vec3(.39,.30,.21)*fold,kind==curtain ? .81 : .26);
    } else if(kind==blinds && uv.y>.27) {
        float slat = 1.-.54*repeatLine(position.y*25.,.10);
        backing = vec3(.108,.113,.108)*slat;
        depth *= slat;
    } else if(kind==lattice) {
        rail = max(rail,max(repeatLine(paint.x*7.,.11),rule(uv.y-.42,.019,px.y)));
        rail = max(rail,rule(uv.y,.14,px.y));
        backing = mix(vec3(.045,.054,.03),vec3(.28,.26,.16),uv.y);
        light *= .46;
    }
    float pane = 1.-max(jamb,rail);
    float topShade = .51+.49*smoothstep(.03,.25,1.-uv.y);
    base = mix(base,backing*topShade,pane);
    glow = lamp*light*depth*topShade*pane;
    rough = mix(.46,kind==frosted ? .48 : .12,pane);
}
#endif

void fragment() {
    vec3 position = POSITION;
    vec2 paint = TEXCOORD;
    int kind = vFinish;
    vec3 n = normalize(NORMAL);
    vec3 base = ALBEDO;
    float rough = .78;
    float metallic = 0.;
    vec3 glow = vec3(0.);
    if(kind==reflector) {
        base = vec3(.66,.73,.77);
        rough = .055;
        metallic = 1.;
    } else if(kind==luminaire) {
        glow = uNight*vec3(3.2,3.5,4.);
        rough = .26;
    } else if(kind==sleeve) {
        float stripe=repeatLine(paint.x*6.0,.22)*step(.063,paint.y)*step(paint.y,.937);
        base=mix(base,vec3(.87,.43,.027),stripe);
    } else if(kind==massing) {
        base*=.74+.26*smoothstep(0,.48,paint.y);
    } else if(kind==soffit) {
        base*=.87-.22*repeatLine(position.x/.23,.04)-.16*repeatLine(position.z/.23,.04);
    } else if(kind>=wall && kind<=concrete) {
        float y=position.y;
        base*=.62+.38*smoothstep(0,.66,paint.y);
        float grain=fract(52.982*fract(dot(position,vec3(3.21,6.35,7.77))));
        base*=1.0+.031*(grain-.5)*(1.0-smoothstep(.002,.016,fwidth(y)));
        if(kind==timber || kind==siding) {
            float line=y/(kind==timber ? .148 : .245);
            base*=1.0-.25*repeatLine(line,.046)+.10*repeatLine(line-.083,.025);
            if(kind==timber) base*=.90+.06*sin(floor(line)*8.57);
        }
        if(kind==concrete) {
            float along=dot(position.xz,vec2(n.z,-n.x));
            base*=1.0-.17*max(repeatLine(y/.91,.01),repeatLine(along/1.82,.006));
            rough=.86;
        }
    } else if(kind==screen) {
        float slat=paint.x/.083;
        base*=.91-.58*repeatLine(slat,.095)+.24*repeatLine(slat-.16,.045);
        base*=.65+.35*smoothstep(0,.27,paint.y);
    } else if(kind==masonry || kind==blockwork || kind==rendered) {
        float stone=courses(position,n,kind!=blockwork);
        if(kind==rendered) {
            float skirt=1.0-smoothstep(.46,.47,paint.y);
            base=mix(base,vec3(.126,.143,.16)*stone,skirt);
        } else base*=stone;
        base*=(.73+.27*smoothstep(.25,.55,paint.y))*(1.0-.26*smoothstep(.84,1.0,paint.y));
    } else if(kind==drain) {
        base*=.62+.51*sin(3.14*paint.x)+.31*repeatLine(position.y/.94,.022);
    } else if(kind==cladding) {
        float u=dot(vec3(n.z,0,-n.x),position);
        base*=.98-.3*repeatLine(u/.156,.043);
        base*=.58+.42*smoothstep(0,.63,paint.y);
    } else if(kind==gable) {
        base*=.87;
    } else if(kind==tile || kind==seam) {
        vec3 across=normalize(vec3(n.z,0,-n.x));
        float u=dot(across,position);
        if(kind==seam) {
            float rib=u/.42;
            base*=1.-.33*repeatLine(rib,.032)+.32*repeatLine(rib+.05,.018);
            metallic=.44;
            rough=.36;
        } else {
            float x=u/.292, y=dot(position,cross(n,across))/.255;
            float fade=1.-smoothstep(.14,.55,fwidth(x));
            float slope=.32*cos(6.283*x)*fade;
            vec2 axis=vec2(dot(TANGENT,across),dot(BITANGENT,across));
            NORMAL_MAP=.5+.5*normalize(vec3(slope*axis,1.));
            base*=.98+.13*sin(6.283*x)*fade-.36*repeatLine(y,.055)+.13*repeatLine(y-.095,.035);
            rough=.36;
        }
    } else if(kind==metal) {
        metallic=.63;
        rough=.26;
        base*=.76+.32*paint.y+.34*rule(paint.y-.87,.048,max(fwidth(paint.y),.0001));
    } else if((kind>=glass && kind<=lattice) || kind==display || kind==shop_glass || kind==privacy || kind==blinds || kind==balcony_door) {
        glazing(kind,paint,position,n,normalize(vToEye),base,glow,rough);
    } else if(kind==lacquer) {
        rough=.31;
        base*=.77+.29*paint.y-.44*repeatLine(paint.y*7,.025);
        if(paint.x>.77 && paint.x<.935) base=vec3(.17,.25,.27);
    } else if(kind==door) {
        base*=.76+.21*paint.y-.31*repeatLine(paint.x*8,.043);
        if(paint.x>.23 && paint.x<.34 && paint.y>.12 && paint.y<.89)
            base=vec3(.16,.26,.29);
    } else if(kind==shutter) {
        metallic=.28;
        rough=.42;
        base*=.92-.34*repeatLine(position.y/.056,.074)+.13*repeatLine(position.y/.056+.18,.05);
    } else if(kind==canvas) {
        base=mix(base,vec3(.89,.66,.34),repeatLine(paint.x*8.0,.19));
    } else if(kind==signboard || kind==diamond || kind==sunrise || kind==banner) {
        vec2 p=paint-vec2(0,.5);
        vec2 px=max(fwidth(paint),vec2(.001));
        float rim=rule(abs(paint.y-.5)-.415,.017,px.y);
        float mark;
        if(kind==signboard) {
            mark=rule(p.y-.07*sin(9.0*p.x),.068,px.y)*(1.0-smoothstep(.28,.31,abs(p.x)));
            mark=max(mark,rule(length(p-vec2(.085,.18)),.087,px.y));
        } else if(kind==diamond) {
            mark=rule(abs(p.x)+abs(p.y)-.23,.043,px.y);
            mark=max(mark,rule(abs(p.x)+abs(p.y),.1,px.y));
        } else if(kind==banner) {
            mark=rule(abs(p.x)-.14,.043,px.x)+rule(p.x,.039,px.x);
            mark*=1.0-smoothstep(.165,.23,abs(p.y));
            rim=0.0;
        } else {
            mark=rule(length(p),.236,px.y);
            mark*=1.0-rule(p.y+.036,.031,px.y);
        }
        base=mix(base,vec3(.98,.75,.42),max(mark,rim));
        if(kind!=banner) glow=base*vec3(1.62,1.21,.86)*uNight;
    } else if(kind==condenser) {
        vec2 p=(paint-vec2(.385,.5))*vec2(1.47,1.0);
        float d=length(p);
        float fan=.205+.18*repeatLine(d*15,.15)+.15*repeatLine(p.x*14,.082);
        fan+=.46*rule(d,.075,.014)+.45*rule(d-.376,.016,.012);
        base*=mix(fan,1.0,smoothstep(.381,.41,d));
        if(paint.x>.74 && paint.x<.94 && paint.y>.72 && paint.y<.84) base*=.44;
    }
    vec4 climate = uRegional!=0 ? textureLod(uRegion,(position.xz*.04+20.5)/41.,0.) : uWeather;
    float upward = smoothstep(.24,.91,n.y);
    float wet = upward*climate.z;
    float snow = upward*climate.w;
    base *= 1.-.21*wet;
    ALBEDO = mix(clamp(base,0.,1.),vec3(.68,.75,.83),snow);
    METALNESS = metallic*(1.-snow);
    ROUGHNESS = mix(mix(rough,min(.21,rough),wet),.89,snow);
    SPECULAR = .5;
    EMISSION = glow;
}
