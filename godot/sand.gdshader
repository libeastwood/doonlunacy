shader_type spatial;
render_mode cull_back;
uniform vec3 sand : source_color = vec3(0.77, 0.56, 0.34);
uniform vec3 dark_sand : source_color = vec3(0.66, 0.42, 0.23);
uniform bool has_spice = true;
uniform vec2 spice = vec2(12.0, -7.0);
varying vec2 ground;
void vertex() {
    ground = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xz;
}
void fragment() {
    float dune = sin(ground.x * .16 + sin(ground.y * .18) * 1.8);
    float fade = 1.0 - smoothstep(.15, .55, length(fwidth(ground)));
    float ripple = sin(ground.y * 9.0 + ground.x * 2.0 + 1.5 * dune);
    vec3 tone = mix(dark_sand, sand, .57 + .22*dune + .12*ripple*fade);
    float spice_mask = has_spice ? 1.0 - smoothstep(2.5, 4.5, length(ground-spice)+.55*dune) : 0.0;
    ALBEDO = mix(tone, vec3(.49,.19,.055), spice_mask*.72);
    ROUGHNESS = .97;
}
