shader_type spatial;
render_mode unshaded, cull_disabled, depth_draw_never;
uniform float mode;
uniform bool night;
uniform vec2 moon_light;
varying vec2 q;
void vertex() {
    q = vec2(VERTEX.x, -VERTEX.y) * .5 + .5;
    POSITION = vec4(VERTEX.xy, .99999, 1.);
}
void fragment() {
    vec2 p = q * vec2(1.6,1.0);
    vec3 base = vec3(.40,.48,.58);
    if (mode == 1.) { base = vec3(.83,.78,.68); }
    if (mode == 3.) { base = vec3(.11,.16,.21); }
    if (mode == 4.) { base = vec3(.66,.73,.80); }
    float cove = 1. - smoothstep(.0,.50,abs(p.y-.53));
    vec3 c = base * (.7+.35*cove) + .12 * cove;
    if (night) { c *= vec3(.13,.17,.24); }
    if (mode == 1.) {
        vec2 v = (p-vec2(.37,.20))*600.;
        float radius = night ? 56. : 48.;
        float d = length(v);
        vec3 tone = night ? vec3(.36,.79,1.) : vec3(1.,.74,.29);
        c += tone * (night ? .13 : .18) / (1.+dot(v,v)/7000.);
        float orbit = 1.-smoothstep(.15,1.1,abs(d-radius-10.));
        c += tone * orbit * (.14+.45*smoothstep(-.32,.82,v.x/radius));
        if (d < radius+1.) {
            vec2 u = v/radius;
            float z = sqrt(max(0.,1.-dot(u,u)));
            vec3 disk = vec3(1.,.88,.63)+vec3(.0,.115,.31)*z;
            if (night) {
                float lit = smoothstep(-.032,.032,dot(vec2(u.x,z),moon_light));
                disk = mix(vec3(.048,.105,.175), vec3(.75,.91,1.)*(.78+.22*z), lit);
                disk += tone * .26 * (1.-z);
            }
            c = mix(c,disk,1.-smoothstep(radius-1.,radius+1.,d));
        }
    }
    ALBEDO = mode == 0. ? vec3(.035,.039,.050) : c;
}
