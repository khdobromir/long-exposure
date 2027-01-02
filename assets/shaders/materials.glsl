uniform sampler2D concreteMap;

// Packed pigment, normal X/Y, roughness. The exported green axis points up the image.
vec2 relief(vec4 tile) {
    return (tile.gb-.5)*vec2(2.,-2.);
}

// Project onto XZ on decks, across the face and up on walls.
vec3 concreteLight(vec3 base, vec3 n, vec3 p, vec3 eye, float absorption, float snow) {
    bool deckFace=abs(n.y)>.6;
    vec3 u=deckFace ? vec3(1,0,0) : normalize(vec3(n.z,0,-n.x));
    vec3 v=deckFace ? vec3(0,0,1) : vec3(0,1,0);
    vec2 face=vec2(dot(p,u),dot(p,v));
    vec4 cement=texture(concreteMap,face/2.2);
    float pores=cement.a-.5;
    float lime=cement.r-.44;
    vec2 bump=relief(cement)*.14;
    base*=1.+.45*lime+vec3(.094,.074,.035)*pores;
    return litSurface(base,n,p,eye,.81+.26*pores,absorption*(1.-.49*pores),snow,
                      u*bump.x+v*bump.y);
}
