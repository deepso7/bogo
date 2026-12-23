layout(location = 0) in vec3 at;
layout(location = 1) in vec3 facing;
layout(location = 2) in vec2 texel;
layout(location = 3) in vec4 color;
layout(std140, binding = 1) uniform Thing { mat4 model; vec4 tint; };
layout(binding = 0) uniform sampler2D detail;
layout(location = 0) out vec4 result;
void main() {
    vec3 n = normalize(facing), view_ray = normalize(at - eye.xyz);
    float front = dot(n, -view_ray);
    if (front < 0.0) n = -n;
    float edge = pow(1.0 - abs(front), 2.5);
    vec3 bounce = reflect(view_ray, n), through = refract(view_ray, n, 0.7);
    float veins = texture(detail, texel + vec2(0.0, eye.w * 0.02)).a;
    float pulse = 0.85 + 0.15 * sin(eye.w * 1.7);
    vec3 c = tint.rgb * (0.30 + 1.5 * smoothstep(0.45, 0.85, veins)) * pulse;
    c += sky_color(vec3(bounce.x, abs(bounce.y), bounce.z)) * (0.25 + edge) + sky_color(vec3(through.x, abs(through.y), through.z)) * tint.rgb * 0.35;
    c += sun_color.rgb * 1.5 * pow(max(dot(bounce, sun.xyz), 0.0), 40.0) + tint.rgb * edge * 1.6;
    result = vec4(c, clamp(0.38 + edge * 0.6, 0.0, 1.0));
}
