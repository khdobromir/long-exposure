// Staggered courses in world metres. Sample derivatives before offsetting alternate rows.
float courses(vec3 p, vec3 n, bool stone) {
    vec2 grid = vec2(dot(p.xz,vec2(n.z,-n.x)),p.y) / (stone ? vec2(.52,.265) : vec2(.40,.20));
    vec2 pixel = max(fwidth(grid),vec2(.0001));
    float fade = 1.0-smoothstep(.15,.55,max(pixel.x,pixel.y));
    grid.x += floor(grid.y)*.5;
    float tint = fract(52.982*fract(dot(floor(grid),vec2(.06711,.005837))));
    vec2 d = abs(fract(grid+.5)-.5);
    float joint = min(d.x*2.0,d.y);
    float width = stone ? .036 : .021;
    float blur = max(pixel.x,.5*pixel.y);
    float seam = 1.0-smoothstep(width-blur,width+blur,joint);
    float rim = 1.0-smoothstep(width,2.4*width+blur,joint);
    return 1.0 + fade*((tint-.5)*(stone ? .29 : .08)+.12*rim-.46*seam);
}
