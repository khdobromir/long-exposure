#version 330 core
in vec3 position;
in vec3 normal;
in vec4 finishColor;
uniform vec3 eye;
uniform bool coastal;
uniform int activeEnd, overlayMode;
uniform float lensWeight;
out vec4 finalColor;
#define URBAN
uniform sampler2D grainMap;
@LIGHTING@

void main() {
    if(overlayMode!=0) {
        vec3 base=finishColor.rgb;
        vec3 light=overlayMode==1 ? linearRGB(base) : litSurface(base,vec3(0,1,0),position,eye,.79,.07,0.);
        finalColor=vec4(atmospheric(light,position,eye,coastal),finishColor.a);
        return;
    }
    int finish=int(round(finishColor.a*255.));
    float night=nightLight();
    if(finish==40 || finish==60) {
        bool head=(finish==40 && activeEnd>0)||(finish==60 && activeEnd<0);
        vec3 bulb=head ? vec3(1.,.61,.21) : vec3(1.,.028,.008);
        vec3 light=bulb*(head ? 2.+28.*night : .82+6.*night);
        float weight=lensWeight==0. ? 1. : max(lensWeight,0.);
        finalColor=vec4(atmospheric(light,position,eye,coastal)*weight,1.);
        return;
    }
    vec3 n=normalize(normal);
    vec3 base=finishColor.rgb;
    vec3 value=litSurface(base,n,position,eye,.60,.54,.04);
    if(finish==195) {
        // Thick vehicle glass: a subdued cabin, the sky at grazes, actual
        // light in the window after dark. Never a texture of another street.
        vec3 v=normalize(eye-position);
        float fres=.15+.68*pow(1.-clamp(dot(n,v),0.,1.),3.);
        vec3 reflected=skyColor(reflect(-v,n));
        value=mix(value,linearRGB(mix(reflected,base,.25)),fres);
        value=mix(value,vec3(1.08,.46,.12)*(.65+.25*fres),night*.80);
    } else if(finish==145 || finish==173) {
        value=mix(value,linearRGB(base)*2.,.35+.65*night);
    }
    finalColor=vec4(atmospheric(value,position,eye,coastal),1.);
}
