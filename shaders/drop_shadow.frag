#version 440

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float texelStepY;
    vec4 weights;
    vec4 offsets;
    vec4 shadowPremul;
};

layout(binding = 1) uniform sampler2D source;

void main() {
    float dy1 = offsets.y * texelStepY;
    float dy2 = offsets.z * texelStepY;
    float dy3 = offsets.w * texelStepY;

    float a = texture(source, qt_TexCoord0).a * weights.x;
    a += (texture(source, vec2(qt_TexCoord0.x, qt_TexCoord0.y - dy1)).a +
          texture(source, vec2(qt_TexCoord0.x, qt_TexCoord0.y + dy1)).a) * weights.y;
    a += (texture(source, vec2(qt_TexCoord0.x, qt_TexCoord0.y - dy2)).a +
          texture(source, vec2(qt_TexCoord0.x, qt_TexCoord0.y + dy2)).a) * weights.z;
    a += (texture(source, vec2(qt_TexCoord0.x, qt_TexCoord0.y - dy3)).a +
          texture(source, vec2(qt_TexCoord0.x, qt_TexCoord0.y + dy3)).a) * weights.w;

    fragColor = shadowPremul * (clamp(a, 0.0, 1.0) * qt_Opacity);
}
