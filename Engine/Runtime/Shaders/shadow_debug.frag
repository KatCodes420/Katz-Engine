#version 450

layout(location = 0) in vec2 inUv;

struct PointLight
{
    vec4 positionRange;
    vec4 colorIntensity;
    vec4 attenuation;
};

struct SpotLight
{
    vec4 positionRange;
    vec4 directionOuterCos;
    vec4 colorIntensity;
    vec4 attenuationInnerCos;
};

layout(set = 0, binding = 0, std140) uniform LightingBlock
{
    vec4 lightDirection;
    vec4 lightColorIntensity;
    vec4 surfaceResponse;
    PointLight pointLights[4];
    SpotLight spotLights[4];
    vec4 shadowDebugSettings;
} lightingData;

layout(set = 1, binding = 0) uniform texture2D directionalCascade0Depth;
layout(set = 1, binding = 1) uniform texture2D pointShadowPositiveXDepth;
layout(set = 1, binding = 2) uniform texture2D pointShadowNegativeXDepth;
layout(set = 1, binding = 3) uniform texture2D pointShadowPositiveYDepth;
layout(set = 1, binding = 4) uniform texture2D pointShadowNegativeYDepth;
layout(set = 1, binding = 5) uniform texture2D pointShadowPositiveZDepth;
layout(set = 1, binding = 6) uniform texture2D pointShadowNegativeZDepth;
layout(set = 1, binding = 7) uniform sampler shadowDepthSampler;
layout(set = 1, binding = 8) uniform texture2D spotShadowDepthTexture;
layout(set = 1, binding = 9) uniform texture2D directionalCascade1Depth;
layout(set = 1, binding = 10) uniform texture2D directionalCascade2Depth;

layout(location = 0) out vec4 outColor;

float ReadDepth(int index, vec2 uv)
{
    if (index == 0) return texture(sampler2D(pointShadowPositiveXDepth, shadowDepthSampler), uv).r;
    if (index == 1) return texture(sampler2D(pointShadowNegativeXDepth, shadowDepthSampler), uv).r;
    if (index == 2) return texture(sampler2D(pointShadowPositiveYDepth, shadowDepthSampler), uv).r;
    if (index == 3) return texture(sampler2D(pointShadowNegativeYDepth, shadowDepthSampler), uv).r;
    if (index == 4) return texture(sampler2D(pointShadowPositiveZDepth, shadowDepthSampler), uv).r;
    if (index == 5) return texture(sampler2D(pointShadowNegativeZDepth, shadowDepthSampler), uv).r;
    if (index == 6) return texture(sampler2D(directionalCascade0Depth, shadowDepthSampler), uv).r;
    if (index == 7) return texture(sampler2D(directionalCascade1Depth, shadowDepthSampler), uv).r;
    if (index == 8) return texture(sampler2D(directionalCascade2Depth, shadowDepthSampler), uv).r;
    return texture(sampler2D(spotShadowDepthTexture, shadowDepthSampler), uv).r;
}

void main()
{
    int index = clamp(int(lightingData.shadowDebugSettings.y + 0.5), 0, 9);
    float depth = ReadDepth(index, inUv);
    vec3 color = vec3(pow(clamp(depth, 0.0, 1.0), 0.75));

    float edge = min(min(inUv.x, inUv.y), min(1.0 - inUv.x, 1.0 - inUv.y));
    if (edge < 0.018)
    {
        color = lightingData.shadowDebugSettings.z > 0.5
            ? vec3(0.10, 1.0, 0.20)
            : lightingData.shadowDebugSettings.w > 0.5
                ? vec3(1.0, 0.65, 0.08)
                : vec3(1.0, 0.12, 0.12);
    }

    outColor = vec4(color, 1.0);
}
