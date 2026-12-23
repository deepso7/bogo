#version 430
layout(location = 0) in vec3 place;
layout(location = 1) in vec2 spot;
layout(std140, binding = 0) uniform Camera { mat4 view; };
layout(location = 0) out vec2 texel;
void main() {
    gl_Position = view * vec4(place, 1.0);
    texel = spot;
}
