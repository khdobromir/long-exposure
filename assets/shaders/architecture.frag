#version 330 core

in vec3 position;
in vec3 normal;
in vec2 paint;
in vec4 finishColor;
uniform vec3 eye;
uniform sampler2D grainMap;
uniform bool coastal;
out vec4 finalColor;

@FINISHES@
@MASONRY@
@LIGHTING@
vec3 air(vec3 color) { return atmospheric(color,position,eye,coastal); }

float rule(float x, float width, float pixel) {
    return 1.0-smoothstep(width-.5*pixel,width+.5*pixel,abs(x));
}

float repeatLine(float x,float width) {
    float pixel=max(.0001,fwidth(x));
    return rule(fract(x+.5)-.5,width,pixel)*(1.0-smoothstep(.17,.6,pixel));
}

vec3 roofing(vec3 base, vec3 n, int kind) {
    vec3 across=normalize(vec3(n.z,0,-n.x));
    float u=dot(across,position);
    if(kind==seam) {
        float rib=u/.42;
        return base*(1.0-.33*repeatLine(rib,.032)+.32*repeatLine(rib+.05,.018));
    }
    float x=u/.292, y=dot(position,cross(n,across))/.255;
    float wave=sin(6.283*x);
    float ridge=pow(.5+.5*wave,4.0);
    float fade=1.0-smoothstep(.14,.55,fwidth(x));
    float lip=repeatLine(y,.055);
    float relief=(.27*ridge+.10*cos(6.283*x)-.06)*fade;
    return base*(.96+relief-.31*lip+.13*repeatLine(y-.095,.035));
}

vec3 glazing(vec3 frame, vec3 n, vec3 v, int kind) {
    bool shop=kind==display || kind==shop_glass;
    vec2 uv=vec2(fract(paint.x),paint.y);
    vec2 px=max(fwidth(paint),vec2(.0001));
    float x=min(uv.x,1.0-uv.x), y=min(uv.y,1.0-uv.y);
    float fresnel=pow(1.0-clamp(dot(v,n),0.0,1.0),3.0);
    float variation=.5+.5*sin(floor(paint.x)*16.0+n.x*33.0+position.y*.7);
    vec3 inside=mix(vec3(.055,.067,.109),vec3(.111,.16,.15),variation);
    float lateral=dot(v,vec3(n.z,0,-n.x));
    float behind=paint.x-lateral*.13;
    vec2 room=vec2(paint.x,paint.y)-vec2(lateral,.48*v.y)*.45/max(.48,dot(v,n));
    if(kind==frosted || (kind==privacy && uv.y<.46)) inside=vec3(.36,.44,.47);
    if(kind==curtain || kind==balcony_door) {
        float folds=.74+.1*sin(behind*57.0)+.07*sin(behind*32.0);
        float hem=.22+.095*sin(uv.y*5.0+1.2);
        float closed=kind==curtain ? .81 : .26;
        inside=mix(inside,vec3(.68,.62,.535)*folds,
                   (1.0-smoothstep(hem,hem+.018,behind))*.6+closed*.54);
    }
    if(kind==blinds && uv.y>.27)
        inside=vec3(.32,.33,.32)*(.96-.42*repeatLine(position.y*25.0,.10));

    // A soft broken skyline and the tint of the sky move with the view.
    // The lower pane retains the darker room colour at street level.
    float skyline=.09+.044*sin(lateral*14.0)+.049*sin(floor(lateral*9.0)*2.1);
    float horizon=smoothstep(skyline-.038,skyline+.041,-v.y);
    vec3 reflected=mix(skyHorizon*vec3(.21,.32,.41),skyColor(reflect(-v,n)),horizon);
    reflected*=.69+.31*smoothstep(.02,.07,abs(fract(lateral*8.)-.5));
    float night=1.-smoothstep(.20,.49,luminance(skyHorizon));
    vec2 address=vec2(floor(paint.x)+71.*floor(dot(position.xz,n.xz)*.28),
                      floor(position.y*.38+.21)+11.*floor(dot(position.xz,vec2(n.z,-n.x))*.21));
    float occupant=hashWeather(address);
    float lit=night*smoothstep(.58,.68,occupant);
    if(shop) lit=night;
    if(kind==frosted || kind==privacy)lit*=.67;
    vec3 lamp=mix(vec3(1.,.63,.285),vec3(1.,.86,.64),smoothstep(.76,.97,occupant));
    float depth=.58+.42*variation;
    if(shop) {
        float shelf=rule(room.y-.31,.016,px.y);
        float slot=room.x*10.;
        float goods=hashWeather(vec2(floor(slot),floor(dot(position.xz,n.xz))));
        float top=.335+.134*goods;
        float width=.38-.19*smoothstep(top-.035,top-.021,room.y);
        float item=rule(fract(slot)-.5,width,px.x*10.)*step(.31,room.y)*(1.-smoothstep(top-px.y,top+px.y,room.y));
        float silhouette=max(shelf,max(item*.81,1.-smoothstep(.20,.24,room.y)));
        silhouette=mix(silhouette,.24, smoothstep(.02,.07,px.x));
        float mullion=repeatLine(room.x*.67,.049);
        float strip=rule(room.y-.84,.019,px.y)*step(.15,fract(room.x*.76));
        depth=(.42+.51*smoothstep(.12,.77,room.y)+.08*variation)
              *(1.-.75*silhouette)*(1.-.71*mullion)+strip*.72;
        inside=vec3(.39,.258,.16)*depth+vec3(.065,.079,.084);
        lamp=kind==display ? vec3(1.,.84,.56) : vec3(1.,.63,.29);
    }
    inside=mix(inside*(.34+.66*luminance(skyHorizon)),lamp*depth,lit);
    vec3 col=mix(inside,reflected,.22+.17*horizon+.42*fresnel);
    col*=.51+.49*smoothstep(.03,.25,1.0-uv.y);
    float jamb=rule(x,.034,px.x);
    float rail=rule(y,kind==display ? .052:.038,px.y);
    if(kind==display || kind==lattice)
        rail=max(rail,rule(uv.y-.81,.013,px.y));
    if(kind==display) {
        col=mix(col,vec3(.77,.74,.62),.56*rule(uv.y-.407,.016,px.y));
        col+=vec3(.12,.081,.05)*rule(uv.y-.79,.009,px.y);
    }
    if(kind==privacy || kind==balcony_door) rail=max(rail,rule(uv.y-.46,.015,px.y));
    if(kind==lattice) {
        col=mix(vec3(.22,.23,.21),vec3(.55,.53,.42),uv.y);
        rail=max(rail,max(repeatLine(paint.x*7.0,.11),rule(uv.y-.42,.019,px.y)));
        rail=max(rail,rule(uv.y,.14,px.y));
    }
    float glint=rule(x-.022,.003,px.x)+rule(y-.023,.004,px.y);
    vec3 light=linearRGB(col)*(1.+lit*(shop?1.12:.45));
    return mix(light,frame+.116*glint,max(jamb,rail));
}

void main() {
    int kind=int(finishColor.a*255.0+.5);
    vec3 n=normalize(normal), v=normalize(eye-position);
    vec3 base=finishColor.rgb;

    if(kind==reflector) {
        vec3 ray=reflect(-v,n);
        float horizon=smoothstep(-.03,.03,ray.y+.09);
        float verge=smoothstep(.03,.07,abs(ray.x*.37+ray.z*.28)+ray.y*.47);
        vec3 reflected=mix(skyHorizon*.31,skyColor(ray),horizon);
        reflected=mix(reflected,skyHorizon*.24,verge*(1.-smoothstep(.09,.15,ray.y))*.81);
        reflected=linearRGB(reflected)+sunlight*.04*smoothstep(.92,1.,dot(ray,sunDirection));
        finalColor=vec4(air(reflected),1);
        return;
    } else if(kind==sleeve) {
        float stripe=repeatLine(paint.x*6.0,.22)*step(.063,paint.y)*step(paint.y,.937);
        base=mix(base,vec3(.94,.69,.18),stripe);
    } else if(kind==massing) {
        base*=.74+.26*smoothstep(0,.48,paint.y);
    } else if(kind==soffit) {
        base*=.87-.22*repeatLine(position.x/.23,.04)-.16*repeatLine(position.z/.23,.04);
    } else if(kind>=wall && kind<=concrete) {
        float y=position.y;
        base*=.62+.38*smoothstep(0,.66,paint.y);
        vec2 panel=vec2(dot(position.xz,vec2(n.z,-n.x)),y);
        float fleck=texture(grainMap,panel/4.).r-.5;
        float weathering=texture(grainMap,panel/64.).r-.5;
        base*=1.+.085*fleck+.064*weathering;
        if(kind==timber || kind==siding) {
            float line=y/(kind==timber ? .148 : .245);
            base*=1.0-.25*repeatLine(line,.046)+.10*repeatLine(line-.083,.025);
            if(kind==timber) {
                float fibre=texture(grainMap,panel*vec2(.019,.37)).r-.5;
                base*=vec3(1.08,.96,.85)*(.96+.085*sin(floor(line)*8.57)+.26*fibre);
            }
        }
        if(kind==concrete) {
            float joint=max(repeatLine(y/.91,.01),repeatLine(panel.x/1.82,.006));
            base*=vec3(.92,.958,.99)*(1.+.15*fleck+.10*weathering-.18*joint);
        }
    } else if(kind==screen) {
        float slat=paint.x/.083;
        base*=.91-.58*repeatLine(slat,.095)+.24*repeatLine(slat-.16,.045);
        base*=.65+.35*smoothstep(0,.27,paint.y);
    } else if(kind==masonry || kind==blockwork || kind==rendered) {
        float stone=courses(position,n,kind!=blockwork);
        if(kind==rendered) {
            float skirt=1.0-smoothstep(.46,.47,paint.y);
            base=mix(base,vec3(.39,.415,.44)*stone,skirt);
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
        base=roofing(base,n,kind);
        if(kind==tile) {
            vec3 across=normalize(vec3(n.z,0,-n.x));
            float u=dot(across,position)/.292;
            n=normalize(n+across*.32*cos(6.283*u)*(1.-smoothstep(.15,.55,fwidth(u))));
        }
    } else if(kind==metal) {
        base*=.76+.32*paint.y+.34*rule(paint.y-.87,.048,max(fwidth(paint.y),.0001));
    } else if((kind>=glass && kind<=lattice) || kind==display || kind==shop_glass || kind==privacy || kind==blinds || kind==balcony_door) {
        finalColor=vec4(air(glazing(litSurface(base,n,position,eye,.62,.3,0.),n,v,kind)),1);
        return;
    } else if(kind==lacquer) {
        base*=.77+.29*paint.y-.44*repeatLine(paint.y*7,.025);
        if(paint.x>.77 && paint.x<.935) base=vec3(.45,.54,.56);
    } else if(kind==door) {
        base*=.76+.21*paint.y-.31*repeatLine(paint.x*8,.043);
        if(paint.x>.23 && paint.x<.34 && paint.y>.12 && paint.y<.89)
            base=vec3(.44,.55,.57);
    } else if(kind==shutter) {
        base*=.92-.34*repeatLine(position.y/.056,.074)+.13*repeatLine(position.y/.056+.18,.05);
    } else if(kind==canvas) {
        base=mix(base,vec3(.95,.83,.62),repeatLine(paint.x*8.0,.19));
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
        base=mix(base,vec3(.99,.88,.68),max(mark,rim));
    } else if(kind==condenser) {
        vec2 p=(paint-vec2(.385,.5))*vec2(1.47,1.0);
        float d=length(p);
        float fan=.205+.18*repeatLine(d*15,.15)+.15*repeatLine(p.x*14,.082);
        fan+=.46*rule(d,.075,.014)+.45*rule(d-.376,.016,.012);
        base*=mix(fan,1.0,smoothstep(.381,.41,d));
        if(paint.x>.74 && paint.x<.94 && paint.y>.72 && paint.y<.84) base*=.44;
    }
    float weatherable=(kind==tile || kind==seam || kind==roof || kind==plain || kind==concrete || kind==masonry || kind==blockwork || kind==rendered)?1.:.32;
    float rough=kind==metal?.16:(kind==seam || kind==lacquer || kind==tile)?.36:.78;
    vec3 color=litSurface(base,n,position,eye,rough,weatherable,weatherable);
    if(kind==display || kind==signboard || kind==diamond || kind==sunrise) {
        float night=1.-smoothstep(.15,.47,luminance(skyHorizon));
        float lease=smoothstep(.20,.43,hashWeather(floor(position.xz*.16)));
        color+=linearRGB(base)*vec3(1.7,1.33,.91)*night*lease;
    }
    finalColor=vec4(air(color),1);
}
