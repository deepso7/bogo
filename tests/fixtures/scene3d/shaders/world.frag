layout(location = 0) in vec3 at;
layout(location = 1) in vec3 facing;
layout(location = 2) in vec2 texel;
layout(location = 3) in vec4 color;
layout(std140, binding = 1) uniform Thing { mat4 model; vec4 tint; };
layout(binding = 0) uniform sampler2D detail;
layout(binding = 1) uniform sampler2DShadow shade;
layout(location = 0) out vec4 result;

float sunlight(vec3 n) {
    vec4 s = shadow * vec4(at + n * 0.06, 1.0);
    if (abs(s.x - 0.5) > 0.49 || abs(s.y - 0.5) > 0.49) return 1.0;
    float sum = 0.0;
    for (int i = 0; i < 4; i++) {
        vec2 o = vec2(float(i & 1) - 0.5, float(i >> 1) - 0.5) * 1.3 / 1024.0;
        sum += texture(shade, vec3(s.xy + o, s.z - 0.0012));
    }
    return sum * 0.25;
}

void main() {
    if (at.y < sun.w) discard;
    vec3 n = normalize(facing), view_ray = at - eye.xyz;
    float far = length(view_ray);
    view_ray /= far;
    // Each material has a channel of its own: grass, masonry, foliage. The last one is broad noise.
    vec4 d = texture(detail, texel);
    float broad = texture(detail, at.xz * 0.045).a;
    int kind = int(color.a * 255.0 + 0.5);
    float grain = kind == 0 ? d.r : kind == 1 ? d.g : d.b;
    vec3 base = color.rgb * color.rgb * (0.45 + 0.95 * grain) * (0.7 + 0.6 * broad);

    float direct = max(dot(n, sun.xyz), 0.0);
    if (direct > 0.0) direct *= sunlight(n);
    vec3 lit = mix(below.rgb, above.rgb, n.y * 0.5 + 0.5) + sun_color.rgb * direct;
    // Leaves and grass let some light through.
    if (kind != 1) lit += sun_color.rgb * 0.10 * max(dot(view_ray, sun.xyz), 0.0);
    for (int i = 0; i < 6; i++) {
        vec3 to = light[i].xyz - at;
        float near = dot(to, to);
        lit += light_color[i].rgb * light[i].w * max(dot(n, to * inversesqrt(near)) * 0.8 + 0.2, 0.0) / (0.35 + near);
    }
    vec3 c = base * lit + tint.rgb;
    float rim = pow(1.0 - max(dot(n, -view_ray), 0.0), 4.0);
    c += rim * 0.10 * sun_color.rgb * max(dot(view_ray, sun.xyz), 0.0);
    // Wet sand and stone at the waterline.
    c *= mix(0.55, 1.0, smoothstep(0.0, 0.28, at.y));
    float hidden = 1.0 - exp(-far * fog.w * exp(-max(at.y, 0.0) * 0.18));
    result = vec4(mix(c, sky_color(normalize(vec3(view_ray.x, 0.04, view_ray.z))) * fog.rgb, hidden), 1.0);
}
