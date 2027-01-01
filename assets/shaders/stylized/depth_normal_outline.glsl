uniform float u_depth_threshold = 0.025;
uniform float u_normal_threshold = 0.18;
uniform float u_width = 1.0;
uniform vec3 u_line_color = vec3(0.055, 0.035, 0.08);

void fragment() {
    vec2 px = TEXEL_SIZE * max(u_width, 1.0);
    float depth = SampleDepth(TEXCOORD);
    float dx = abs(depth - SampleDepth(TEXCOORD + vec2(px.x, 0.0)));
    float dy = abs(depth - SampleDepth(TEXCOORD + vec2(0.0, px.y)));
    vec3 n = SampleNormal(TEXCOORD);
    vec3 nx = SampleNormal(TEXCOORD + vec2(px.x, 0.0));
    vec3 ny = SampleNormal(TEXCOORD + vec2(0.0, px.y));
    float edge = max(step(u_depth_threshold, max(dx, dy)), step(u_normal_threshold, max(length(n - nx), length(n - ny))));
    COLOR = mix(SampleColor(TEXCOORD), u_line_color, edge);
}
