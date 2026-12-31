shader_type spatial;
render_mode cull_back;
uniform sampler2D atlas : source_color, filter_nearest, repeat_disable;
uniform float frames = 1.0;
void fragment() {
    // Per-face atlas coordinates stay inside the source tile at both edges.
    vec2 local = clamp(UV, vec2(.03125), vec2(.96875));
    ALBEDO = UV2.y > .5 ? vec3(.031,.025,.021) :
             texture(atlas, vec2((round(UV2.x) + local.x) / frames, local.y)).rgb;
    ROUGHNESS = .96;
}
