#version 440

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float texelStepX;
    vec4 weights;
    vec4 offsets;
};

layout(binding = 1) uniform sampler2D source;

void main() {
    float dx1 = offsets.y * texelStepX;
    float dx2 = offsets.z * texelStepX;
    float dx3 = offsets.w * texelStepX;

    float a = texture(source, qt_TexCoord0).a * weights.x;
    a += (texture(source, vec2(qt_TexCoord0.x - dx1, qt_TexCoord0.y)).a +
          texture(source, vec2(qt_TexCoord0.x + dx1, qt_TexCoord0.y)).a) * weights.y;
    a += (texture(source, vec2(qt_TexCoord0.x - dx2, qt_TexCoord0.y)).a +
          texture(source, vec2(qt_TexCoord0.x + dx2, qt_TexCoord0.y)).a) * weights.z;
    a += (texture(source, vec2(qt_TexCoord0.x - dx3, qt_TexCoord0.y)).a +
          texture(source, vec2(qt_TexCoord0.x + dx3, qt_TexCoord0.y)).a) * weights.w;

    float ca = clamp(a, 0.0, 1.0) * qt_Opacity;
    fragColor = vec4(ca, ca, ca, ca);
}
