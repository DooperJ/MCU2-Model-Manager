shader_type spatial;
render_mode unshaded, cull_disabled, depth_draw_never;

uniform vec4 climate;
uniform float night;
uniform float clock_s;
uniform bool impacts=true;
uniform float tilt;
uniform float yaw;
varying vec2 screen_pt;
varying vec3 world_ray;

void vertex(){
    screen_pt=vec2(VERTEX.x,-VERTEX.y)*.5+.5;
    vec2 slope=VERTEX.xy/vec2(PROJECTION_MATRIX[0][0],PROJECTION_MATRIX[1][1]);
    world_ray=(CAMERA_MATRIX*vec4(slope,-1.,0.)).xyz;
    POSITION=vec4(VERTEX.xy,.99999,1.);
}

float feather(vec2 p){
    float v=max(0.,1.-dot(p,p));
    return v*v*(3.-2.*v);
}

// Approximate the broad, blurred return of the lower body on satin flooring.
// World-space values follow the orientation and dimensions of the Mission S scene.
float sheen(vec3 eye,vec3 ray){
    vec2 dir=ray.xz;
    vec2 wall=sign(eye.xz)*vec2(.955,2.235);
    vec2 safe_dir=mix(vec2(-1.),vec2(1.),step(vec2(0.),dir))*max(abs(dir),vec2(.001));
    vec2 hit=(wall-eye.xz)/safe_dir;
    float side=hit.x;
    float end=hit.y;
    vec2 h=-(eye.y+hit*ray.y);
    float z=eye.z+dir.y*side;
    float x=eye.x+dir.x*end;
    float door=(1.-smoothstep(1.84,2.33,abs(z)))*smoothstep(.08,.42,h.x);
    float wheel=1.-smoothstep(.22,.57,length(vec2(abs(z-.03)-1.375,h.x-.34)));
    float bumper=(1.-smoothstep(.54,1.14,abs(x)))*smoothstep(.045,.29,h.y);
    float rocker=(door*.54-.80*wheel)*smoothstep(.0,.14,h.x);
    float apron=bumper*(.56+.35*smoothstep(.37,.64,abs(x)));
    vec2 mask=smoothstep(vec2(.005),vec2(.18),abs(dir))*(vec2(1.)-smoothstep(vec2(.28),vec2(1.04),h));
    return rocker*mask.x+apron*mask.y;
}

// Moon data are the apparent Sun direction on a unit disk (x right, y up)
// and illuminated fraction. The disk stays in clear space above the hood.
uniform sampler2D lunar_map;
uniform vec4 moon_data;
uniform vec2 altitudes;
uniform float phase_angle;
float hairline(float d,float width){
    return 1.-smoothstep(max(0.,width-.7),width+.7,abs(d));
}
float glow_at(vec2 p){
    float dd=dot(p,p);
    return 1./(1.+dd);
}
vec3 orrery(vec3 base,vec2 q,float dusk){
    float day=1.-dusk;
    float visible=smoothstep(-8.,7.,altitudes.y);
    float high=smoothstep(-2.,68.,mix(altitudes.x,altitudes.y,dusk));
    float dawn=1.-smoothstep(.0,27.,altitudes.x);
    float full=moon_data.z;
    vec2 center=vec2(.231+.022*sin(yaw-.72),.219-.037*high);
    vec2 v=(q-center)*vec2(960.,-600.);
    float radius=mix(48.,56.,dusk);
    float dist=length(v);
    float r=dist/radius;
    vec3 amber=mix(vec3(1.,.78,.41),vec3(1.,.51,.17),dawn);
    vec3 ice=vec3(.41,.81,1.);
    vec3 tone=mix(amber,ice,dusk);
    vec3 halo=mix(vec3(.29,.17,.04)+dawn*vec3(.055,.01,.0),vec3(.038,.146,.27)*(.60+.4*full),dusk);
    float height=1.-smoothstep(.16,.58,q.y);
    vec3 skyday=mix(vec3(.51,.625,.737),vec3(.85,.866,.854),smoothstep(.0,.52,q.y));
    skyday+=vec3(.073,.014,-.052)*dawn;
    vec3 skynight=mix(vec3(.012,.024,.051),vec3(.054,.102,.164),smoothstep(.0,.49,q.y));
    vec3 c=mix(base,mix(skyday,skynight,dusk),height*.89);
    // Optical bloom around the disk, with one grazing light along the floor.
    c+=halo*(.65*glow_at(v/135.)+.65*glow_at(v/70.));
    c+=tone*vec3(.34,.4,.48)*exp(-.136*abs(dist-radius))*(day*.51+dusk*(.04+.22*full));
    float beam=glow_at(vec2(v.x/133.,v.y/1.35));
    c+=mix(vec3(.23,.17,.073),vec3(.022,.047,.074),dusk)*beam;
    float pool=glow_at(vec2(v.x/104.,(q.y-.705)*4.2));
    c+=vec3(.064,.079,.096)*pool*smoothstep(.53,.71,q.y)*dusk*(.22+.78*full);
    if(dusk>.001 && q.y<.47){
        vec2 pos=q*vec2(27.,17.);
        vec2 cell=floor(pos);
        vec3 seed=fract(vec3(cell.xyx)*vec3(.1031,.1030,.0973));
        seed+=dot(seed,seed.yzx+33.33);
        vec3 a=fract((seed.xxy+seed.yxx)*seed.zyx);
        float star=length((fract(pos)-.13-.74*a.xy)*35.);
        float sparkle=(.84+.16*sin(clock_s*.6+27.*a.y))*smoothstep(.74,.98,a.z);
        c+=ice*sparkle*dusk*(1.-smoothstep(.18,.47,q.y))*(1.-smoothstep(.0,1.17,star))*.75;
    }
    // Thin open arcs orbit the light. A single moving point reads the lunar phase at night.
    float arc=v.y-.196*v.x+.00059*v.x*v.x;
    float track=hairline(arc,.42)*(1.-smoothstep(120.,570.,dist));
    float orbit=radius+11.;
    float angle=mix(.46+.023*clock_s,phase_angle+1.5707963,dusk);
    vec2 bearing=vec2(cos(angle),sin(angle));
    vec2 mark=v-orbit*bearing;
    vec2 normal=v/max(dist,.001);
    float alignment=dot(normal,bearing);
    float wedge=smoothstep(.11,.97,alignment);
    float inner=hairline(dist-orbit,.51)*(.22+.61*wedge);
    float outer=hairline(dist-orbit-5.,.50)*smoothstep(.84,.90,-alignment)*.57;
    float tracer=track*.25+inner+outer;
    vec3 wire=mix(vec3(.99,.998,1.),vec3(.49,.86,1.),dusk);
    c=mix(c,wire,tracer*.87);
    c+=ice*dusk*glow_at(mark/4.)*.75;
    c=mix(c,vec3(1.),1.-smoothstep(1.45,2.75,length(mark)));
    if(dist<radius+1.){
        vec2 u=v/radius;
        float zz=sqrt(max(0.,1.-dot(u,u)));
        vec3 normal_m=vec3(u,zz);
        // Map the visible hemisphere to the NASA LROC equirectangular mosaic.
        vec2 uv=vec2(.5+atan(u.x,max(zz,.00001))*.15915494,.5-asin(clamp(u.y,-1.,1.))*.31830989);
        float tile=texture(lunar_map,uv).g;
        float albedo=clamp(.17+(tile-.32)*1.65,.18,1.);
        float z=2.*full-1.;
        float inc=dot(normal_m,vec3(moon_data.xy*sqrt(max(.0,1.-z*z)),z));
        float lit=smoothstep(-.015,.021,inc);
        float rim=pow(1.-zz,2.);
        vec3 earth=(vec3(.017,.051,.092)+vec3(.037,.078,.119)*albedo)*(1.-.26*full);
        vec3 silver=vec3(.88,.968,1.)*(.25+.92*albedo)*(.76+.24*sqrt(max(.0,inc)));
        vec3 moon=mix(earth,silver,lit);
        moon+=ice*rim*(.21+.24*lit);
        moon+=vec3(.078,.17,.23)*hairline(dist-radius,.87);
        moon*=.82+.18*visible;
        vec3 sun=vec3(1.,.992,.913)+vec3(.0,.007,.087)*zz;
        sun-=vec3(.0,.11,.29)*rim*(1.+dawn*.41);
        sun=mix(sun,vec3(1.,1.,.98),hairline(dist-radius,.65));
        float swap=smoothstep(.32,.69,dusk);
        vec3 disk=mix(sun,moon,swap);
        c=mix(c,disk,1.-smoothstep(radius-.82,radius+.72,dist));
    }
    return c;
}

// A single, sparse set of expanding ripples in metres. Project the ray onto
// the floor so the ellipses foreshorten and stay fixed as the camera turns.
float ripple(vec2 p,float now){
    vec2 grid=p*1.28;
    vec2 cell=floor(grid);
    vec3 seed=fract(vec3(cell.xyx)*vec3(.1031,.1030,.0973));
    seed+=dot(seed,seed.yzx+33.33);
    vec3 h=fract((seed.xxy+seed.yzz)*seed.zyx);
    vec2 x=fract(grid)-(.23+.54*h.xy);
    float age=fract(now*(.49+.28*h.x)+h.z);
    float ad=age*(2.-age);
    float dist=length(x)-(.11+.07*h.y)*ad;
    float ring=(1.-smoothstep(.002,.027,abs(dist)))-.61*(1.-smoothstep(.0,.028,abs(dist+.033)));
    return ring*smoothstep(.0,.052,age)*(1.-smoothstep(.06,.52,age));
}

void fragment(){
    vec2 q=screen_pt;
    float sun=climate.x;
    float rain=climate.y;
    float snow=climate.z;
    float day=1.-night;
    float level=.533-tilt;
    float y=q.y-level;
    float key=.26+.075*sin(yaw-.72)+.024*sin(clock_s*.19);
    float floor_mix=smoothstep(-.035,.074,y);
    float soft=feather(vec2((q.x-key)*1.06,(y+.022)*1.68));
    float bounce=feather(vec2((q.x-.53)*1.5,(y-.172)*3.15));
    float lift=1.-smoothstep(.0,.54,abs(y+.005));
    float edge=dot(q-.5,q-.5);

    // The cove has no visible horizon. Colour and source width carry the weather.
    vec3 wall=vec3(.57,.59,.61);
    wall=mix(wall,vec3(.700,.696,.692),sun);
    wall=mix(wall,vec3(.083,.115,.153),rain);
    wall=mix(wall,vec3(.329,.383,.442),snow);
    vec3 floor_tint=vec3(.66,.68,.70);
    floor_tint=mix(floor_tint,vec3(.75,.742,.732),sun);
    floor_tint=mix(floor_tint,vec3(.145,.186,.23),rain);
    floor_tint=mix(floor_tint,vec3(.682,.716,.761),snow);
    vec3 c=mix(wall,floor_tint,floor_mix);
    c+=vec3(.089,.092,.094)*snow*(1.-smoothstep(.02,.39,abs(y+.006)))*(1.-floor_mix);
    float fade=1.-floor_mix*(.75-.54*rain);
    c+=(vec3(.133,.136,.141)*lift+vec3(.105,.106,.105)*soft)*fade;
    c+=vec3(.046)*bounce-vec3(.119)*edge;
    c+=vec3(.039,.022,-.003)*sun*soft;
    c-=vec3(.059,.051,.045)*rain*(1.-soft);
    c-=vec3(.019,.020,.021)*snow*lift;
    float stripe=y+.395*(q.x-.36)-.176-.043*sin(clock_s*.19);
    float sweep=smoothstep(-.167,-.023,stripe)*(1.-smoothstep(.005,.195,stripe));
    c+=(sweep-.36)*vec3(.110,.102,.088)*sun*floor_mix;
    vec3 nocturne=vec3(.035,.041,.054)+vec3(.030,.032,.038)*floor_mix;
    nocturne+=vec3(.065,.074,.090)*lift+vec3(.087,.096,.109)*soft+vec3(.037)*bounce;
    nocturne+=vec3(.015,.008,.0)*sun*soft+vec3(.030,.041,.057)*snow*lift;
    nocturne-=vec3(.055)*edge;
    // Flag the far wall behind the roof, and feather the floor under the tyres.
    c-=vec3(.057,.05,.043)*snow*soft*(1.-floor_mix);
    c+=vec3(.044,.046,.052)*snow*bounce;
    c-=vec3(.054,.05,.046)*sun*(1.-floor_mix);
    c=mix(nocturne,c,day);
    if (y>-.09 && rain>.001){
        vec3 ray=world_ray;
        vec3 eye=CAMERA_MATRIX[3].xyz;
        if(ray.y<-.055 && floor_mix>.2) {
            vec2 p=eye.xz-ray.xz*eye.y/ray.y;
            float beyond=smoothstep(.94,1.42,max(abs(p.x),abs(p.y)*.41));
            float wet=beyond*floor_mix*rain*(.5+.5*day);
            float plume=impacts ? ripple(p,clock_s) : 0.;
            ray.y+=wet*(.0022*plume+.00044*sin(p.x*31.+p.y*18.+.6*clock_s));
            c+=vec3(.021,.029,.036)*wet*plume;
        }
        float v=sheen(eye,ray);
        c+=vec3(.125,.134,.149)*v*rain*floor_mix*(.39+.61*day);
    }
    if(sun>.001 && moon_data.w>.5){c=mix(c,orrery(c,q,night),sun);}
    // Sub-LSB spatial dither keeps the long ramps smooth in the 8-bit preview.
    float dither=fract(52.982*fract(dot(FRAGCOORD.xy,vec2(.06711056,.00583715))))-.5;
    c=clamp(c+dither/255.,vec3(.0),vec3(.995));
    vec2 d=vec2((q.x-.5)*1.35,(q.y-.715)*4.4);
    vec3 off=(vec3(.061,.067,.091)+exp(-dot(d,d))*vec3(.041,.046,.061))*.49;
    c=mix(off,c,clamp(dot(climate,vec4(1.)),0.,1.));
    ALBEDO=OUTPUT_IS_SRGB?c:c*c;
}
