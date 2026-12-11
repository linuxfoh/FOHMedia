#version 440

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float progress;
};

layout(binding = 1) uniform sampler2D sourceOut;
layout(binding = 2) uniform sampler2D sourceIn;

void main() {
    vec4 outColor = texture(sourceOut, qt_TexCoord0);
    vec4 inColor = texture(sourceIn, qt_TexCoord0);
    fragColor = mix(outColor, inColor, clamp(progress, 0.0, 1.0)) * qt_Opacity;
}
