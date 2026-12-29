#version 330 core

in vec3 position;
in vec3 normal; // shallow fraction, signed distance to the quay, shelf
uniform vec3 eye;
uniform float seconds;
out vec4 finalColor;
@LIGHTING@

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
    slope *= (0.65+climateVisual.w*1.35)*(0.94+0.94*gust+0.52*breeze);
    vec3 n = normalize(vec3(slope.x,1.0,slope.y));
    vec3 r = reflect(-v,n);
    float fresnel = 0.10 + 0.84 * pow(1.0-clamp(dot(n,v),0.0,1.0),4.0);
    float shelf = clamp(normal.x + 0.045*swell + 0.04*drift,0.0,1.0);
    vec3 sea = mix(vec3(0.035,0.26,0.39),vec3(0.055,0.43,0.43),shelf);
    float day=clamp(luminance(skyHorizon)*1.30,.065,1.);
    sea*=.34+.66*day;
    sea*=mix(vec3(.82,.93,1.),vec3(.93,1.02,.98),shelf);
    vec3 reflection=skyColor(r);
    // Broad reflection of the channel horizon, with woodland absorption and
    // localized sun glitter. The wave normal, not a screen overlay, steers both.
    reflection=mix(reflection,vec3(.07,.20,.27)*day,normal.z*(1.-smoothstep(.015,.25,r.y))*.72);
    float cloud=localClimate(p+r.xz*360.).x;
    float veil=smoothstep(.38,.72,weatherNoise(p*.003+r.xz*19.+cloudSeconds*.0025))*cloud;
    reflection=mix(reflection,mix(fogColor*.58,skyHorizon*.92,.66),veil*.56);
    vec3 color=mix(sea,reflection,fresnel);
    color+=vec3(.042,.077,.081)*(gust+breeze*.95)*(1.-smoothstep(1.2,8.,pixel))*day;
    vec3 spark=displayRGB(sunlight*.45);
    float sun=max(dot(r,sunDirection),0.);
    float glitter=(.18*pow(sun,mix(105.,48.,climateVisual.w))+.91*pow(sun,230.));
    color+=spark*glitter*solarVisibility(position,vec3(0,1,0))*cloudLight(p);
    color+=vec3(.19,.28,.31)*dot(slope,vec2(.48,.77))*day;
    color*=mix(.48,1.,smoothstep(0.,2.4,normal.y+.12*drift));
    finalColor=vec4(atmospheric(color,position,eye,true),1.);
}
