// Palette colours are encoded. Irradiance, fog mixing and emission are linear.
uniform vec3 sunDirection, sunlight, ambientLight, skyZenith, skyHorizon, fogColor, foliageTint;
uniform vec4 climateVisual; // cloud, surface wetness, snow cover, wind
uniform float fogDensity, cloudSeconds, sceneExposure;
uniform bool regionalEnabled, shadowsEnabled;
uniform sampler2D weatherMap; // cloud, fog, wetness, snow cover
uniform mat4 worldToShadow;
uniform sampler2D shadowMap;

float luminance(vec3 c) { return dot(c,vec3(.2126,.7152,.0722)); }
uniform bool linearOutput;
vec3 outputLight(vec3 light) {
    light=max(light*sceneExposure,vec3(0));
    return linearOutput ? light : displayRGB(light);
}
vec3 linearRGB(vec3 c) { return pow(max(c,vec3(0)),vec3(2.2)); }

vec4 localClimate(vec2 p) {
    if(!regionalEnabled) return vec4(climateVisual.x,0.,climateVisual.y,climateVisual.z);
    // Texel centres, including the endpoints at -500 m and +500 m.
    vec2 size=vec2(textureSize(weatherMap,0));
    return texture(weatherMap,vec2(.5)+(p/1000.)*((size-1.)/size));
}

float cloudAttenuation(float cloud) {
    if(!regionalEnabled) return 1.;
    // Solar input was already attenuated by local clouds on the CPU.
    return clamp((1.-.80*cloud*cloud)/(1.-.80*climateVisual.x*climateVisual.x),.34,2.4);
}
float cloudLight(vec2 p) { return cloudAttenuation(localClimate(p).x); }
float solarVisibility(vec3 p,vec3 n) {
    if(!shadowsEnabled) return 1.;
    vec4 clip=worldToShadow*vec4(p+n*.085,1.);
    vec3 q=clip.xyz/clip.w*.5+.5;
    if(any(lessThanEqual(q,vec3(.002))) || any(greaterThanEqual(q,vec3(.998))))return 1.;
    float border=smoothstep(.002,.10,min(min(q.x,q.y),min(1.-q.x,1.-q.y)));
    // Two-byte packed depth, point sampled in a four-tap kernel. A tiny slope
    // bias and normal offset control grazing self-shadow without raster acne.
    float bias=.00016+.00028*(1.-max(dot(n,sunDirection),0.));
    float result=0.;
    vec2 texel=1./vec2(textureSize(shadowMap,0));
    for(int y=0;y<2;y++) for(int x=0;x<2;x++) {
        vec2 occ=texture(shadowMap,q.xy+(vec2(x,y)-.5)*texel*1.35).rg;
        result+=step(q.z-bias,dot(occ,vec2(1.,1./255.)));
    }
    return mix(1.,result*.25,border*smoothstep(.055,.15,sunDirection.y));
}
vec3 skyColor(vec3 d) {
    float h=max(d.y,0.);
    float k=1.-exp(-4.4*h);
    vec3 c=mix(skyHorizon,skyZenith,k);
    float clear=(1.-climateVisual.x)*smoothstep(.1,.45,sunDirection.y);
    c+=vec3(-.10,.026,.032)*clear*4.*k*(1.-k);
    float s=max(dot(d,sunDirection),0.);
    float warm=pow(s,7.)*(.45+.55*exp(-max(0.,sunDirection.y)*2.8));
    c+=sqrt(sunlight*.025)*warm*vec3(1.,.72,.44);
    c=mix(skyHorizon,c,smoothstep(-.13,.01,d.y));
    return clamp(c,0.,1.);
}

vec3 atmospheric(vec3 color,vec3 p,vec3 eye,bool coast) {
    vec3 delta=p-eye;
    float d=length(delta);
    float hazeDensity=coast?fogDensity:max(.00085,fogDensity*2.7);
    // Horizontal channel fog is thicker below the hillside; don't fog all roofs
    // equally simply because they're viewed from the aerial camera.
    float low=exp(-max((p.y+eye.y)*.5,0.)*.0065);
    float localFog=regionalEnabled?mix(1.,.75+2.6*localClimate((p.xz+eye.xz)*.5).y,.68):1.;
    float a=1.-exp(-d*hazeDensity*(.74+.34*low)*localFog);
    vec3 farAir=fogColor;
    // Nearby geometry has exactly the fog colour (the distant sky weight
    // is zero); avoid evaluating directional scattering for those pixels.
    if(d>600.) farAir=mix(farAir,skyColor(normalize(delta+vec3(0,.01,0))),smoothstep(600.,6200.,d));
    if(coast)a=mix(a,1.,smoothstep(5000.,7800.,d));
    return outputLight(mix(color,linearRGB(farAir),a));
}
vec3 litSurface(vec3 base,vec3 n,vec3 p,vec3 eye,float roughness,float wetResponse,float snowResponse) {
    vec4 weather=localClimate(p.xz);
    float wet=weather.z*wetResponse;
    float snow=weather.w*snowResponse*smoothstep(.48,.92,n.y);
    // Wet surfaces darken and gain selective, glossy reflections rather than
    // reflecting the entire world as mirrored objects.
    vec3 diffuse=linearRGB(base)*mix(1.,.48,wet);
    diffuse=mix(diffuse,linearRGB(vec3(.86,.89,.92)),snow*.88);
    float ns=max(dot(n,sunDirection),0.);
    vec3 incident=vec3(0);
    if(ns>0.) incident=sunlight*mix(solarVisibility(p,n),1.,smoothstep(.62,1.,weather.x)*.74)
                                *cloudAttenuation(weather.x);
    float sky=.64+.36*n.y;
    vec3 bounced=ambientLight*sky*(.91+.14*n.x-.08*n.z);
    bounced+=vec3(1.,.61,.34)*(1.-n.y)*(.046*sunlight.g+.006);
    vec3 result=diffuse*(bounced+incident*ns);
    if(wet>.015 || roughness<.40) {
        vec3 v=normalize(eye-p);
        vec3 h=normalize(v+sunDirection);
        float rough=mix(roughness,max(.13,roughness*.29),wet);
        float power=mix(88.,6.,rough);
        float gloss=pow(max(dot(n,h),0.),power);
        float fres=.04+(.105+.12*wet)*pow(1.-max(dot(n,v),0.),4.);
        vec3 reflected=linearRGB(skyColor(reflect(-v,n)));
        float polish=1.-smoothstep(.14,.41,roughness);
        result+=reflected*fres*(.07+.69*wet+.74*polish)*(1.-snow);
        result+=incident*gloss*(1.-snow)*(.025+.15*wet+.37*polish);
    }
    return result;
}

float hashWeather(vec2 p) {
    vec3 t=fract(vec3(p.xyx)*vec3(.1031,.11369,.13787));
    t+=dot(t,t.yzx+19.19);
    return fract((t.x+t.y)*t.z);
}
float weatherNoise(vec2 p) {
    vec2 i=floor(p), t=fract(p);
    t=t*t*(3.-2.*t);
    return mix(mix(hashWeather(i),hashWeather(i+vec2(1,0)),t.x),
               mix(hashWeather(i+vec2(0,1)),hashWeather(i+vec2(1)),t.x),t.y);
}
