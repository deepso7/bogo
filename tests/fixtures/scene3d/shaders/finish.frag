layout(location = 0) in vec2 spot;
layout(binding = 0) uniform sampler2D picture;
layout(binding = 1) uniform sampler2D bloom;
layout(location = 0) out vec4 result;
void main() {
    vec3 c = texture(picture, spot).rgb + texture(bloom, spot).rgb * 0.55;
    vec2 off = spot - 0.5;
    c *= 0.62 * (1.0 - dot(off, off) * 0.8);
    // A film-like curve: soft in the highlights, some contrast in the shadows.
    c = c * (2.51 * c + 0.03) / (c * (2.43 * c + 0.59) + 0.14);
    c = pow(clamp(c, 0.0, 1.0), vec3(1.0 / 2.2));
    // Less than one step of noise, against bands in the sky.
    float noise = fract(sin(dot(spot, vec2(1290.98, 7823.3))) * 4375.85) - 0.5;
    result = vec4(c + noise / 255.0, 1.0);
}
