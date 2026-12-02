shader_type spatial;
render_mode blend_mix, depth_draw_opaque, cull_back, diffuse_burley, specular_schlick_ggx;

uniform sampler2D stone_albedo : source_color, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D stone_normal : hint_normal, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D stone_rough : hint_roughness_r, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D stone_ao : hint_default_white, filter_linear_mipmap_anisotropic, repeat_enable;

uniform sampler2D grime_albedo : source_color, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D grime_normal : hint_normal, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D grime_rough : hint_roughness_r, filter_linear_mipmap_anisotropic, repeat_enable;

uniform float tile_scale : hint_range(0.1, 2.0) = 0.42;
uniform float grime_scale : hint_range(0.1, 2.0) = 0.32;
uniform float grime_height : hint_range(0.2, 4.0) = 1.45;
uniform float normal_strength : hint_range(0.2, 2.5) = 1.45;
uniform vec3 stone_tint : source_color = vec3(0.62, 0.64, 0.67);
uniform vec3 grime_tint : source_color = vec3(0.46, 0.52, 0.40);

varying vec3 v_world_pos;
varying vec3 v_world_nrm;

void vertex() {
    v_world_pos = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
    v_world_nrm = normalize((MODEL_MATRIX * vec4(NORMAL, 0.0)).xyz);
}

vec4 triplanar_sample(sampler2D tex, vec3 p, vec3 w) {
    vec4 cx = texture(tex, p.zy);
    vec4 cy = texture(tex, p.xz);
    vec4 cz = texture(tex, p.xy);
    return cx * w.x + cy * w.y + cz * w.z;
}

vec3 triplanar_world_normal(sampler2D nrm_tex, vec3 p, vec3 n_world, vec3 w) {
    vec3 tnx = texture(nrm_tex, p.zy).xyz * 2.0 - 1.0;
    vec3 tny = texture(nrm_tex, p.xz).xyz * 2.0 - 1.0;
    vec3 tnz = texture(nrm_tex, p.xy).xyz * 2.0 - 1.0;

    tnx.xy *= normal_strength;
    tny.xy *= normal_strength;
    tnz.xy *= normal_strength;

    vec3 nx = vec3(n_world.x, tnx.y + n_world.y, tnx.x + n_world.z);
    vec3 ny = vec3(tny.x + n_world.x, n_world.y, tny.y + n_world.z);
    vec3 nz = vec3(tnz.x + n_world.x, tnz.y + n_world.y, n_world.z);
    return normalize(nx * w.x + ny * w.y + nz * w.z);
}

void fragment() {
    vec3 blend_w = pow(abs(v_world_nrm), vec3(4.0));
    blend_w /= max(blend_w.x + blend_w.y + blend_w.z, 0.0001);

    vec3 sp = v_world_pos * tile_scale;
    vec3 gp = v_world_pos * grime_scale;

    vec3 s_alb = triplanar_sample(stone_albedo, sp, blend_w).rgb * stone_tint;
    float s_rgh = triplanar_sample(stone_rough, sp, blend_w).r;
    float s_ao = triplanar_sample(stone_ao, sp, blend_w).r;
    vec3 s_nrm = triplanar_world_normal(stone_normal, sp, v_world_nrm, blend_w);

    vec3 g_alb = triplanar_sample(grime_albedo, gp, blend_w).rgb * grime_tint;
    float g_rgh = triplanar_sample(grime_rough, gp, blend_w).r;
    vec3 g_nrm = triplanar_world_normal(grime_normal, gp, v_world_nrm, blend_w);

    // Height-based damp moss & dirt near floor + upward-facing ledges
    float height_mask = clamp(1.0 - (v_world_pos.y / grime_height), 0.0, 1.0);
    float top_moss = clamp(v_world_nrm.y * 0.65, 0.0, 0.5);
    float variation = fract(sin(dot(floor(v_world_pos.xz * 1.3), vec2(12.9898, 78.233))) * 43758.5453);
    float grime_fac = clamp((height_mask * 0.78 + top_moss * 0.45) * (0.55 + 0.45 * g_rgh) - variation * 0.12, 0.0, 0.88);

    ALBEDO = mix(s_alb, g_alb, grime_fac);
    float raw_rgh = mix(s_rgh, g_rgh, grime_fac);
    ROUGHNESS = clamp(0.74 + raw_rgh * 0.23, 0.72, 0.97);
    SPECULAR = 0.22;
    AO = mix(s_ao, 0.72, grime_fac * 0.5);
    METALLIC = 0.0;

    vec3 final_world_nrm = normalize(mix(s_nrm, g_nrm, grime_fac));
    NORMAL = normalize((VIEW_MATRIX * vec4(final_world_nrm, 0.0)).xyz);
}
