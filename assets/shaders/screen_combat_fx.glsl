uniform float u_vignette;
uniform float u_damage;
uniform float u_ads;

void fragment() {
    vec2 p = TEXCOORD * 2.0 - 1.0;
    float d2 = dot(p, p);
    float vig = 1.0 - smoothstep(0.28, 1.48, d2);
    vec3 col = clamp(SampleColor(TEXCOORD), vec3(0.0), vec3(4.0));
    col = mix(col * vig, col, 1.0 - clamp(u_vignette, 0.0, 1.0));
    vec3 dmgTint = vec3(1.0, 0.12, 0.08);
    float edge = smoothstep(0.25, 1.35, d2);
    col = mix(col, mix(col, dmgTint, 0.75), clamp(u_damage, 0.0, 1.0) * edge);
    vec3 adsTint = vec3(0.65, 0.92, 1.0);
    col = mix(col, col * adsTint, clamp(u_ads, 0.0, 1.0) * edge * 0.55);
    COLOR = clamp(col, vec3(0.0), vec3(1.0));
}
