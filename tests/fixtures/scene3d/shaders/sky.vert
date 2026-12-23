layout(location = 0) in vec2 corner;
layout(location = 0) out vec3 ray;
void main() {
    vec2 p = corner * 2.0 - 1.0;
    ray = forward.xyz + right.xyz * p.x + up.xyz * p.y;
    gl_Position = vec4(p, 1.0, 1.0);
}
