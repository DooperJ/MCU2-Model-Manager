shader_type spatial;
render_mode unshaded, cull_disabled;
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
// GGX distribution times Schlick-Smith visibility. The key has finite angular extent.
float ggx(float nh,float nl,float nv,float rough) {
    float a=rough*rough;
    float d=(1.0-nh*nh)+nh*nh*a*a;
    float k=(rough+1.0)*(rough+1.0)*0.125;
    float vis=0.25/((nv*(1.0-k)+k)*(nl*(1.0-k)+k));
    return nl*a*a*vis/max(0.00001,3.14159*d*d);
}
uniform sampler2D twill;
varying vec3 local_pos;
varying vec3 fiber;
void vertex() {
    local_pos=VERTEX;
    fiber=(WORLD_MATRIX*vec4(1.0,0.0,0.12,0.0)).xyz;
}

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

void fragment() {
    vec3 n=normalize((CAMERA_MATRIX*vec4(NORMAL,0.0)).xyz);
    vec3 v=normalize((CAMERA_MATRIX*vec4(VIEW,0.0)).xyz);
    if(dot(v,n)<0.0){n=-n;}
    vec3 base=COLOR.rgb*COLOR.rgb;
    float metal=clamp(UV.x,0.0,1.0);
    float rough=clamp(UV.y,0.08,0.72);
    float ao=COLOR.a;
    float pearl=(1.0-step(0.012,abs(metal-0.218)))*step(0.53,base.g);
    base*=mix(vec3(1.0),vec3(1.032,1.0,0.965),pearl);
    float coat=pearl*1.0;
    vec3 kdir=normalize(vec3(-0.64,0.83,-0.38));
    vec3 h=normalize(kdir+v);
    float weave=0.0;
    // The packed UV carries material properties. Derive coordinates from the moving object.
    if(abs(metal-0.36)<0.012 && base.b<0.05) {
        vec3 t=normalize(fiber-n*dot(n,fiber)+vec3(0.0001));
        vec3 b=cross(n,t);
        vec3 texel=texture(twill,vec2(local_pos.x+0.21*local_pos.y,local_pos.z+local_pos.y)*5.0).rgb;
        vec2 slope=(texel.rg-0.5)*(1.0-smoothstep(5.0,15.0,length(VERTEX)))*0.42;
        n=normalize(n+t*slope.x+b*slope.y);
        float ht=dot(h,mix(t,b,texel.b));
        weave=0.042*pow(max(1.0-ht*ht,0.0),18.0)*max(0.0,dot(n,kdir));
    }
    float nv=clamp(dot(n,v),0.002,1.0);
    float nl=max(0.0,dot(n,kdir));
    vec2 uv=oct_uv(reflect(-v,n));
    vec3 f0=mix(vec3(0.039),base,metal);
    vec3 fr=fresnel(f0,nv);
    float fc=coat*(0.041+0.959*fifth(1.0-nv));
    vec3 diffuse_lux=vec3(0.23+0.74*smoothstep(-0.76,0.92,n.y));
    vec3 env;
    vec3 top;
    vec3 direct=vec3(0.0);
    float band=clamp((rough-0.08)/0.15,0.0,1.0)+clamp((rough-0.23)/0.21,0.0,1.0)+clamp((rough-0.44)/0.28,0.0,1.0);
    diffuse_lux=vec3(0.105)+1.04*card(oct_uv(n),4.0);
    top=card(uv,0.0);
    float nh=clamp(dot(n,h),0.0,1.0);
    float vh=clamp(dot(v,h),0.0,1.0);
    direct=0.32*(fresnel(f0,vh)*ggx(nh,nl,nv,max(rough,0.29))*(1.0-fc)+coat*fresnel(vec3(0.041),vh)*ggx(nh,nl,nv,0.225));
    float lo=min(floor(band),2.0);
    env=mix(card(uv,lo),card(uv,lo+1.0),band-lo);
    float wx=clamp(dot(climate,vec4(1.0)),0.0,1.0);
    vec3 ray=reflect(-v,n);
    vec3 weather_ref=outside(ray);
    vec3 ribbon=strip_light(ray);
    float edge_fill=smoothstep(-.08,.68,n.y+.21*nl);
    float neg=1.-smoothstep(.01,.32,abs(ray.y+.20));
    env=mix(env,env*.79+weather_ref*(.31+.10*climate.y)+ribbon*(.36*(1.-rough)),wx);
    top=mix(top,top*.78+weather_ref*.48+ribbon,wx);
    diffuse_lux*=vec3(1.)+vec3(.016,-.01,-.042)*climate.x+vec3(-.33,-.28,-.21)*climate.y+vec3(-.09,-.063,-.016)*climate.z-vec3(.18)*climate.w;
    direct*=1.-.70*climate.y-.42*climate.z-.48*climate.w;
    float paint=wx*pearl;
    // Negative fill restores separation on the beltline and sculpted door recesses.
    diffuse_lux*=1.+paint*(-.22+.17*edge_fill-.28*neg-.11*(1.-nl));
    fc=min(1.,fc*(1.+paint*(.23+.27*climate.y)));
    vec3 diffuse=base*(1.0-metal)*(vec3(1.0)-fr)*(diffuse_lux+0.16*nl)*ao;
    vec3 spec=env*fr*(1.0-rough*0.69);
    float bright=smoothstep(0.025,0.46,base.g);
    float rim=step(0.71,metal)*bright;
    float occ=mix(0.055,1.0,ao);
    // Suppress the room floor in deep cavities, retain the reflected strip.
    float cavity=mix(0.32,1.0,smoothstep(0.14,0.86,ao));
    spec*=mix(0.22+0.4*smoothstep(0.35,2.4,env.g),1.0,bright);
    diffuse*=mix(0.52,1.0,bright);
    diffuse+=base*(0.53*rim+pearl*0.028)*ao;
    float skirt=1.0-0.40*(1.0-bright)*(1.0-smoothstep(0.05,0.45,(CAMERA_MATRIX*vec4(VERTEX,1.0)).y));
    spec*=1.+wx*rim*(.25+.67*smoothstep(.25,1.,abs(n.y)));
    diffuse*=1.-.32*wx*rim*(1.-smoothstep(.05,.85,n.y));
    vec3 c=(diffuse+occ*spec)*(1.0-fc)+occ*(fc*top+direct+vec3(weave));
    // Keep pearl highlights neutral under a cool night key.
    vec3 level=mix(balance(),vec3(.60,.64,.70),night_mix*paint*.73);
    ALBEDO=display_rgb(OUTPUT_IS_SRGB,c*level*cavity*skirt);
}
