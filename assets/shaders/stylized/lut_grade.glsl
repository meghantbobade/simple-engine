uniform sampler2D u_lut;
uniform float u_strength = 1.0;
uniform float u_lut_size = 16.0;

vec3 grade_lut(vec3 color) {
    float size = max(u_lut_size, 2.0);
    vec3 c = clamp(color, 0.0, 1.0) * (size - 1.0);
    float b0 = floor(c.b);
    float b1 = min(b0 + 1.0, size - 1.0);
    vec2 uv0 = (vec2(b0 * size + c.r, c.g) + 0.5) / vec2(size * size, size);
    vec2 uv1 = (vec2(b1 * size + c.r, c.g) + 0.5) / vec2(size * size, size);
    return mix(texture(u_lut, uv0).rgb, texture(u_lut, uv1).rgb, fract(c.b));
}

void fragment() {
    vec3 source = SampleColor(TEXCOORD);
    COLOR = mix(source, grade_lut(source), clamp(u_strength, 0.0, 1.0));
}
