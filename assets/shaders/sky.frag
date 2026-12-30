#version 330 core
in vec3 ray;
uniform vec3 eye;
out vec4 finalColor;
@LIGHTING@

float clouds(vec2 at) {
    // Broad, gently warped cloud masses; extinguish unresolved details before
    // looking toward the horizon. Never divide by the grazing ray angle.
    vec2 warp=vec2(weatherNoise(at*.64+3.1),weatherNoise(at*.53-7.5))-.5;
    at+=warp*.62;
    float footprint=length(fwidth(at));
    float n=.52*weatherNoise(at);
    n+=.27*weatherNoise(at*2.08+vec2(8.7,3.8));
    n+=.14*mix(.5,weatherNoise(at*4.13+vec2(-7,12)),1.-smoothstep(.065,.24,footprint));
    n+=.07*mix(.5,weatherNoise(at*8.15),1.-smoothstep(.027,.12,footprint));
    return n;
}
void main() {
    vec3 d=normalize(ray);
    vec3 color=skyColor(d);
    float s=max(dot(d,sunDirection),0.);
    float sunDisk=smoothstep(.999984,.999991,s);
    float glow=pow(s,1200.)*.26+pow(s,72.)*.065;
    color+=sqrt(sunlight*.42)*glow;
    float disk=sunDisk*smoothstep(-.035,.035,sunDirection.y);
    if(d.y>0.) {
        // Bounded smooth projection onto an angular, slowly drifting deck.
        // The haze takes over before the deck meets the distant islands; there
        // is no hard flat-plane clamp or repeated vertical horizon pattern.
        float elevation=d.y;
        vec2 ground=eye.xz+d.xz*(820./(.25+elevation));
        vec2 gust=vec2(1.,.45)*cloudSeconds*(.0011+.0030*climateVisual.w);
        vec2 uv=ground*.00145+gust;
        float regional=localClimate(eye.xz+d.xz*(450./(.55+elevation))).x;
        // The local observer samples the actual front; overhead should read
        // mostly clear when local cloud is zero, with nearby distant banks.
        float cover=mix(climateVisual.x,regional,.50*(1.-elevation));
        float mass=clouds(uv);
        float overcast=smoothstep(.70,.97,cover);
        float edge=mix(.75,.27,pow(cover,.78));
        float alpha=smoothstep(edge-.032,edge+.043,mass);
        alpha=mix(alpha,.90+.10*mass,overcast);
        // Lighting of the coarse mass plus a directional coarse offset.
        // Do not evaluate the whole octave stack twice per visible sky pixel.
        float coarse=weatherNoise(uv+sunDirection.xz*.24)-weatherNoise(uv);
        float shade=clamp(.24+.54*smoothstep(edge-.09,edge+.17,mass)+.54*coarse,0.,1.);
        float day=clamp(luminance(skyHorizon)*1.15,.045,1.);
        float twilight=clamp(1.-max(0.,sunDirection.y)*4.7,0.,1.);
        float warmth=twilight*pow(max(s,0.),3.8);
        vec3 cloudDark=mix(fogColor*.53,vec3(.39,.48,.62)*day,.39);
        vec3 cloudLit=mix(skyHorizon,vec3(1.,.98,.93)*day,.71);
        cloudLit+=sqrt(sunlight*.070)*(.25+.75*warmth);
        vec3 cloudColor=mix(cloudDark,cloudLit,shade);
        vec3 grayBank=skyHorizon*(.76+.22*mass)+vec3(.018,.021,.027)*day;
        cloudColor=mix(cloudColor,grayBank,overcast*.92);
        float fade=smoothstep(.045,.27,elevation);
        color=mix(color,cloudColor,alpha*fade*.96);
        disk*=1.-alpha*.94;
        float wisp=weatherNoise(vec2(uv.x*1.35+uv.y*.76,uv.y*4.6)+18.);
        float plume=smoothstep(.72,.94,wisp)*(1.-cover)*smoothstep(.30,.90,elevation);
        color=mix(color,cloudLit,plume*.16*(1.-alpha));
        // A broad low cloud bank over the channel, not a row of fine features.
        float bank=smoothstep(.38,.93,regional)*.16*(1.-smoothstep(.04,.19,elevation));
        color=mix(color,fogColor,bank);
    }
    finalColor=vec4(outputLight(linearRGB(color)+sunlight*disk*6.),1.);
}
