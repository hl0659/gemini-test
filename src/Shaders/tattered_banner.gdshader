shader_type spatial;
render_mode blend_mix, depth_draw_opaque, cull_disabled, diffuse_burley, specular_schlick_ggx;

uniform vec3 cloth_color : source_color = vec3(0.32, 0.045, 0.045);
uniform vec3 trim_color : source_color = vec3(0.45, 0.34, 0.16);
uniform float grime_strength : hint_range(0.0, 1.0) = 0.65;

float hash21(vec2 p) {
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453123);
}

float noise2(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(
        mix(hash21(i), hash21(i + vec2(1.0, 0.0)), u.x),
        mix(hash21(i + vec2(0.0, 1.0)), hash21(i + vec2(1.0, 1.0)), u.x),
        u.y
    );
}

void vertex() {
    float hang = clamp((3.82 - VERTEX.z) / 3.65, 0.0, 1.0);
    VERTEX.y += sin(TIME * 1.35 + VERTEX.z * 1.8 + VERTEX.x * 2.5) * 0.045 * hang;
}

void fragment() {
    // World-space cloth weave & frayed holes
    vec3 wp = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
    float weave = noise2(wp.xy * 45.0) * 0.12;
    float tears = noise2(wp.xy * 3.8 + vec2(wp.z * 2.1, 0.0));
    float grime = smoothstep(0.3, 0.85, noise2(wp.xy * 1.4));

    // Heraldic border & central chevron stripe
    float edge_x = abs(fract(wp.x * 0.95) - 0.5) * 2.0;
    float is_trim = smoothstep(0.68, 0.74, edge_x) * 0.55;

    vec3 base = mix(cloth_color, trim_color, is_trim) + weave;
    ALBEDO = mix(base, base * 0.35, grime * grime_strength);
    ROUGHNESS = 0.92;
    SPECULAR = 0.08;

    // Frayed holes & ragged tears near edges/bottom
    ALPHA = tears > 0.24 ? 1.0 : 0.0;
    ALPHA_SCISSOR_THRESHOLD = 0.5;
}
