shader_type spatial;
render_mode cull_back;
uniform vec3 sand : source_color = vec3(0.92, 0.73, 0.42);
uniform vec3 dark_sand : source_color = vec3(0.64, 0.42, 0.17);
uniform bool has_spice = true;
uniform vec2 spice = vec2(12.0, -7.0);
varying vec2 ground;
void vertex() {
    ground = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xz;
}
void fragment() {
    float dune = sin(ground.x * .16 + sin(ground.y * .18) * 1.8);
    float fade = 1.0 - smoothstep(.15, .55, length(fwidth(ground)));
    vec2 cell = floor(ground * 6.0);
    float grain = fract(sin(dot(mod(cell, vec2(113.0)), vec2(7.13, 17.91))) * 941.51);
    float drift = ground.y * .69 + ground.x * .25 + 1.8 * dune + .42 * sin(ground.x * .64);
    float ridge = smoothstep(.50, .98, sin(drift));
    float lee = smoothstep(.68, .99, sin(drift - .63));
    float ripple = sin(drift * 8.0 + .7 * sin(ground.x * 1.2));
    float shade = .56 + .19*dune + .23*ridge - .31*lee + fade*(.07*ripple + .15*(grain-.5));
    shade = floor(clamp(shade, 0.0, 1.0)*8.0 + .5)/8.0;
    vec3 tone = mix(dark_sand, sand, shade);
    float spice_mask = has_spice ? 1.0 - smoothstep(2.5, 4.5, length(ground-spice)+.55*dune + .4*(grain-.5)*fade) : 0.0;
    ALBEDO = mix(tone, vec3(.49,.19,.055), spice_mask*.72);
    ROUGHNESS = .97;
}
