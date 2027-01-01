#pragma usage opaque

uniform float u_steps = 4.0;
uniform float u_saturation = 1.15;
uniform float u_contrast = 1.05;
uniform vec3 u_tint = vec3(1.0, 0.88, 0.72);

void fragment() {
    float luma = dot(ALBEDO, vec3(0.2126, 0.7152, 0.0722));
    vec3 color = mix(vec3(luma), ALBEDO, u_saturation);
    color = (color - 0.5) * u_contrast + 0.5;
    float steps = max(u_steps, 2.0);
    color = floor(clamp(color, 0.0, 1.0) * (steps - 1.0) + 0.5) / (steps - 1.0);
    ALBEDO = color * u_tint;
}
