uniform float u_strength;

void fragment() {
    vec2 p = TEXCOORD * 2.0 - 1.0;
    float vignette = 1.0 - smoothstep(0.20, 1.35, dot(p, p));
    vec3 color = SampleColor(TEXCOORD);
    COLOR = mix(color, color * vignette, clamp(u_strength, 0.0, 1.0));
}
