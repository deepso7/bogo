layout(location = 0) in vec2 corner;
layout(location = 0) out vec3 at;
layout(location = 1) out vec4 seen;
void main() {
    at = vec3((corner.x * 2.0 - 1.0) * 500.0, 0.0, (corner.y * 2.0 - 1.0) * 500.0);
    seen = view * vec4(at, 1.0);
    gl_Position = seen;
}
