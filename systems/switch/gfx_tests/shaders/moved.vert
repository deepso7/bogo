#version 430
layout(location = 0) in vec2 corner;
layout(std140, binding = 0) uniform Draw { vec4 box; vec4 color; };
layout(location = 0) out vec4 shade;
void main() {
    gl_Position = vec4(corner * box.zw + box.xy, 0.0, 1.0);
    shade = color;
}
