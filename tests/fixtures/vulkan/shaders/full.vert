#version 450
// One triangle over the whole picture. `depth` is where it is, for the check of the depth bias.
layout(push_constant) uniform Push { vec4 place; float depth; } push;
layout(location = 0) out vec2 at;
void main() {
    vec2 corner = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 2.0;
    at = corner;
    gl_Position = vec4(corner * 2.0 - 1.0, push.depth, 1.0);
}
