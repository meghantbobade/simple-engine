#pragma usage opaque

uniform float u_cutoff = 0.0;
uniform float u_edge_width = 0.08;
uniform vec3 u_edge_color = vec3(1.0, 0.35, 0.04);

float dither_hash(vec3 p) {
    return fract(sin(dot(floor(p * 31.0), vec3(12.9898, 78.233, 37.719))) * 43758.5453);
}

void fragment() {
    float noise = dither_hash(POSITION);
    if (noise < clamp(u_cutoff, 0.0, 0.98)) discard;
    float edge = 1.0 - smoothstep(u_cutoff, u_cutoff + max(u_edge_width, 0.001), noise);
    EMISSION += u_edge_color * edge;
}
