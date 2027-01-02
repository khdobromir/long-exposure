#version 330 core

in vec3 position;
in vec3 localInset;
in float pathOffset;
in float deck;
in vec3 normal;
uniform vec3 eye;
uniform sampler2D grainMap;
uniform sampler2D asphaltMap;
uniform vec2 elevations;
uniform int mode;
uniform bool contours;
out vec4 finalColor;

in vec4 bands;   // Inset from each corridor edge, absolute profile grade
in vec2 paint;   // Collector lateral offset and station in metres
in vec2 grading; // Signed earthwork and distance from a collector endpoint
uniform int roadMode;

uniform bool coastal;
uniform vec2 crossings;

#define URBAN
#define TRAM_RECEIVER
@LIGHTING@
@MATERIALS@
vec3 air(vec3 color) { return atmospheric(color,position,eye,coastal); }

float stripe(float distanceToLine, float halfWidth, float pixel) {
    float blur = max(pixel * 0.6, 0.001);
    return (1.0 - smoothstep(halfWidth - blur, halfWidth + blur, abs(distanceToLine)))
           * min(1.0, halfWidth / blur);
}

// Smooth union of adjacent corridors, separately for verge and asphalt.
float joinStreets(vec3 d) {
    float a = max(d.y, d.z);
    float h = max(0.0, 2.4 - abs(d.y - d.z));
    a += h * h / 9.6;
    h = max(0.0, 2.4 - abs(d.x - a));
    return max(a, d.x) + h * h / 9.6;
}

vec3 streets(vec3 ground, float sun, vec3 n) {
    float primary = joinStreets(bands.xyz);
    // Interpolate across the centre before taking the absolute value on narrow paths.
    // Keep the radial cap at both ends, with room for the narrow edge trim.
    float path = min(localInset.z + 0.12, 1.0 - abs(pathOffset));
    float street = max(localInset.x, localInset.y);
    float minor = max(street, path);
    float inset = max(primary, minor);
    float pathAA = clamp(0.55 * fwidth(path), 0.001, 0.5);
    float streetAA = clamp(0.55 * fwidth(street), 0.001, 0.5);
    float foot = smoothstep(-pathAA, pathAA, path) * (1.0 - smoothstep(-streetAA, streetAA, street));
    bool laneStreet = localInset.y > localInset.x;
    float pixel = clamp(fwidth(inset), 0.001, 1.0);
    float cover = smoothstep(-0.55 * pixel, 0.55 * pixel, inset);
    bool tram = bands.x >= 0.0;
    bool collector = bands.y >= 0.0;
    // RoadMode::classes, graph, grade
    if (roadMode == 1 || roadMode == 2) {
        vec3 road = tram ? vec3(1.0, 0.68, 0.18) :
                    collector ? vec3(0.13, 0.87, 0.98) : vec3(1.0, 0.49, 0.64);
        if (primary < 0.0 && minor > primary)
            road = mix(laneStreet ? vec3(0.99, 0.57, 0.27) : vec3(0.60, 0.85, 0.33),
                       vec3(0.40, 0.96, 0.71), foot);
        return mix(ground * 0.73, road, cover);
    }
    if (roadMode == 6) {
        float grade = bands.w;
        vec3 road = grade < 0.05 ? vec3(0.23, 0.87, 0.55) :
                    grade < 0.08 ? vec3(1.0, 0.86, 0.23) :
                    grade <= 0.12 ? vec3(1.0, 0.49, 0.14) : vec3(0.96, 0.16, 0.23);
        return mix(ground, road, cover);
    }

    if(cover==0.) return ground;
    float residential = 1.0 - smoothstep(-1.0, 1.5, max(bands.x, bands.y));
    vec3 asphalt = mix(vec3(0.29, 0.33, 0.37), vec3(0.34, 0.37, 0.39), residential);
    vec3 slab = vec3(0.65, 0.67, 0.66);
    vec3 ivory = vec3(0.91, 0.89, 0.79);
    vec3 drain = vec3(0.22, 0.27, 0.30);
    float edge = joinStreets(bands.xyz - vec3(2.0, 0.56, 0.30));
    float blur = clamp(fwidth(edge), 0.001, 1.0);
    float shoulder = 1.0 - smoothstep(-0.5 * blur, 0.5 * blur, edge);
    float joint = stripe(mod(position.x, 2.0) - 1.0, 0.01, fwidth(position.x));
    float slabTone=hashWeather(vec2(floor(.5*position.x+.5),sign(position.z+172.)))-.5;
    vec3 paving = tram ? slab*(1.+.11*slabTone-.21*joint) : slab;
    // A vehicle mouth cuts through the verge and interrupts both edge treatments.
    float mouth = smoothstep(-streetAA, streetAA, street - 0.12);
    float lip = smoothstep(0.04, 0.15, street);
    vec3 local = mix(vec3(0.59, 0.59, 0.54), vec3(0.32, 0.34, 0.35), lip);
    if (laneStreet) local = mix(vec3(0.27, 0.29, 0.30), vec3(0.42, 0.41, 0.39), lip);
    vec3 concrete = mix(vec3(0.43, 0.44, 0.42), vec3(0.71, 0.69, 0.62), smoothstep(0.04, 0.15, path));
    // A covered gutter along one edge of the walk. Its joints run across
    // the grating and fade before the spacing falls below a pixel.
    float station = -paint.y;
    float bars = stripe(fract(station * 12.0) - 0.5, 0.15, fwidth(station) * 12.0);
    float grate = stripe(pathOffset - 0.82, 0.092, fwidth(pathOffset));
    float jointWalk = stripe(fract(station * .72) - .5, .009, fwidth(station) * .72);
    float away = (1.0 - smoothstep(-3.1, -2.95, bands.y)) * smoothstep(.1, .6, station);
    concrete *= 1.0 - away * (grate * (0.32 + 0.46 * bars) + .21 * jointWalk);
    local = mix(local, concrete, foot);
    float vergeAA = clamp(0.55 * fwidth(primary), 0.001, 0.5);
    float verge = smoothstep(-vergeAA,vergeAA,primary)*(1.-mouth);
    vec3 surface = mix(asphalt,mix(local,mix(asphalt,paving,.84),verge),shoulder);
    surface = mix(surface, drain, stripe(edge + 0.06, 0.045, blur) * (1.0 - mouth));
    surface = mix(surface, ivory, stripe(edge - 0.18, 0.055 - 0.016 * residential, blur)
                                   * (1.0 - 0.3 * residential) * (1.0 - mouth));
    float lane = stripe(paint.x, 0.065, fwidth(paint.x));
    float dash = stripe(mod(paint.y, 8.0) - 4.0, 1.65, fwidth(paint.y));
    if (collector && !tram && grading.y > 6.0 && bands.x < -1.0)
        surface = mix(surface, ivory, lane * dash * 0.85);
    float steel=0.;
    if (tram) {
        float lateral = 8.0 - bands.x;
        float rail = abs(lateral - @TRACK_OFFSET@) - @RAIL_OFFSET@;
        surface = mix(surface, vec3(0.46, 0.49, 0.50), 1.0 - smoothstep(2.83, 2.91, lateral));
        surface = mix(surface, ivory, stripe(lateral - 2.92, 0.066, pixel));
        surface = mix(surface, vec3(0.14, 0.18, 0.22), stripe(rail, 0.094, pixel));
        steel=stripe(rail,.039,pixel);
        surface=mix(surface,vec3(.69,.73,.77),steel);
    }
    // The local street can cut through a main road shoulder. Keep its asphalt through the mouth.
    float apron=shoulder*mix(max(foot,1.-lip),1.,verge);
    vec4 stone=texture(asphaltMap,position.xz/3.2);
    vec4 slabDetail=texture(concreteMap,position.xz/2.2);
    vec4 detail=mix(stone,slabDetail,apron);
    float patchTone=texture(asphaltMap,position.xz/31.).a-.5;
    float curb=1.-smoothstep(.10,.64,abs(edge));
    float pathWear=(1.-smoothstep(.12,.49,abs(edge-1.08)))*(1.-apron);
    float paintMask=smoothstep(.72,.86,surface.r);
    float visible=(1.-steel)*(1.-.8*paintMask);
    float grain=detail.r-.44;
    float binder=detail.a-.5;
    float repair=smoothstep(.19,.26,patchTone+.16*binder)*(1.-apron);
    surface*=1.+visible*(.45*grain+.084*binder+.084*patchTone-.12*curb-.094*repair-.085*pathWear);
    float rough=mix(.76+.06*apron+.28*binder-.18*paintMask-.11*pathWear-.09*repair,.19,steel);
    float retention=1.-.34*apron-.34*binder-.51*patchTone+.08*pathWear;
    vec2 bump=relief(detail)*visible*.13;
    vec3 lit = mode==0 ? litSurface(surface,n,position,eye,rough,mix(retention,.84,steel),.80,vec3(bump.x,0,bump.y))
        : linearRGB(surface * (vec3(0.57, 0.62, 0.69) + sun * vec3(0.68, 0.59, 0.48)));
    return mix(ground, air(lit), cover);
}

float isoline(float interval, float width, float footprint) {
    float offset = abs(fract(position.y / interval + 0.5) - 0.5) * interval;
    float pixel = max(footprint, 0.0001);
    float ink = 1.0 - smoothstep(width - 0.5, width + 0.5, offset / pixel);
    return ink * smoothstep(0.0001, 0.001, footprint)
               * (1.0 - smoothstep(0.18, 0.45, footprint / interval));
}

uniform int parcelMode;
uniform sampler2D texture0;
uniform sampler2D texture1;
uniform bool planted;

float shelter() {
    return texture(texture1,position.xz/vec2(textureSize(texture0,0))+.5).r;
}

vec3 land(vec3 color) {
    vec2 uv = position.xz / vec2(textureSize(texture0, 0)) + 0.5;
    ivec2 size = textureSize(texture0,0);
    vec2 info = round(texelFetch(texture0,clamp(ivec2(uv*vec2(size)),ivec2(0),size-1),0).rg*255.0);
    if (info.x == 1.0) return color;
    if (info.x == 2.0) return vec3(0.20,0.27,0.37);
    if (info.x == 3.0 || info.x == 4.0) return vec3(0.16,0.72,0.55);
    if (info.x == 6.0) return vec3(0.25,0.52,0.39);
    if (info.x == 5.0) return vec3(0.52,0.35,0.33);
    if (parcelMode == 7) return vec3(0.35,0.45,0.41);
    return 0.59 + 0.25 * cos(info.y * 2.4 + vec3(0,2,4));
}

@MASONRY@
vec3 development(vec3 n) {
    // Material code, local tone, wall exposure or net fill, depth below top or yard offset.
    int kind = int(round(bands.x));
    bool wall = kind == 4;
    bool proxy = kind >= 6;
    vec3 surface = mix(vec3(0.55,0.53,0.47),vec3(0.72,0.68,0.58),bands.y);
    if (wall) {
        bool stone = bands.y < .64;
        surface = stone ? vec3(.43,.46,.48) : vec3(.67,.65,.60);
        surface *= courses(position,n,stone) * (.78+.22*exp(-bands.w*.85));
        surface *= .74+.26*smoothstep(.045,.07,bands.w);
    } else if (kind == 5) surface = n.y>0.5 ? vec3(0.78,0.76,0.7) : vec3(0.38,0.39,0.41);
    else if (proxy) {
        surface = mix(vec3(0.54,0.59,0.66),vec3(0.86,0.8,0.7),bands.y);
        if (kind <= 7) surface *= vec3(1.0,0.89,0.78);
    } else {
        vec2 p = position.xz / (kind < 2 ? .46 : .88);
        float seam = max(stripe(fract(p.x+.5)-.5,.008,fwidth(p.x)),
                         stripe(fract(p.y+.5)-.5,.008,fwidth(p.y)));
        float x = abs(bands.w);
        vec3 slab = mix(vec3(.64,.64,.62),vec3(.82,.77,.68),bands.y);
        float earth = kind >= 2 && bands.y < .59 ? smoothstep(.62,.65,x) : 0.0;
        surface = mix(slab*(1.0-.21*seam),surface*vec3(.78,.74,.66),earth);
        if (bands.y > .45) {
            // Business lots drain along one service edge. Houses drain beside the entrance.
            float slot = kind < 2 ? stripe(bands.w-.10,.048,fwidth(bands.w))
                                  : stripe(bands.w-.54,.029,fwidth(bands.w));
            surface *= 1.0-slot*(.67-.29*stripe(fract((p.x+p.y)*13)-.5,.13,fwidth((p.x+p.y)*13)));
        }
    }
    vec3 lit = proxy ? litSurface(surface,n,position,eye,.84,.66,.88)
                     : concreteLight(surface,n,position,eye,wall ? .48 : .71,.88);
    if (roadMode == 42 && parcelMode == 0 && mode == 0 && n.y > 0.9)
        lit *= texture(texture0, position.xz / vec2(textureSize(texture0, 0)) + 0.5).a;
    if (roadMode == 42 && planted && mode == 0 && parcelMode == 0 && n.y > .9)
        lit *= 1.0 - .41*shelter();
    vec3 color = air(lit);
    if (proxy) return color;
    if (parcelMode==1) return land(color);
    if (parcelMode==6 && wall) return mix(vec3(0.98,0.85,0.19),vec3(0.92,0.12,0.18),clamp(bands.z/2.0,0.0,1.0));
    if (wall || kind==5) return color;
    if (parcelMode==2) {
        vec3 palette[4]=vec3[4](vec3(0.99,0.62,0.19),vec3(0.9,0.31,0.24),vec3(0.23,0.72,0.93),vec3(0.75,0.56,0.94));
        return palette[kind]*(0.87+0.13*bands.y);
    }
    if (parcelMode==4 || (parcelMode==0 && mode==1))
        return mix(vec3(0.14,0.39,0.79),vec3(1.0,0.82,0.33),position.y/52.0);
    if (parcelMode==5)
        return mix(vec3(0.25,0.29,0.35),bands.z<0.0?vec3(0.1,0.6,1.0):vec3(1.0,0.48,0.1),min(1.0,abs(bands.z)*4.0));
    return color;
}

float approach() {
    vec2 gap = abs(position.x-crossings);
    return 1.0 - smoothstep(1.46,1.54,min(gap.x,gap.y));
}

vec3 quayWalk() {
    vec2 gap = abs(position.x - crossings);
    float edge = min(gap.x, gap.y);
    float drain = stripe(edge - 1.33, .092, fwidth(position.x));
    float bars = stripe(fract(position.z * 11.) - .5, .15, fwidth(position.z) * 11.);
    float joint = stripe(fract(position.z * .65) - .5, .012, fwidth(position.z) * .65);
    return vec3(.72,.68,.59) * (1. - .24 * joint - drain * (.36 + .42 * bars));
}

vec3 quay(vec3 n) {
    vec3 base = bands.rgb;
    if (bands.w>2.5) {
        float seam = stripe(mod(position.x,3.0)-1.5,0.024,fwidth(position.x));
        base *= 0.62+0.38*smoothstep(0.16,1.12,position.y);
        base *= 1.0-0.18*seam;
        if(position.y>1.91) base = vec3(0.74,0.71,0.65);
    } else if (bands.w>0.5) {
        float seam = stripe(mod(position.x,2.0)-1.0,0.015,fwidth(position.x));
        float row = stripe(mod(position.z,1.2)-0.6,0.01,fwidth(position.z));
        if (bands.w<1.5) base = mix(base,quayWalk(),approach());
        else base *= 1.0-0.15*max(seam,row);
    }
    return air(litSurface(base,n,position,eye,.80,.83,.66));
}

float patchValue(vec2 p) {
    vec3 t = fract(p.xyx * vec3(0.1031,0.11369,0.13787));
    t += dot(t,t.yzx+19.19);
    return fract((t.x+t.y)*t.z);
}

float variation(vec2 p) {
    vec2 i = floor(p);
    vec2 t = fract(p);
    t = t*t*(3.0-2.0*t);
    return mix(mix(patchValue(i),patchValue(i+vec2(1,0)),t.x),
               mix(patchValue(i+vec2(0,1)),patchValue(i+1.0),t.x),t.y);
}

vec3 hillside(vec3 n) {
    vec2 p = position.xz;
    float footprint = length(fwidth(p));
    float fold = variation(p*0.032);
    vec2 axis = vec2(p.x*0.8+p.y*0.6,p.y*0.8-p.x*0.6);
    float mottling = mix(0.5,variation(axis*0.22),1.0-smoothstep(3.0,12.0,footprint));
    float grain = mix(0.5,variation(p*0.67),1.0-smoothstep(0.9,3.8,footprint));
    float rough = 0.53*fold + 0.32*mottling + 0.15*grain;
    float woods = smoothstep(0.0,150.0,length(p)-160.0+45.0*fold);
    vec3 meadow = mix(vec3(.16,.35,.25),vec3(.46,.61,.29),rough);
    vec3 slope = mix(vec3(0.065,0.22,0.18),vec3(0.34,0.53,0.19),rough);
    vec3 base = mix(meadow,slope,woods);
    float rocky = max(1.0-smoothstep(1.2,5.4,position.y),1.0-smoothstep(0.54,0.8,n.y));
    base = mix(base,vec3(0.48,0.48,0.4),rocky);
    if(p.y < -558.0 && position.y > 2.8 && position.y < 3.6 && n.y>0.99)
        base = vec3(0.61,0.60,0.54);
    if (planted && roadMode == -3) {
        float canopy = variation(axis*.36+vec2(fold,mottling));
        float light = smoothstep(.2,.8,canopy+.38*(grain-.5));
        base *= 1.0 + woods*(1.0-rocky)*(.48*light-.21)*(1.0-smoothstep(3.,10.,footprint));
    }
    if (planted && roadMode != -3) {
        float shade = shelter();
        float bank = smoothstep(.27,.75,mottling + .48*(grain-.5));
        float tuft = smoothstep(.47,.67,grain + .22*(mottling-.5));
        base = mix(base,vec3(.23,.48,.19),tuft * (.55-.34*woods) * (1.-rocky));
        vec2 turf=axis+vec2(.18,.34)*position.y;
        float grass=texture(grainMap,turf/33.).r-.5;
        float blades=texture(grainMap,turf*vec2(.22,.086)).r-.5;
        float litter=texture(grainMap,turf/3.5).r-.5;
        float soil=smoothstep(.59,.87,grain+.25*grass)*(1.-rocky);
        base=mix(base,vec3(.39,.32,.21),soil*.64);
        base*=mix(vec3(.77,.87,.91),vec3(1.07,1.08,.96),bank)
              +(.34*grass+.62*blades+.56*litter)*(1.-.66*rocky);
        base = mix(base,vec3(.11,.19,.075),shade*.83);
    }
    base*=mix(vec3(1.),pow(max(foliageTint,vec3(.05)),vec3(1./2.2)),(1.-rocky)*.78);
    return air(litSurface(base,n,position,eye,.92,.19,.91));
}

void main() {
    vec3 n = normalize(normal);
    if (roadMode == 43) {
        finalColor = vec4(quay(n),1.0);
        return;
    }
    if (roadMode == 40 || roadMode == 42) {
        vec3 color = development(n);
        finalColor = vec4(color,1.0);
        return;
    }
    if (roadMode >= 20) {
        float seam = smoothstep(0.01, 0.08, deck);
        // The uphill view can hide every tread. Keep the concrete lip visible on the riser.
        float pixel = max(.001,fwidth(deck));
        float lip = smoothstep(.86-pixel,.94+pixel,deck) * (1.0-smoothstep(.22,.75,pixel));
        vec3 riser = mix(vec3(.32,.33,.34),vec3(.46,.46,.44),deck) + vec3(.19,.18,.15)*lip;
        vec3 stone = n.y > 0.5 ? mix(vec3(0.44,0.45,0.44), vec3(0.72,0.70,0.64), seam) : riser;
        vec3 lit = concreteLight(stone,n,position,eye,n.y>.5 ? .72 : .42,.82);
        vec3 color = air(lit);
        if (roadMode == 21 || roadMode == 22 || roadMode == 31) color = vec3(0.79,0.60,1.0);
        if (roadMode == 26) color = vec3(0.96,0.16,0.23);
        finalColor = vec4(color,1.0);
        return;
    }
    float height = (position.y - elevations.x) / max(0.001, elevations.y - elevations.x);
    float sun = max(dot(n, normalize(vec3(-0.88, 0.52, -0.37))), 0.0);
    // Skip earth and private paving only where a public surface fully covers both.
    bool covered=roadMode==0 && max(max(bands.x,max(bands.y,bands.z)),max(localInset.x,localInset.y))>.56;
    vec3 color;
    if (mode==0 && covered) color=vec3(0);
    else if (mode == 0) {
        vec3 base = mix(vec3(0.44, 0.54, 0.52), vec3(0.63, 0.68, 0.57), height);
        color = (coastal || planted) ? hillside(n) : air(litSurface(base,n,position,eye,.91,.2,.91));
    } else if (mode == 1) {
        color = mix(vec3(0.12, 0.28, 0.47), vec3(0.33, 0.72, 0.64), smoothstep(0.0, 0.53, height));
        color = mix(color, vec3(1.0, 0.85, 0.56), smoothstep(0.48, 1.0, height));
        color *= 0.84 + 0.30 * sun;
    } else if (mode == 2) {
        float grade = length(n.xz) / n.y;
        color = mix(vec3(0.20, 0.46, 0.55), vec3(0.51, 0.76, 0.54), smoothstep(0.04, 0.06, grade));
        color = mix(color, vec3(0.96, 0.76, 0.41), smoothstep(0.14, 0.16, grade));
        color = mix(color, vec3(0.83, 0.34, 0.28), smoothstep(0.29, 0.31, grade));
    } else {
        color = n * 0.5 + 0.5;
    }
    // Private approaches are part of the ground beneath every public surface.
    if (!covered && parcelMode >= 0 && mode == 0 && roadMode <= 0 && roadMode != -3) {
        float path = texture(texture0,position.xz/vec2(textureSize(texture0,0))+0.5).b;
        float pixel = max(0.018, fwidth(path));
        float pathCover=smoothstep(0.44-pixel,0.44+pixel,path);
        if(pathCover>.0001) {
            vec3 paving=vec3(.57,.56,.52);
            color=mix(color,air(concreteLight(paving,n,position,eye,.8,.76)),pathCover);
        }
    }
    if (mode == 4) {
        float delta = roadMode < 0 ? 0.0 : grading.x;
        vec3 ink = delta < 0.0 ? vec3(0.14, 0.60, 1.0) : vec3(1.0, 0.47, 0.14);
        color = mix(vec3(0.17, 0.21, 0.25) + sun * 0.12, ink, min(1.0, abs(delta)));
    } else if (roadMode >= 0) {
        color = streets(color, sun, n);
    } else if (roadMode == -2) {
        color *= 0.73;
    }
    if (coastal && mode==0 && roadMode<=0) {
        if(position.z < -180.0 && position.z >= -200.0 && approach()>0.)
            color = mix(color,air(litSurface(quayWalk(),n,position,eye,.78,.85,.7)),approach());
        // The coastal road bends around the last sheds to its terminal.
        float run = abs(position.x)-200.0;
        if(roadMode==-3 && run>=0.0 && run<305.0) {
            float turn = smoothstep(188.0,290.0,run);
            float lateral = abs(position.z+172.0-turn*40.0);
            float inset = 8.0 - length(vec2(lateral,max(0.0,run-296.0)));
            float rail = abs(lateral - @TRACK_OFFSET@) - @RAIL_OFFSET@;
            float pixel = max(0.01,fwidth(lateral));
            vec3 pavement = mix(vec3(0.59,0.61,0.61),vec3(0.29,0.33,0.37),
                                smoothstep(2.0-pixel*0.5,2.0+pixel*0.5,inset));
            vec3 ivory = vec3(0.91,0.89,0.79);
            pavement = mix(pavement,ivory,stripe(inset-2.18,0.055,pixel));
            if(run<292.0) pavement = mix(pavement,ivory,stripe(lateral-2.92,0.066,pixel));
            if(lateral<2.9 && run<292.0) {
                pavement = vec3(0.46,0.49,0.50);
                pavement = mix(pavement,vec3(0.14,0.18,0.22),stripe(rail,0.094,pixel));
                pavement = mix(pavement,vec3(0.76,0.79,0.80),stripe(rail,0.039,pixel));
            }
            vec3 lit = litSurface(pavement,n,position,eye,.74,1.,.80);
            color = mix(color,air(lit),smoothstep(-0.55*pixel,0.55*pixel,inset));
        }
    }
    if (roadMode != -3 && (parcelMode == 1 || parcelMode == 7)) color = land(color);
    if (contours) {
        float footprint = fwidth(position.y);
        float lines = max(0.46 * isoline(2.0, 0.65, footprint), 0.83 * isoline(10.0, 1.1, footprint));
        color = mix(color, vec3(0.07, 0.13, 0.19), lines);
    }
    finalColor = vec4(color, 1.0);
}
