layout(location = 0) in vec2 spot;
layout(binding = 0) uniform sampler2D picture;
layout(std140, binding = 1) uniform Step { vec4 step_; };
layout(location = 0) out vec4 result;
void main() {
    vec3 c = vec3(0.0);
    for (int i = 0; i < 4; i++) c += min(texture(picture, spot + step_.xy * vec2(float(i & 1) * 2.0 - 1.0, float(i >> 1) * 2.0 - 1.0)).rgb, vec3(6.0));
    c *= 0.25;
    float most = max(c.r, max(c.g, c.b));
    result = vec4(c * smoothstep(0.75, 1.7, most), 1.0);
}
