layout(location = 0) in vec2 corner;
layout(location = 1) in vec4 ball;
layout(location = 2) in vec4 shine;
layout(location = 0) out vec2 spot;
layout(location = 1) out vec4 color;
void main() {
    spot = corner * 2.0 - 1.0;
    color = shine;
    vec3 p = ball.xyz + (normalize(right.xyz) * spot.x + normalize(up.xyz) * spot.y) * ball.w;
    gl_Position = view * vec4(p, 1.0);
}
