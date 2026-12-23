layout(location = 0) in vec2 spot;
layout(binding = 0) uniform sampler2D picture;
layout(std140, binding = 1) uniform Step { vec4 step_; };
layout(location = 0) out vec4 result;
void main() {
    vec3 c = texture(picture, spot).rgb * 0.2270;
    c += (texture(picture, spot + step_.xy * 1.3846).rgb + texture(picture, spot - step_.xy * 1.3846).rgb) * 0.3162;
    c += (texture(picture, spot + step_.xy * 3.2308).rgb + texture(picture, spot - step_.xy * 3.2308).rgb) * 0.0703;
    result = vec4(c, 1.0);
}
