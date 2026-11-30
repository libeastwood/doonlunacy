shader_type spatial;
render_mode cull_back;
uniform sampler2D atlas : source_color, filter_nearest, repeat_disable;
uniform float frames = 1.0;
varying flat vec2 tile_info;
varying vec2 ground;
void vertex() {
    tile_info = INSTANCE_CUSTOM.xy;
    ground = (MODEL_MATRIX * vec4(VERTEX,1.0)).xz;
}
void fragment() {
    vec2 local = clamp(fract(ground/2.0),vec2(.03125),vec2(.96875));
    ALBEDO = tile_info.y>.5 ? vec3(.031,.025,.021) :
             texture(atlas,vec2((round(tile_info.x*1024.0)+local.x)/frames,local.y)).rgb;
    ROUGHNESS = .96;
}
