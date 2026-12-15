#version 440

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec2 itemSize;
    float cornerRadius;
};

layout(binding = 1) uniform sampler2D source;

void main() {
    vec2 halfSize = itemSize * 0.5;
    float r = clamp(cornerRadius, 0.0, min(halfSize.x, halfSize.y));
    vec2 p = abs(qt_TexCoord0 * itemSize - halfSize) - (halfSize - vec2(r));
    float dist = length(max(p, vec2(0.0))) + min(max(p.x, p.y), 0.0) - r;
    float aa = max(fwidth(dist), 0.75);
    float mask = 1.0 - smoothstep(-0.5 * aa, 0.5 * aa, dist);
    fragColor = texture(source, qt_TexCoord0) * (qt_Opacity * mask);
}
