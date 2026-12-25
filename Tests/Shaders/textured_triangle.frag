#version 450

layout(location = 0) in vec2 inUV;
layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 0, std140) uniform TintBlock
{
    vec4 tint;
} tintData;

layout(set = 0, binding = 1) uniform texture2D sourceTexture;
layout(set = 0, binding = 2) uniform sampler sourceSampler;

void main()
{
    vec4 sampledColor = texture(
        sampler2D(sourceTexture, sourceSampler),
        inUV
    );

    outColor = sampledColor * tintData.tint;
}
