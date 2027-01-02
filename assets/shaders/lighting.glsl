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
float nightLight() { return 1.-smoothstep(.17,.53,luminance(skyHorizon)); }

#ifdef URBAN
uniform sampler2D lightGrid;
uniform bool shopfronts;
uniform int tramCount;
uniform vec3 trams[6]; // centre and active lens pair per car

#ifdef TRAM_RECEIVER
// A horizontal slice of the projected box has three pairs of parallel edges.
float castBox(vec3 p,vec2 slope,vec2 size,float bottom,float top) {
    if(p.y>=top) return 0.;
    float low=max(0.,bottom-p.y),high=top-p.y;
    vec2 shift=.5*(high-low)*slope;
    vec2 q=p.xz+.5*(high+low)*slope;
    vec2 edges=abs(q)-size-abs(shift);
    vec2 side=vec2(-slope.y,slope.x)/max(.001,length(slope));
    float diagonal=abs(dot(q,side))-dot(size,abs(side));
    float d=max(edges.x,edges.y);
    if(dot(slope,slope)>.000001) d=max(d,diagonal);
    return 1.-smoothstep(-.075,.075,d);
}

float tramVisibility(vec3 p) {
    float cover=0.;
    for(int i=0;i<tramCount;i++) {
        vec3 delta=p-trams[3*i];
        if(delta.y<-.4 || delta.y>3.5 || dot(delta,delta)>4900.) continue;
        vec2 axis=normalize(trams[3*i+1].xz-trams[3*i+2].xz);
        mat2 local=mat2(-axis.y,axis.x,axis);
        delta.xz=local*delta.xz;
        vec2 slope=local*sunDirection.xz/sunDirection.y;
        float body=castBox(delta,slope,vec2(5.18,1.11),.60,3.38);
        for(int end=-1;end<=1;end+=2)
            body=max(body,castBox(delta-vec3(float(end)*2.82,0,0),slope,vec2(.66,.83),.025,.65));
        cover=max(cover,body);
    }
    return 1.-cover*smoothstep(.055,.15,sunDirection.y);
}
#endif

// A rough horizontal reflector sees an elongated lobe in the source direction.
float streak(vec3 d,vec3 ray,float width,float spread) {
    float along=dot(d.xz,ray.xz);
    float lateral=abs(dot(d.xz,vec2(ray.z,-ray.x)));
    float across=max(0.,lateral-width)/(spread*(.64+.115*max(0.,along)));
    float rise=(d.y-ray.y*along)/(.48+.19*abs(along)+.26*max(0.,d.y));
    float radius=1.+across*across+rise*rise;
    return smoothstep(-.1,.9,along)*smoothstep(0.,.45,d.y)/(radius*radius);
}

vec3 streetLight(vec3 p,vec3 n,vec3 diffuse,vec3 eye,float wet,float rough) {
    vec3 sum=vec3(0),glint=vec3(0);
    float film=smoothstep(.04,.65,wet)*smoothstep(.76,.98,n.y);
    vec3 ray=(p-eye)/max(.01,length(p.xz-eye.xz));
    ray.y=-ray.y;
    float spread=.17+.38*rough;
    if(film>0.) {
        float grain=texture(grainMap,p.xz/7.).r-.5;
        float wear=texture(grainMap,p.xz/23.).r-.5;
        film*=(.92+.48*grain+.23*wear)*(.45+.93/(1.+ray.y*ray.y*6.));
        ray.y+=.028*grain;
        n=normalize(n+vec3(grain,0.,wear)*.042);
    }
    // Cross-fade neighbouring selections only within half a metre of a cell edge.
    int side=textureSize(lightGrid,0).y;
    vec2 grid=p.xz*.25+float(side/2);
    ivec2 first=ivec2(floor(grid-.125)),last=ivec2(floor(grid+.125));
    if(shopfronts) for(int z=first.y;z<=last.y;z++) for(int x=first.x;x<=last.x;x++) {
        ivec2 cell=ivec2(x,z);
        if(min(x,z)<0 || max(x,z)>=side) continue;
        vec2 fade=1.-smoothstep(.375,.625,abs(grid-vec2(cell)-.5));
        float weight=fade.x*fade.y;
        for(int i=0;i<4;i++) {
            ivec2 uv=ivec2(cell.x*8+2*i,cell.y);
            vec4 source=texelFetch(lightGrid,uv,0);
            vec3 d=source.xyz-p;
            float r2=dot(d,d);
            if(source.w==0. || r2>121.) continue;
            vec4 shape=texelFetch(lightGrid,uv+ivec2(1,0),0);
            bool pole=shape.w>.9;
            float front=-dot(d.xz,shape.xy);
            float facing=pole ? smoothstep(.5,3.,d.y) : smoothstep(-.16,.22,front);
            if(!pole) facing*=1.-smoothstep(shape.z+1.,shape.z+3.6,max(0.,length(d.xz)-.87*front));
            vec3 lamp=weight*mix(vec3(1.,.405,.103),vec3(.76,.81,1.),shape.w);
            if(film>0.) {
                float extent=shape.z*abs(dot(ray.xz,shape.xy));
                float reach=1.-smoothstep(26.,121.,r2);
                glint+=lamp*facing*reach*streak(d,ray,.64*extent,spread)*1.13;
            }
            vec2 across=vec2(shape.y,-shape.x);
            d.xz+=shape.xy*.53-across*clamp(dot(across,d.xz),-shape.z,shape.z);
            float ndl=max(0.,dot(n,d))*inversesqrt(.15+dot(d,d));
            float falloff=(1.-smoothstep(pole?30.:7.,pole?121.:54.,r2))/(2.+r2);
            sum+=lamp*source.w*facing*falloff*ndl;
        }
    }
    for(int i=0;i<tramCount;i++) {
        vec3 a=trams[3*i+1],b=trams[3*i+2];
        vec3 center=.5*(a+b);
        vec2 axis=normalize(center.xz-trams[3*i].xz);
        vec3 delta=p-center;
        float ahead=dot(delta.xz,axis);
        if(ahead<=0. || dot(delta,delta)>400.) continue;
        vec3 beam=normalize(vec3(axis.x,-.18,axis.y));
        vec3 v=normalize(eye-p);
        float nv=max(.01,dot(n,v));
        for(int j=0;j<2;j++) {
            vec3 d=(j==0?a:b)-p;
            float r2=max(.001,dot(d,d));
            vec3 l=d*inversesqrt(r2);
            float nl=dot(n,l);
            float cone=smoothstep(.52,.92,dot(-l,beam));
            if(nl<=0. || cone==0.) continue;
            float power=cone*(1.-smoothstep(100.,324.,r2))*23./(3.+r2);
            sum+=vec3(1.,.73,.39)*power*nl;
            if(film<=0.) continue;
            // GGX water film over aggregate. The finite lens sets a roughness floor.
            vec3 h=normalize(l+v);
            float nh=clamp(dot(n,h),0.,1.);
            float alpha=mix(.105,.035,smoothstep(.05,.7,wet))*(.73+.36*rough);
            float a2=alpha*alpha+.0025/r2;
            float q=1.+(a2-1.)*nh*nh;
            float distribution=a2/(3.141593*q*q);
            float fresnel=.021+.979*pow(1.-clamp(dot(h,v),0.,1.),5.);
            float visibility=.5/(nl*sqrt(a2+(1.-a2)*nv*nv)+nv*sqrt(a2+(1.-a2)*nl*nl));
            glint+=vec3(1.,.66,.29)*(.32*power*nl*distribution*visibility*fresnel);
        }
    }
    return sum*diffuse+glint*film;
}
#endif

vec3 litSurface(vec3 base,vec3 normal,vec3 p,vec3 eye,float roughness,float wetResponse,float snowResponse,vec3 bump) {
    vec4 weather=localClimate(p.xz);
    float wet=clamp(weather.z*wetResponse,0.,1.);
#ifdef URBAN
    if(wet>0. && normal.y>.62) {
        float puddle=texture(grainMap,p.xz/27.).r;
        wet=clamp(wet*(.88+.24*puddle),0.,1.);
    }
#endif
    float snow=weather.w*snowResponse*smoothstep(.48,.92,normal.y);
    // Keep fine aggregate in the diffuse light, but let the film bridge the pores.
    float film=smoothstep(.02,.56,wet)*smoothstep(.97,.998,normal.y);
    vec3 n=normalize(normal+bump*(1.-.94*film)*(1.-snow));
    // Wet surfaces darken and gain selective, glossy reflections rather than
    // reflecting the entire world as mirrored objects.
    vec3 diffuse=linearRGB(base)*mix(1.,.48,wet);
    diffuse=mix(diffuse,linearRGB(vec3(.86,.89,.92)),snow*.88);
    float ns=max(dot(n,sunDirection),0.);
    vec3 incident=vec3(0);
    if(ns>0.) {
        float visibility=solarVisibility(p,normal);
#ifdef TRAM_RECEIVER
        if(shadowsEnabled && sunDirection.y>.055)
            visibility=min(visibility,tramVisibility(p));
#endif
        incident=sunlight*mix(visibility,1.,smoothstep(.62,1.,weather.x)*.74)*cloudAttenuation(weather.x);
    }
    float sky=.64+.36*n.y;
    vec3 bounced=ambientLight*sky*(.91+.14*n.x-.08*n.z);
    bounced+=vec3(1.,.61,.34)*(1.-n.y)*(.046*sunlight.g+.006);
    vec3 result=diffuse*(bounced+incident*ns);
#ifdef URBAN
    float night=nightLight();
    if(night>0. && (shopfronts || tramCount>0) && distance(eye,p)<110.)
        result+=streetLight(p,n,diffuse,eye,wet*(1.-snow),roughness)*night*(1.-smoothstep(76.,110.,distance(eye,p)));
#endif
    if(wet>0. || roughness<.41) {
        vec3 v=normalize(eye-p);
        vec3 h=normalize(v+sunDirection);
        float rough=mix(roughness,max(.13,roughness*.29),wet);
        float power=mix(88.,6.,rough);
        float gloss=pow(max(dot(n,h),0.),power);
        float fres=.04+(.105+.12*wet)*pow(1.-max(dot(n,v),0.),4.);
        vec3 reflected=linearRGB(skyColor(reflect(-v,n)));
        float polish=1.-smoothstep(.14,.41,roughness);
        float sheen=max(smoothstep(0.,.08,wet),polish);
        result+=reflected*fres*(.07*sheen+.69*wet+.74*polish)*(1.-snow);
        result+=incident*gloss*(1.-snow)*(.025*sheen+.15*wet+.37*polish);
    }
    return result;
}

vec3 litSurface(vec3 base,vec3 n,vec3 p,vec3 eye,float roughness,float wetResponse,float snowResponse) {
    return litSurface(base,n,p,eye,roughness,wetResponse,snowResponse,vec3(0));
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
