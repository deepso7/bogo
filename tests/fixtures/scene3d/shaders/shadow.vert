layout(location = 0) in vec3 place;
layout(std140, binding = 1) uniform Thing { mat4 model; vec4 tint; };
void main() {
    vec4 s = shadow * (model * vec4(place, 1.0));
    gl_Position = vec4(s.x * 2.0 - 1.0, 1.0 - s.y * 2.0, s.z, 1.0);
}
