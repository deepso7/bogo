#version 450
// A lantern over the sea at night. `place` is the lantern's place, the time and how bright it burns.
layout(push_constant) uniform Push { vec4 place; float depth; } push;
layout(set = 0, binding = 0) uniform sampler2D picture;
layout(location = 0) in vec2 at;
layout(location = 0) out vec4 color;

vec3 sky(vec2 p) {
    vec3 high = vec3(0.02, 0.03, 0.10), low = vec3(0.42, 0.20, 0.24);
    vec3 c = mix(high, low, pow(clamp(p.y / 0.62, 0.0, 1.0), 2.5));
    vec2 cell = floor(p * vec2(96.0, 54.0));
    float chance = fract(sin(dot(cell, vec2(12.9898, 78.233))) * 43758.5453);
    vec2 inside = fract(p * vec2(96.0, 54.0)) - 0.5;
    float star = step(0.985, chance) * smoothstep(0.25, 0.0, length(inside)) * (0.7 + 0.3 * sin(push.place.z * 3.0 + chance * 900.0));
    vec2 d = (p - push.place.xy) * vec2(16.0 / 9.0, 1.0);
    float glow = 0.012 / (dot(d, d) + 0.004);
    return c + star * (1.0 - p.y / 0.62) + glow * vec3(1.0, 0.55, 0.22) * push.place.w;
}

void main() {
    float shore = 0.62;
    vec2 p = at;
    float deep = max(p.y - shore, 0.0) / (1.0 - shore);
    if (p.y > shore) {
        float wave = sin(60.0 / (deep + 0.12) + push.place.z * 2.0) + 0.5 * sin(p.x * 40.0 + 23.0 / (deep + 0.1) - push.place.z);
        p = vec2(p.x + wave * 0.006 * (0.3 + deep), shore - deep * shore * 0.95);
    }
    vec3 c = sky(p);
    if (at.y > shore) c = mix(c * vec3(0.55, 0.65, 0.8), vec3(0.01, 0.03, 0.06), deep * 0.7);
    // The texture is a faint pattern, like paper.
    c *= 0.94 + 0.06 * texture(picture, at * vec2(60.0, 34.0)).r;
    color = vec4(c, 1.0);
}
