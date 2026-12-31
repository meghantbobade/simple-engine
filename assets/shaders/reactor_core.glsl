#pragma usage opaque

uniform float u_time = 0.0;
uniform float u_alert = 0.0;

void fragment() {
    float band = 0.5 + 0.5 * sin(TEXCOORD.y * 18.0 - u_time * 5.0);
    float pulse = 0.75 + 0.25 * sin(u_time * 3.2);
    vec3 safeCol = vec3(0.18, 0.85, 1.0);
    vec3 dangerCol = vec3(1.0, 0.25, 0.12);
    vec3 col = mix(safeCol, dangerCol, clamp(u_alert, 0.0, 1.0));
    ALBEDO = col * (0.35 + 0.65 * band);
    EMISSION = col * (0.85 + 0.95 * band) * pulse;
}
