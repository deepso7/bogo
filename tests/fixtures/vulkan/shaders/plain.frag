#version 450
// The texture as it is, so that the pixels can be checked.
layout(set = 0, binding = 0) uniform sampler2D picture;
layout(location = 0) in vec2 at;
layout(location = 0) out vec4 color;
void main() { color = texture(picture, at); }
