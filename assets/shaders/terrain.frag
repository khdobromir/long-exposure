#version 330 core

in vec3 position;
in vec3 localInset;
in float pathOffset;
in float deck;
in vec3 normal;
uniform vec3 eye;
uniform vec2 elevations;
uniform int mode;
uniform bool contours;
out vec4 finalColor;

in vec4 bands;   // Inset from each corridor edge, absolute profile grade
in vec2 paint;   // Collector lateral offset and station in metres
in vec2 grading; // Signed earthwork and distance from a collector endpoint
uniform int roadMode;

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

vec3 streets(vec3 ground, float sun) {
    float primary = joinStreets(bands.xyz);
    // Interpolate across the centre before taking the absolute value on narrow paths.
    // Keep the radial cap at both ends, with room for the narrow edge trim.
    float path = min(localInset.z + 0.12, 1.0 - abs(pathOffset));
    float street = max(localInset.x, localInset.y);
    float minor = max(street, path);
    float inset = max(primary, minor);
    // Terminate concrete at the lip of the receiving street, even on an oblique approach.
    float foot = smoothstep(-0.08, 0.08, path - street) * (1.0 - smoothstep(0.0, 0.22, street));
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

    float residential = 1.0 - smoothstep(-1.0, 1.5, max(bands.x, bands.y));
    vec3 asphalt = mix(vec3(0.29, 0.33, 0.37), vec3(0.34, 0.37, 0.39), residential);
    vec3 slab = vec3(0.65, 0.67, 0.66);
    vec3 ivory = vec3(0.91, 0.89, 0.79);
    vec3 drain = vec3(0.22, 0.27, 0.30);
    float edge = joinStreets(bands.xyz - vec3(2.0, 0.56, 0.30));
    float blur = clamp(fwidth(edge), 0.001, 1.0);
    float shoulder = 1.0 - smoothstep(-0.5 * blur, 0.5 * blur, edge);
    float joint = stripe(mod(position.x, 2.0) - 1.0, 0.01, fwidth(position.x));
    vec3 paving = slab - vec3(tram ? joint * 0.12 : 0.0);
    vec3 surface = mix(asphalt, paving, shoulder * 0.84);
    surface = mix(surface, drain, stripe(edge + 0.06, 0.045, blur));
    surface = mix(surface, ivory, stripe(edge - 0.18, 0.055 - 0.016 * residential, blur)
                                   * (1.0 - 0.3 * residential));
    float lane = stripe(paint.x, 0.065, fwidth(paint.x));
    float dash = stripe(mod(paint.y, 8.0) - 4.0, 1.65, fwidth(paint.y));
    if (collector && !tram && grading.y > 6.0 && bands.x < -1.0)
        surface = mix(surface, ivory, lane * dash * 0.85);
    if (tram) {
        float lateral = 8.0 - bands.x;
        float rail = abs(lateral - 1.62) - 0.72;
        surface = mix(surface, vec3(0.46, 0.49, 0.50), 1.0 - smoothstep(2.83, 2.91, lateral));
        surface = mix(surface, ivory, stripe(lateral - 2.92, 0.066, pixel));
        surface = mix(surface, vec3(0.14, 0.18, 0.22), stripe(rail, 0.094, pixel));
        surface = mix(surface, vec3(0.76, 0.79, 0.80), stripe(rail, 0.039, pixel));
    }
    float lip = smoothstep(0.04, 0.15, minor);
    vec3 local = mix(vec3(0.59, 0.59, 0.54), vec3(0.32, 0.34, 0.35), lip);
    if (laneStreet) local = mix(vec3(0.27, 0.29, 0.30), vec3(0.42, 0.41, 0.39), lip);
    local = mix(local, mix(vec3(0.43, 0.44, 0.42), vec3(0.71, 0.69, 0.62), lip), foot);
    float entrance = smoothstep(-0.15, 0.15, minor) * (1.0 - smoothstep(0.0, 0.85, primary));
    if (minor > primary && primary < 0.0) surface = local;
    else if (!tram || primary < 1.8) surface = mix(surface, local, entrance);
    vec3 lit = surface * (vec3(0.57, 0.62, 0.69) + sun * vec3(0.68, 0.59, 0.48));
    float haze = 1.0 - exp(-0.0025 * distance(eye.xz, position.xz));
    return mix(ground, mix(lit, vec3(0.81, 0.86, 0.89), haze), cover);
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

vec3 development(vec3 n) {
    // Material code, local tone, wall exposure or net fill, distance below top.
    int kind = int(round(bands.x));
    bool wall = kind == 4;
    bool proxy = kind >= 6;
    float sun = max(dot(n,normalize(vec3(-0.88,0.82,-0.37))),0.0);
    vec3 surface = mix(vec3(0.55,0.53,0.47),vec3(0.72,0.68,0.58),bands.y);
    if (wall) {
        surface = mix(vec3(0.38,0.41,0.42),vec3(0.56,0.56,0.53),exp(-bands.w*0.6));
    } else if (kind == 5) surface = n.y>0.5 ? vec3(0.78,0.76,0.7) : vec3(0.38,0.39,0.41);
    else if (proxy) {
        surface = mix(vec3(0.54,0.59,0.66),vec3(0.86,0.8,0.7),bands.y);
        if (kind <= 7) surface *= vec3(1.0,0.89,0.78);
    }
    vec3 lit = surface * (vec3(0.54,0.61,0.7) + sun * vec3(0.62,0.51,0.39));
    float haze = 1.0-exp(-0.0025*distance(eye.xz,position.xz));
    vec3 color = mix(lit,vec3(0.81,0.86,0.89),haze);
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

void main() {
    vec3 n = normalize(normal);
    if (roadMode == 41) {
        float sun = max(dot(n, normalize(vec3(-0.88, 0.82, -0.37))), 0.0);
        float shade = bands.w < -0.5 ? 1.0 : 0.74 + 0.26 * smoothstep(0.0, 0.48, bands.w);
        vec3 ambient = vec3(0.48, 0.55, 0.66) + n.y * 0.14 + n.z * 0.054;
        vec3 lit = bands.rgb * (ambient + sun * vec3(0.73, 0.62, 0.48)) * shade;
        float haze = 1.0 - exp(-0.0025 * distance(eye.xz, position.xz));
        finalColor = vec4(mix(lit, vec3(0.81, 0.86, 0.89), haze), 1.0);
        return;
    }
    if (roadMode == 40 || roadMode == 42) {
        vec3 color = development(n);
        if (roadMode == 42 && parcelMode == 0 && mode == 0 && n.y > 0.9)
            color *= texture(texture0, position.xz / vec2(textureSize(texture0, 0)) + 0.5).a;
        finalColor = vec4(color,1.0);
        return;
    }
    if (roadMode >= 20) {
        float seam = smoothstep(0.01, 0.08, deck);
        vec3 stone = n.y > 0.5 ? mix(vec3(0.44,0.45,0.44), vec3(0.72,0.70,0.64), seam)
                              : vec3(0.38,0.39,0.39);
        float diffuse = max(dot(n, normalize(vec3(-0.88,0.82,-0.37))),0.0);
        float haze = 1.0 - exp(-0.0025 * distance(eye.xz,position.xz));
        vec3 lit = stone * (vec3(0.56,0.61,0.68) + diffuse * vec3(0.56,0.47,0.38));
        vec3 color = mix(lit, vec3(0.81,0.86,0.89), haze);
        if (roadMode == 21 || roadMode == 22 || roadMode == 31) color = vec3(0.79,0.60,1.0);
        if (roadMode == 26) color = vec3(0.96,0.16,0.23);
        finalColor = vec4(color,1.0);
        return;
    }
    float height = (position.y - elevations.x) / max(0.001, elevations.y - elevations.x);
    float sun = max(dot(n, normalize(vec3(-0.88, 0.52, -0.37))), 0.0);
    vec3 color;
    if (mode == 0) {
        vec3 base = mix(vec3(0.44, 0.54, 0.52), vec3(0.63, 0.68, 0.57), height);
        vec3 light = vec3(0.34, 0.43, 0.54) + sun * vec3(1.10, 0.99, 0.84);
        float haze = 1.0 - exp(-0.0025 * distance(eye.xz, position.xz));
        color = mix(base * light, vec3(0.81, 0.86, 0.89), haze);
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
    if (mode == 4) {
        float delta = roadMode < 0 ? 0.0 : grading.x;
        vec3 ink = delta < 0.0 ? vec3(0.14, 0.60, 1.0) : vec3(1.0, 0.47, 0.14);
        color = mix(vec3(0.17, 0.21, 0.25) + sun * 0.12, ink, min(1.0, abs(delta)));
    } else if (roadMode >= 0) {
        color = streets(color, sun);
    } else if (roadMode == -2) {
        color *= 0.73;
    }
    if (parcelMode >= 0 && mode == 0 && roadMode <= 0) {
        float path = texture(texture0,position.xz/vec2(textureSize(texture0,0))+0.5).b;
        float pixel = max(0.018, fwidth(path));
        color = mix(color, vec3(0.48,0.47,0.43)+0.17*sun, smoothstep(0.44-pixel,0.44+pixel,path));
    }
    if (parcelMode == 1 || parcelMode == 7) color = land(color);
    if (contours) {
        float footprint = fwidth(position.y);
        float lines = max(0.46 * isoline(2.0, 0.65, footprint), 0.83 * isoline(10.0, 1.1, footprint));
        color = mix(color, vec3(0.07, 0.13, 0.19), lines);
    }
    finalColor = vec4(color, 1.0);
}
