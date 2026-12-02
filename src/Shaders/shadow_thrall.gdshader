shader_type spatial;
render_mode blend_mix, depth_draw_opaque, cull_back, diffuse_burley, specular_schlick_ggx;

uniform vec4 core_color : source_color = vec4(0.015, 0.012, 0.025, 1.0);
uniform vec4 aura_color : source_color = vec4(0.32, 0.14, 0.88, 1.0);
uniform vec4 accent_color : source_color = vec4(0.55, 0.78, 1.0, 1.0);
uniform float fresnel_power : hint_range(1.0, 6.0) = 2.6;
uniform float aura_strength : hint_range(0.5, 8.0) = 3.2;

float hash(vec2 p) {
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453123);
}

float noise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(
        mix(hash(i + vec2(0.0, 0.0)), hash(i + vec2(1.0, 0.0)), u.x),
        mix(hash(i + vec2(0.0, 1.0)), hash(i + vec2(1.0, 1.0)), u.x),
        u.y
    );
}

void vertex() {
    float wave = sin(TIME * 3.5 + VERTEX.y * 5.0 + VERTEX.x * 4.0) * 0.008;
    VERTEX += NORMAL * wave;
}

void fragment() {
    float ndotv = clamp(dot(NORMAL, VIEW), 0.0, 1.0);
    float fresnel = pow(1.0 - ndotv, fresnel_power);

    vec2 smoke_uv = vec2(UV.x * 4.0, UV.y * 4.0 - TIME * 1.15);
    float wisp = noise(smoke_uv * 2.5) * 0.6 + noise(smoke_uv * 5.0 + vec2(TIME * 0.4, 0.0)) * 0.4;

    ALBEDO = core_color.rgb;
    ROUGHNESS = 0.25;
    METALLIC = 0.15;

    vec3 rim = mix(aura_color.rgb, accent_color.rgb, smoothstep(0.55, 0.92, wisp));
    EMISSION = rim * fresnel * aura_strength * (0.75 + 0.55 * wisp);
}
