layout(location = 0) in vec3 place;
layout(location = 1) in vec4 normal;
layout(location = 2) in vec2 spot;
layout(location = 3) in vec4 paint;
layout(std140, binding = 1) uniform Thing { mat4 model; vec4 tint; };
layout(location = 0) out vec3 at;
layout(location = 1) out vec3 facing;
layout(location = 2) out vec2 texel;
layout(location = 3) out vec4 color;
void main() {
    vec4 p = model * vec4(place, 1.0);
    at = p.xyz;
    facing = mat3(model) * normal.xyz;
    texel = spot;
    color = paint;
    gl_Position = view * p;
}
