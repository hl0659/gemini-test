shader_type spatial;
render_mode blend_mix, depth_draw_opaque, cull_back, diffuse_burley, specular_schlick_ggx;

uniform sampler2D cobble_albedo : source_color, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D cobble_normal : hint_normal, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D cobble_rough : hint_roughness_r, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D cobble_ao : hint_default_white, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D cobble_disp : hint_default_black, filter_linear_mipmap_anisotropic, repeat_enable;

uniform sampler2D mud_albedo : source_color, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D mud_normal : hint_normal, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D mud_rough : hint_roughness_r, filter_linear_mipmap_anisotropic, repeat_enable;

uniform float tile_scale : hint_range(0.1, 2.0) = 0.44;
uniform float mud_scale : hint_range(0.1, 2.0) = 0.24;
uniform float normal_strength : hint_range(0.2, 2.5) = 1.45;
uniform float parallax_depth : hint_range(0.0, 0.08) = 0.032;
uniform float puddle_level : hint_range(0.0, 1.0) = 0.32;

varying vec3 v_world_pos;
varying vec3 v_world_nrm;
varying vec3 v_view_dir_world;

void vertex() {
    v_world_pos = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
    v_world_nrm = normalize((MODEL_MATRIX * vec4(NORMAL, 0.0)).xyz);
    v_view_dir_world = normalize(CAMERA_POSITION_WORLD - v_world_pos);
}

float hash21(vec2 p) {
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453123);
}

float value_noise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(
        mix(hash21(i + vec2(0.0, 0.0)), hash21(i + vec2(1.0, 0.0)), u.x),
        mix(hash21(i + vec2(0.0, 1.0)), hash21(i + vec2(1.0, 1.0)), u.x),
        u.y
    );
}

vec2 steep_parallax_uv(vec2 base_uv, vec3 view_dir) {
    float denom = max(abs(view_dir.y), 0.28);
    vec2 delta = (view_dir.xz / denom) * (parallax_depth / 4.0);
    vec2 uv = base_uv;
    float layer_depth = 0.0;
    float h = 1.0 - texture(cobble_disp, uv).r;
    for (int i = 0; i < 4; i++) {
        if (layer_depth >= h) break;
        uv -= delta;
        h = 1.0 - texture(cobble_disp, uv).r;
        layer_depth += 0.25;
    }
    return uv;
}

void fragment() {
    vec2 uv_c = steep_parallax_uv(v_world_pos.xz * tile_scale, v_view_dir_world);
    vec2 uv_m = v_world_pos.xz * mud_scale;

    vec3 c_alb = texture(cobble_albedo, uv_c).rgb * vec3(0.64, 0.66, 0.70);
    float c_rgh = texture(cobble_rough, uv_c).r;
    float c_ao = texture(cobble_ao, uv_c).r;
    vec3 c_nrm_t = texture(cobble_normal, uv_c).xyz * 2.0 - 1.0;

    vec3 m_alb = texture(mud_albedo, uv_m).rgb * vec3(0.50, 0.52, 0.48);
    float m_rgh = texture(mud_rough, uv_m).r;
    vec3 m_nrm_t = texture(mud_normal, uv_m).xyz * 2.0 - 1.0;

    float macro = value_noise(v_world_pos.xz * 0.24) * 0.65 + value_noise(v_world_pos.xz * 0.70) * 0.35;
    float mud_mask = smoothstep(0.46, 0.78, macro + (1.0 - c_ao) * 0.30);
    float puddle_mask = smoothstep(puddle_level + 0.08, puddle_level - 0.05, macro - (v_world_pos.y * 0.6)) * 0.72;

    vec3 base_alb = mix(c_alb, m_alb, mud_mask * 0.72) * 0.62;
    float dry_rgh = clamp(0.78 + mix(c_rgh, m_rgh, mud_mask) * 0.19, 0.75, 0.96);

    ALBEDO = mix(base_alb, base_alb * 0.34, puddle_mask);
    ROUGHNESS = mix(dry_rgh, 0.14, puddle_mask);
    SPECULAR = mix(0.22, 0.70, puddle_mask);
    AO = mix(c_ao, 0.82, puddle_mask);
    METALLIC = 0.0;

    vec3 t_nrm = mix(c_nrm_t, m_nrm_t, mud_mask * 0.75);
    t_nrm.xy *= normal_strength * (1.0 - puddle_mask * 0.92);
    vec3 w_nrm = normalize(vec3(v_world_nrm.x + t_nrm.x, v_world_nrm.y, v_world_nrm.z + t_nrm.y));
    NORMAL = normalize((VIEW_MATRIX * vec4(w_nrm, 0.0)).xyz);
}
