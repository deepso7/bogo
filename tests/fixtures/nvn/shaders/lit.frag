layout(location = 0) in vec3 facing;
layout(location = 1) in vec2 spot;

// The program's own constants, which come with the code.
layout(std140, binding = 0) uniform Constants { vec4 ambient; };
// NVN's uniform slot 0: where the light comes from.
layout(std140, binding = 2) uniform Light { vec4 toward; };
// NVN's texture slot 0.
layout(binding = 0) uniform sampler2D picture;

layout(location = 0) out vec4 color;

void main() {
    float light = max(dot(normalize(facing), toward.xyz), 0.0);
    color = vec4(texture(picture, spot).rgb * (ambient.rgb + light), 1.0);
}
