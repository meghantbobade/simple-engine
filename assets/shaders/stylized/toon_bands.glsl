#pragma usage opaque

uniform vec3 u_light_direction = vec3(-0.4, -1.0, -0.3);
uniform float u_steps = 4.0;
uniform float u_ambient = 0.22;

void fragment() {
    float ndl = max(dot(normalize(NORMAL), normalize(-u_light_direction)), 0.0);
    float bands = floor(ndl * max(u_steps, 1.0)) / max(u_steps - 1.0, 1.0);
    ALBEDO *= u_ambient + (1.0 - u_ambient) * clamp(bands, 0.0, 1.0);
    ROUGHNESS = 1.0;
}
