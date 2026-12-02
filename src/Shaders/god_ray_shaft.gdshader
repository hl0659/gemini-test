shader_type spatial;
render_mode blend_add, depth_draw_never, cull_disabled, unshaded;

uniform vec4 beam_color : source_color = vec4(0.46, 0.64, 0.95, 1.0);
uniform float intensity : hint_range(0.01, 0.6) = 0.11;
uniform float fresnel_softness : hint_range(0.5, 4.0) = 1.8;

void fragment() {
    float ndotv = abs(dot(normalize(NORMAL), normalize(VIEW)));
    float edge_fade = pow(ndotv, fresnel_softness);
    float vert_fade = smoothstep(0.0, 0.35, UV.y) * smoothstep(1.0, 0.15, UV.y);
    ALBEDO = beam_color.rgb;
    ALPHA = edge_fade * vert_fade * intensity;
}
