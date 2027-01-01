#pragma usage opaque

uniform float u_amplitude = 0.12;
uniform float u_frequency = 2.2;
uniform float u_speed = 1.4;

void vertex() {
    float weight = clamp(POSITION.y, 0.0, 1.0);
    POSITION.x += sin(TIME * u_speed + POSITION.x * u_frequency) * u_amplitude * weight;
}
