shader_type spatial;
render_mode unshaded, cull_disabled, depth_draw_never, skip_vertex_transform;
uniform vec4 climate;
uniform float rain_phase;
uniform float night;

varying vec2 st;
varying float alpha_scale;
varying float wet;
varying float focus;

const float TAU = 6.283185307;
void vertex() {
    // A separate population for each weather type. Crossfades change opacity
    // only. Each group shares depth, terminal velocity and a rolling gust.
    float rain = VERTEX.z;
    float amount = mix(climate.z, climate.y, rain);
    float proximity = COLOR.r;
    float gust = COLOR.g;
    float size = COLOR.b;
    float phase = COLOR.a;
    vec2 start = VERTEX.xy;
    vec2 corner = UV * 2.0 - 1.0;
    float theta = TAU * rain_phase;
    float billow = theta * 11.0 + 2.5 * gust;
    float flutter = theta * (29.0 + floor(phase * 25.0)) + TAU * phase;
    // Integer turns over 128 seconds avoid a discontinuity at the clock wrap.
    float descents = floor(mix(11.0 + 23.0 * proximity, 48.0 + 106.0 * proximity, rain)
                         * (0.90 + 0.20 * gust));
    float sweeps = floor(descents * mix(.27, .16, rain) + gust * 2.0);
    float x = start.x - sweeps * rain_phase
            + (.021 + .024 * proximity) * sin(billow)
            + mix(.017, .008, rain) * sin(flutter);
    float y = start.y - descents * rain_phase
            + mix(.012, .023, rain) * cos(flutter);
    vec2 p = (fract(vec2(x,y)) - .5) * vec2(.58, .37);
    float depth = mix(37.0, 18.0, proximity);
    float near_blur = smoothstep(.68, 1.0, proximity);
    float far_blur = 1.0 - smoothstep(.0, .32, proximity);
    focus = 1.0 - .75 * near_blur - .45 * far_blur;
    float slope = (sweeps - (.021 + .024 * proximity) * 11.0 * cos(billow))
                * (.58 / .37) / descents;
    vec2 offset;
    float width;
    float length_y;
    float opacity;
    if (rain > .5) {
        // Velocity-aligned exposure streak. Defocus spreads the same glint.
        width = .00046 + .00018 * size + .00065 * near_blur;
        length_y = descents * .37 / 128.0 * (.013 + .010 * size);
        opacity = (.092 + .26 * proximity) * (.59 + .51 * size) * (.54 + .46 * focus);
        slope += .027 * (phase - .5);
        offset = vec2(corner.x * width + slope * corner.y * length_y, corner.y * length_y);
    } else {
        // Tumbling flakes, with out-of-phase meander within each gust.
        float roll = sin(flutter * 2.0);
        width = (.00079 + .00108 * proximity + .00146 * near_blur) * (.59 + .68 * size);
        length_y = width * (1.16 + .36 * phase + .24 * roll);
        slope += .66 * roll - .39 * cos(flutter);
        vec2 axis = normalize(vec2(slope, 1.0));
        offset = vec2(axis.y, -axis.x) * corner.x * width + axis * corner.y * length_y;
        opacity = (.42 + .52 * proximity) * (.64 + .36 * size) * (.66 + .34 * focus);
    }
    // Keep all quads behind the car. Feather near the floor, with more
    // visible fall at the shoulders and less through transparent glazing.
    float sides = smoothstep(.134, .22, abs(p.x));
    float fade = smoothstep(.021 - .101 * proximity - .033 * sides, .075, p.y);
    fade *= mix(.12 + .88 * smoothstep(.028, .086, p.y), 1.0, sides);
    VERTEX = vec3(p + offset * step(.001, amount), -1.0) * depth;
    st = corner;
    alpha_scale = amount * opacity * fade;
    wet = rain;
}
void fragment() {
    float r2 = dot(st,st);
    float soft = 1.0 - smoothstep(.0, 1.0, r2);
    float glint = (1.0 - smoothstep(.0, .43, abs(st.x))) * (1.0 - smoothstep(.0, 1.0, abs(st.y)));
    float streak = mix(soft, glint, .61 * focus) * (.89 - .11 * st.y);
    float core = r2 + .28 * st.x * st.y * st.y - .11 * st.y;
    float flake = mix(soft, 1.0 - smoothstep(.09, .62, core), .54 * focus);
    ALPHA = mix(flake, streak, wet) * alpha_scale;
    ALBEDO = mix(vec3(1.0), vec3(.81, .91, 1.0), wet) * (1.0 - night * mix(.27, .38, wet));
}
