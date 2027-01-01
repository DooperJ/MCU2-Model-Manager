shader_type spatial;
render_mode unshaded, cull_disabled, depth_draw_never;
uniform float night_mix : hint_range(0.0, 1.0) = 0.0;
vec3 balance() {
    return mix(vec3(1.0,1.0,1.0), vec3(0.38,0.45,0.56), smoothstep(0.0,1.0,night_mix));
}
vec3 display_rgb(bool srgb, vec3 c) {
    // Luminance-preserving shoulder, included here because GLES2 has no HDR post pass.
    float p = max(max(c.r,c.g),c.b);
    float knee = max(p-0.56,0.0);
    c *= (min(0.56,p)+0.44*knee/(0.44+knee))/max(0.0001,p);
    return srgb ? sqrt(max(c,vec3(0.0))) : c;
}
uniform vec4 climate;
uniform sampler2D contact;
varying vec2 footprint;
void vertex(){footprint=VERTEX.xz/vec2(6.2,3.6)+vec2(0.5);}
void fragment(){
    ALBEDO=vec3(0.0);
    float core=texture(contact,footprint).r;
    float press=texture(contact,clamp(footprint+vec2(.019,.032),vec2(.002),vec2(.998))).r;
    float weight=clamp(dot(climate,vec4(1.)),0.,1.);
    float footprint_alpha=core*mix(.84+core*.22,.90+core*.17,climate.z);
    float contact_alpha=mix(core,footprint_alpha,weight);
    ALPHA=clamp(mix(.94,.76,night_mix)*contact_alpha+climate.x*.21*press*(1.-core)+climate.y*.045*core,0.,.99);
}
