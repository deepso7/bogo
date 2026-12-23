// What every shader of a view can read. struct frame in main.c.
layout(std140, binding = 0) uniform Frame {
    mat4 view;         // world to clip space
    mat4 shadow;       // world to shadow map
    vec4 eye;          // w: time in seconds
    vec4 sun;          // towards it. w: only what is above this height is drawn
    vec4 sun_color;
    vec4 above;        // light from the sky and from the ground
    vec4 below;
    vec4 fog;          // w: how thick
    vec4 right, up, forward;  // of the camera, scaled to the edges of the picture
    vec4 light[6];     // w: strength
    vec4 light_color[6];
};

// The same colour in each direction for the sky, the fog and the water.
vec3 sky_color(vec3 d) {
    float h = max(d.y, 0.0), toward = max(dot(d, sun.xyz), 0.0);
    vec3 c = mix(vec3(0.95, 0.42, 0.24), vec3(0.30, 0.20, 0.38), smoothstep(0.0, 0.22, h));
    c = mix(c, vec3(0.035, 0.07, 0.19), smoothstep(0.12, 0.65, h));
    c = mix(c * vec3(0.42, 0.42, 0.62), c, 0.35 + 0.65 * smoothstep(-0.2, 1.0, dot(d, sun.xyz)));
    return c + sun_color.rgb * (0.10 * pow(toward, 8.0) + 0.32 * pow(toward, 90.0));
}
