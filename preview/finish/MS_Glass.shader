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
uniform sampler2D studio;
vec2 oct_uv(vec3 v) {
    vec2 p = v.xz / (abs(v.x)+abs(v.y)+abs(v.z));
    if (v.y<0.0) {
        p=(vec2(1.0)-abs(p.yx))*(step(vec2(0.0),p)*2.0-1.0);
    }
    return p*(95.5/192.0)+vec2(0.5);
}
vec3 card(vec2 uv,float band) {
    vec3 c=texture(studio,vec2(uv.x,(uv.y+band)*0.2)).rgb;
    return 8.0*c*c;
}
float fifth(float x) {float x2=x*x;return x2*x2*x;}
vec3 fresnel(vec3 f0,float c) {return f0+(vec3(1.0)-f0)*fifth(1.0-clamp(c,0.0,1.0));}

uniform vec4 climate;
// Elongated strip lights, specified as directions on the world reflection sphere.
// The narrow ribbon belongs to the clearcoat. Do not paint it onto the diffuse layer.
vec3 strip_light(vec3 r) {
    float sidelight=abs(r.y-.34-.105*r.z+.048*r.x);
    float ceiling=abs(r.y+.115*r.z-.89);
    float side=(1.-smoothstep(.024,.108,sidelight))*smoothstep(-.1,.82,abs(r.x));
    float crown=(1.-smoothstep(.018,.078,ceiling))*(1.-smoothstep(.1,.64,abs(r.z+.12)));
    float kicker=(1.-smoothstep(.02,.125,abs(r.y-.12+.08*r.x)))*smoothstep(.36,.93,abs(r.z));
    vec3 neutral=mix(vec3(1.,1.015,1.04),vec3(.86,.95,1.08),climate.y);
    return neutral*(2.3*side+1.23*crown+1.8*kicker);
}
vec3 outside(vec3 r){
    vec3 tint=vec3(.94,.982,1.)+climate.x*vec3(.13,.02,-.12)-climate.y*vec3(.29,.24,.15);
    vec3 floor_color=mix(vec3(.113,.12,.135),vec3(.35,.4,.45),climate.z);
    floor_color*=1.-.61*climate.y;
    float wall=smoothstep(-.21,.18,r.y);
    float lift=1.-smoothstep(.04,.79,abs(r.y-.18));
    float softbox=smoothstep(.87,.995,dot(vec3(-.530,.808,-.256),r));
    vec3 sky=tint*(.28+.27*lift+(.74+.62*climate.x)*softbox);
    return mix(floor_color,sky,wall)*(1.-night_mix*.64);
}

void fragment(){
    vec3 n=normalize(NORMAL);
    float nv=clamp(abs(dot(n,VIEW)),0.0,1.0);
    vec3 r=(CAMERA_MATRIX*vec4(reflect(-VIEW,n),0.0)).xyz;
    vec2 uv=oct_uv(r);
    vec3 env=card(uv,0.0);
    env=mix(env,card(uv,1.0),clamp((UV.y-0.08)/0.15,0.0,1.0));
    float wx=clamp(dot(climate,vec4(1.0)),0.0,1.0);
    env=mix(env,env*.38+outside(normalize(r))*(.26+.1*climate.y)+strip_light(normalize(r))*.24,wx);
    float f=0.043+0.957*fifth(1.0-nv);
    // Beer-like absorption through a finite sheet. Straight alpha, no screen copy.
    float trans=pow(max(1.0-UV.x,0.01),1.46+0.73*(1.0-nv))*(1.0-f);
    float opacity=1.0-trans;
    vec3 film=vec3(0.005,0.015,0.033)*opacity;
    vec3 reflection=env*f*(0.44+0.56*COLOR.a)*mix(0.44,1.72,smoothstep(0.34,1.46,env.g));
    ALBEDO=display_rgb(OUTPUT_IS_SRGB,(film+reflection)*balance()/max(opacity,0.08));
    ALPHA=opacity;
}
