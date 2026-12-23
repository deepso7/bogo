layout(location = 0) in vec3 at;
layout(location = 1) in vec4 seen;
layout(binding = 0) uniform sampler2D detail;
layout(binding = 1) uniform sampler2D mirror;
layout(binding = 2) uniform sampler2D heights;
layout(location = 0) out vec4 result;

vec2 slope(vec2 p, float lod) { return vec2(textureLod(detail, p, lod).a, textureLod(detail, p + vec2(0.37, 0.61), lod).a) - 0.5; }

void main() {
    vec3 view_ray = at - eye.xyz;
    float far = length(view_ray), lod = clamp(log2(far * 0.09), 0.0, 5.0), time = eye.w;
    view_ray /= far;
    vec2 wave = slope(at.xz * 0.11 + vec2(time * 0.011, time * 0.007), lod) + 0.6 * slope(at.xz * 0.27 - vec2(time * 0.017, time * 0.013), lod);
    float calm = 1.0 / (1.0 + far * 0.025);
    vec3 n = normalize(vec3(wave.x * 0.34 * calm, 1.0, wave.y * 0.34 * calm));

    vec2 screen = seen.xy / seen.w * vec2(0.5, -0.5) + 0.5;
    vec3 reflected = texture(mirror, clamp(screen + wave * 0.055 * calm, 0.002, 0.998)).rgb;
    float fresnel = 0.03 + 0.97 * pow(1.0 - max(dot(-view_ray, n), 0.0), 4.0);
    // How deep it is here, from the island's heights.
    vec2 spot = at.xz / 32.0 + 0.5;
    float ground = abs(spot.x - 0.5) < 0.495 && abs(spot.y - 0.5) < 0.495 ? texture(heights, spot).r * 5.0 - 1.5 : -1.5;
    float depth = max(-ground, 0.0);
    vec3 body = mix(vec3(0.05, 0.30, 0.30), vec3(0.008, 0.035, 0.075), smoothstep(0.0, 1.2, depth));
    vec3 c = mix(body, reflected, fresnel);
    vec3 bounce = reflect(view_ray, n);
    c += sun_color.rgb * 2.2 * pow(max(dot(bounce, sun.xyz), 0.0), 220.0);
    for (int i = 0; i < 6; i++) {
        vec3 to = light[i].xyz - at;
        float near = dot(to, to);
        c += light_color[i].rgb * light[i].w * (0.02 + 1.2 * pow(max(dot(bounce, to * inversesqrt(near)), 0.0), 60.0)) / (1.0 + near);
    }
    // Foam that comes and goes at the shore.
    float edge = depth + 0.05 * sin(time * 1.3 + at.x * 1.7 + at.z * 2.3) + wave.x * 0.12;
    c = mix(c, vec3(0.75, 0.62, 0.62), 0.55 * smoothstep(0.13, 0.03, edge) * smoothstep(-0.10, 0.01, edge));
    float hidden = 1.0 - exp(-far * fog.w);
    c = mix(c, sky_color(normalize(vec3(view_ray.x, 0.04, view_ray.z))) * fog.rgb, hidden);
    result = vec4(c, mix(0.35, 1.0, smoothstep(0.0, 0.7, depth)));
}
