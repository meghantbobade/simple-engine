#pragma usage opaque

uniform float u_gain = 1.0;

void fragment() {
    ALBEDO *= u_gain;
}
