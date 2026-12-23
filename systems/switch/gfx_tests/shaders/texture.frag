#version 430
layout(location = 0) in vec2 texel;
layout(std140, binding = 0) uniform Look { vec4 tint; };
layout(binding = 0) uniform sampler2D picture;
layout(location = 0) out vec4 result;
void main() { result = texture(picture, texel) * tint; }
