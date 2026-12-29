#version 330 core
in vec3 position;
in vec3 normal;
in vec4 finishColor;
in vec2 paint;
uniform sampler2D texture0;
uniform vec3 eye;
uniform bool coastal;
uniform float seasonBlossom;
out vec4 finalColor;
@LIGHTING@

void main() {
    int kind = int(round(255.0*finishColor.a));
    vec3 n = normalize(normal);
    if(!gl_FrontFacing)n=-n;
    vec3 color = finishColor.rgb;
    if (kind==1 || kind==2 || kind==4 || kind==5) {
        vec3 leaf = texture(texture0,paint).rgb;
        if (leaf.r<.40) discard;
        // Species tags are baked without changing a single vertex. Only the
        // deciduous foliage turns into the warm amber/copper autumn palette;
        // pines and spires remain the deep green counterpoint.
        float autumn=smoothstep(.22,.68,foliageTint.r-foliageTint.g);
        float participates=kind==4?1.:kind==1?.24:0.;
        vec3 amber=mix(vec3(.71,.275,.081),vec3(.98,.65,.16),smoothstep(.31,.67,finishColor.g));
        amber*=.73+.43*finishColor.g;
        color=mix(color,amber,autumn*participates*.96);
        color *= .38 + leaf.g*.98;
        if (kind==2) color=mix(color,vec3(.99,.74,.72),smoothstep(.35,.8,leaf.b)*seasonBlossom);
        float seasonal=kind==4?.54:kind==1?.32:kind==2?.20:.09;
        vec3 tint=mix(vec3(1.),foliageTint,seasonal);
        color*=pow(max(tint,vec3(.05)),vec3(1./2.2));
        vec4 climate=localClimate(position.xz);
        if(climate.w>.05)
            color=mix(color,vec3(.77,.83,.87),climate.w*smoothstep(.45,.94,n.y)*.65);
        float transmission=max(dot(normalize(position-eye),sunDirection),0.);
        float ns=smoothstep(-.40,.95,dot(n,sunDirection));
        vec3 light=ambientLight*(.72+.28*abs(n.y))+sunlight*(ns+.22*transmission*transmission)
                   *solarVisibility(position,n)*cloudAttenuation(climate.x);
        color=displayRGB(linearRGB(color)*light);
    } else {
        if (kind==3) {
            vec2 grain = vec2(dot(position.xz,vec2(119,78)),position.y*4.0);
            color *= 1.0+.053*sin(grain.x+sin(grain.y))*exp(-length(fwidth(grain))*.36);
        }
        color=litSurface(color,n,position,eye,.82,.42,.18);
    }
    finalColor=vec4(atmospheric(color,position,eye,coastal),1.);
}
