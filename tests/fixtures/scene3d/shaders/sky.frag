layout(location = 0) in vec3 ray;
layout(binding = 0) uniform sampler2D detail;
layout(location = 0) out vec4 result;
void main() {
    vec3 d = normalize(ray);
    vec3 c = sky_color(d);
    float h = max(d.y, 0.0);
    // Clouds on a flat layer high above, lit from the sun's side.
    vec2 flat_ = d.xz / (h + 0.16);
    vec2 drift = vec2(eye.w * 0.0025, eye.w * 0.0012);
    float thick = textureLod(detail, flat_ * 0.055 + drift, 0.0).a * 0.62 + textureLod(detail, flat_ * 0.17 - drift, 0.0).a * 0.38;
    float cloud = smoothstep(0.44, 0.68, thick) * smoothstep(0.02, 0.20, h);
    float toward = max(dot(d, sun.xyz), 0.0);
    vec3 lit = mix(vec3(0.16, 0.12, 0.24), vec3(1.05, 0.46, 0.33), pow(toward, 2.0) * 0.8 + 0.2 * (1.0 - h));
    c = mix(c, lit, cloud * 0.62);
    // Stars, each in its own cell of a grid on the same layer.
    vec2 cell = flat_ * 26.0, corner = floor(cell);
    float chance = fract(sin(dot(corner, vec2(12.9898, 78.233))) * 43758.547);
    vec2 middle = cell - corner - vec2(0.3 + 0.4 * chance, 0.5);
    float twinkle = 0.7 + 0.3 * sin(eye.w * 2.0 + chance * 90.0);
    c += vec3(0.9, 0.95, 1.0) * step(0.93, chance) * smoothstep(0.16, 0.0, length(middle)) * smoothstep(0.22, 0.6, h) * (1.0 - cloud) * twinkle;
    c += sun_color.rgb * 1.6 * smoothstep(0.99925, 0.9997, dot(d, sun.xyz));
    result = vec4(c, 1.0);
}
