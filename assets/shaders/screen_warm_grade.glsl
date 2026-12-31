uniform float u_strength;

void fragment() {
    vec3 color = SampleColor(TEXCOORD);
    vec3 warm = color * vec3(1.05, 1.0, 0.92);
    COLOR = mix(color, warm, clamp(u_strength, 0.0, 1.0));
}
