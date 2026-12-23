layout(location = 0) in vec2 corner;
layout(location = 0) out vec2 spot;
void main() {
    spot = corner;
    gl_Position = vec4(corner.x * 2.0 - 1.0, 1.0 - corner.y * 2.0, 0.0, 1.0);
}
