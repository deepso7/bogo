layout(location = 0) in vec3 place;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec2 at;

// NVN's uniform slot 0.
layout(std140, binding = 2) uniform Camera { mat4 camera; };

layout(location = 0) out vec3 facing;
layout(location = 1) out vec2 spot;

void main() {
    gl_Position = camera * vec4(place, 1.0);
    facing = normal;
    spot = at;
}
