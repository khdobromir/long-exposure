#version 330 core

in vec3 position;
in vec3 normal; // shallow fraction, signed distance to the quay, shelf
uniform vec3 eye;
uniform float seconds;
out vec4 finalColor;

// Reduce unresolved wave slopes before evaluating the reflection. Integer
// phase speeds in a 128 second cycle make the time wrap continuous.
vec2 wave(vec2 k, float amplitude, float speed, float time, float bend) {
    float a = dot(position.xz,k) + speed*time + bend;
    return normalize(k) * amplitude * cos(a) * (1.0-smoothstep(0.65,3.0,fwidth(a)));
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

void main() {
    float time = seconds * (6.28318530718/128.0);
    vec3 v = normalize(eye-position);
    float d = distance(position,eye);
    vec2 p = position.xz;
    float pixel = length(fwidth(p));
    float swell = (2.0*variation(p*0.31 + vec2(cos(time*7.0),sin(time*7.0)))-1.0)
                  * (1.0-smoothstep(0.7,2.4,pixel));
    float drift = (2.0*variation(p*1.41 + vec2(sin(time*11.0),cos(time*11.0)))-1.0)
                  * (1.0-smoothstep(0.2,0.6,pixel));
    float gust = variation(p*0.075+vec2(sin(time*4.0),-cos(time*4.0)))-0.5;
    float breeze = variation(p*vec2(0.014,0.027)+0.23*gust)-0.5;
    vec2 slope = wave(vec2(0.34,0.67),0.009,27.0,time,9.0*gust+swell*2.0);
    slope += wave(vec2(1.7,-2.15),0.016,51.0,time,drift+swell*5.0);
    slope += wave(vec2(-1.6,6.9),0.033,-85.0,time,swell*7.0+drift*3.0);
    slope += wave(vec2(7.7,10.8),0.032,114.0,time,drift*6.0-swell*6.0);
    slope += wave(vec2(-4.2,21.4),0.027,-129.0,time,drift*5.0+swell*7.0);
    slope += wave(vec2(-13.1,43.2),0.031,131.0,time,drift*9.0);
    slope *= 0.94+0.94*gust+0.52*breeze;
    vec3 n = normalize(vec3(slope.x,1.0,slope.y));
    vec3 r = reflect(-v,n);
    float fresnel = 0.10 + 0.84 * pow(1.0-clamp(dot(n,v),0.0,1.0),4.0);
    float shelf = clamp(normal.x + 0.045*swell + 0.04*drift,0.0,1.0);
    vec3 sea = mix(vec3(0.045,0.30,0.46), vec3(0.055,0.47,0.49), shelf);
    vec3 reflection = mix(vec3(0.20,0.43,0.54),vec3(0.67,0.82,0.91),smoothstep(0.0,0.26,r.y));
    reflection = mix(reflection,vec3(0.12,0.33,0.36),
                     normal.z*(1.0-smoothstep(0.01,0.24,r.y))*0.84);
    vec3 color = mix(sea,reflection,fresnel);
    color += vec3(0.046,0.082,0.083)*(gust+1.25*breeze)*(1.0-smoothstep(1.2,8.0,pixel));
    color += vec3(0.72,0.86,0.94)*0.22*smoothstep(0.075,0.132,dot(slope,vec2(0.52,0.86)));
    color += vec3(0.4,0.73,0.84) * dot(slope, vec2(0.48,0.77));
    float sun = max(dot(r,normalize(vec3(-0.88,0.82,-0.37))),0.0);
    color += vec3(1.0,0.91,0.72) * (0.25*pow(sun,60.0)+0.55*pow(sun,280.0));
    color *= mix(0.48,1.0,smoothstep(0.0,2.4,normal.y+0.12*drift));
    float haze = 1.0-exp(-d*0.0004);
    finalColor = vec4(mix(color,vec3(0.84,0.905,0.93),mix(haze,1.0,smoothstep(4500.0,7800.0,d))),1.0);
}
