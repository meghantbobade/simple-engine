#pragma usage opaque

uniform vec3 u_rim_color = vec3(0.15, 0.8, 1.0);
uniform vec3 u_view_position = vec3(0.0, 2.5, 6.0);
uniform float u_rim_power = 3.0;
uniform float u_rim_strength = 1.25;

void fragment() {
    vec3 view_dir = normalize(u_view_position - POSITION);
    float rim = pow(1.0 - max(dot(normalize(NORMAL), view_dir), 0.0), max(u_rim_power, 0.1));
    EMISSION += u_rim_color * rim * u_rim_strength;
}
