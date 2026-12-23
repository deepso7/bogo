#version 430
layout(location = 0) in vec2 corner;
layout(location = 1) in vec4 box;
layout(location = 0) out vec4 shade;
void main() {
    gl_Position = vec4(corner * box.zw + box.xy, 0.0, 1.0);
    shade = vec4(float(gl_InstanceID) / 255.0, box.x, 0.0, 1.0);
}
