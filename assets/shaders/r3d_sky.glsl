uniform vec3 uZenith;
uniform vec3 uHorizon;
uniform vec3 uSun;
uniform vec3 uLight;
uniform float uSeconds;
uniform float uCloud;
float hashSky(vec2 p) {
    vec3 t=fract(p.xyx*vec3(.1031,.11369,.13787));
    t+=dot(t,t.yzx+19.19);
    return fract((t.x+t.y)*t.z);
}
float mist(vec2 p) {
    vec2 i=floor(p),f=smoothstep(0.,1.,fract(p));
    return mix(mix(hashSky(i),hashSky(i+vec2(1,0)),f.x),mix(hashSky(i+vec2(0,1)),hashSky(i+1.),f.x),f.y);
}
void fragment() {
    vec3 d=normalize(EYEDIR);
    vec3 rgb=mix(uHorizon,uZenith,pow(max(d.y,0.),.48));
    float s=max(0.,dot(uSun,d));
    vec2 uv=d.xz*(2./(.24+max(d.y,0.)))+vec2(.002,.0008)*uSeconds;
    float n=.55*mist(uv)+.29*mist(uv*2.08+3.)+.16*mist(uv*4.3);
    float edge=.75-.49*pow(uCloud,.78);
    float cover=smoothstep(edge-.04,edge+.07,n)*smoothstep(.04,.32,d.y);
    vec3 clouds=mix(uHorizon*.64,uHorizon*1.22,n)+uLight*.08;
    rgb=mix(rgb,clouds,cover*.88);
    if (d.y<0.) rgb*=mix(.9,.38,min(1.,-d.y*6.));
    COLOR=pow(rgb,vec3(2.2))+uLight*(.12*pow(s,65.)+5.*smoothstep(.99991,.99998,s))*(1.-.8*cover);
}
