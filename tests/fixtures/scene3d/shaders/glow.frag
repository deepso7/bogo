layout(location = 0) in vec2 spot;
layout(location = 1) in vec4 color;
layout(location = 0) out vec4 result;
void main() {
    float far = dot(spot, spot);
    if (far > 1.0) discard;
    float soft = 1.0 - far;
    result = vec4(color.rgb * (soft * soft * soft * 0.5 + color.a * smoothstep(0.05, 0.0, far)), 1.0);
}
