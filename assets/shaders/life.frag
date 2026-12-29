#version 330 core
in vec3 position;
in vec3 normal;
in vec4 finishColor;
uniform vec3 eye;
uniform bool coastal;
uniform int activeEnd, overlayMode;
out vec4 finalColor;
@LIGHTING@

void main() {
    if(overlayMode!=0) {
        vec3 base=finishColor.rgb;
        vec3 light=overlayMode==1 ? base : litSurface(base,vec3(0,1,0),position,eye,.79,.07,0.);
        finalColor=vec4(atmospheric(light,position,eye,coastal),finishColor.a);
        return;
    }
    vec3 n=normalize(normal);
    float night=1.0-smoothstep(.15,.55,luminance(skyHorizon));
    int finish=int(round(finishColor.a*255.));
    vec3 base=finishColor.rgb;
    vec3 value=litSurface(base,n,position,eye,.60,.54,.04);
    if(finish==195) {
        // Thick vehicle glass: a subdued cabin, the sky at grazes, actual
        // light in the window after dark. Never a texture of another street.
        vec3 v=normalize(eye-position);
        float fres=.15+.68*pow(1.-clamp(dot(n,v),0.,1.),3.);
        vec3 reflected=skyColor(reflect(-v,n));
        value=mix(value,mix(reflected,base,.25),fres);
        value=mix(value,vec3(.86,.64,.31)*(.65+.25*fres),night*.80);
    } else if(finish==40 || finish==60) {
        bool head=(finish==40 && activeEnd>0)||(finish==60 && activeEnd<0);
        vec3 bulb=head ? vec3(1.,.89,.63) : vec3(.91,.17,.105);
        value=mix(value,bulb,head ? .72+.25*night : .65+.29*night);
    } else if(finish==145 || finish==173) {
        value=mix(value,base,.35+.65*night);
    }
    finalColor=vec4(atmospheric(value,position,eye,coastal),1.);
}
