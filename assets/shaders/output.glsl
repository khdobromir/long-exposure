// Inputs are linear. Keep the midtones intact and ease bright channels toward white.
vec3 displayRGB(vec3 light) {
    vec3 excess=max(light-.58,vec3(0));
    vec3 mapped=min(light,vec3(.58))+excess/(1.+excess/.42);
    return pow(max(mapped,vec3(0)),vec3(1./2.2));
}
