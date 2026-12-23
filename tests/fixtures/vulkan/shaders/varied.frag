#version 450
// A shader that is a different one for each number it is made with, for the load test. A driver has
// to compile every one of them.
layout(constant_id = 0) const int KIND = 0;
layout(push_constant) uniform Push { vec4 place; float depth; } push;
layout(set = 0, binding = 0) uniform sampler2D picture;
layout(location = 0) in vec2 at;
layout(location = 0) out vec4 color;

void main() {
    vec4 c = texture(picture, at);
    for (int i = 0; i < 1 + KIND % 4; i++) {
        vec2 there = at + vec2(sin(push.place.z + float(i * KIND)), cos(float(KIND) * 0.37 + float(i))) * 0.02;
        vec4 other = texture(picture, there);
        if ((KIND >> 2 & 1) == 1) other.rgb = pow(max(other.rgb, vec3(0.001)), vec3(1.0 + float(KIND % 7) * 0.2));
        if ((KIND >> 3 & 1) == 1) other.rgb = mix(other.rgb, vec3(dot(other.rgb, vec3(0.299, 0.587, 0.114))), 0.5);
        if ((KIND >> 4 & 1) == 1) other *= smoothstep(1.0, 0.2, length(at - push.place.xy));
        c = mix(c, other, 0.3 + float(KIND % 11) * 0.05);
    }
    if ((KIND >> 5 & 1) == 1) c.rgb += fract(sin(dot(at, vec2(12.9898, 78.233)) + float(KIND)) * 43758.5453) * 0.02;
    color = c;
}
