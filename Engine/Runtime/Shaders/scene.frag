#version 450
#extension GL_GOOGLE_include_directive : require
#include "shadow_cascade_debug.glsl"

layout(location = 0) in vec3 inColor;
layout(location = 1) in vec3 inWorldNormal;
layout(location = 2) in vec3 inWorldPosition;
layout(location = 3) in float inViewDepth;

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

layout(set = 2, binding = 0, std140) uniform LightingBlock
{
    vec4 lightDirection;
    vec4 lightColorIntensity;
    vec4 surfaceResponse;
    PointLight pointLights[4];
    SpotLight spotLights[4];
    vec4 shadowDebugSettings;
} lightingData;

layout(set = 3, binding = 0, std140) uniform ShadowCameraBlock
{
    mat4 directionalLightViewProjection[3];
    vec4 directionalCascadeSplits;
    vec4 pointLightPositionRange;
    mat4 pointLightViewProjection[6];
    mat4 spotLightViewProjection;
    vec4 spotLightPositionRange;
} shadowData;

layout(set = 4, binding = 0) uniform texture2D shadowDepthTexture;
layout(set = 4, binding = 1) uniform texture2D pointShadowPositiveXDepth;
layout(set = 4, binding = 2) uniform texture2D pointShadowNegativeXDepth;
layout(set = 4, binding = 3) uniform texture2D pointShadowPositiveYDepth;
layout(set = 4, binding = 4) uniform texture2D pointShadowNegativeYDepth;
layout(set = 4, binding = 5) uniform texture2D pointShadowPositiveZDepth;
layout(set = 4, binding = 6) uniform texture2D pointShadowNegativeZDepth;
layout(set = 4, binding = 7) uniform sampler shadowDepthSampler;
layout(set = 4, binding = 8) uniform texture2D spotShadowDepthTexture;
layout(set = 4, binding = 9) uniform texture2D directionalCascade1Depth;
layout(set = 4, binding = 10) uniform texture2D directionalCascade2Depth;

layout(location = 0) out vec4 outColor;

float SampleDirectionalShadowDepth(int cascade, vec2 uv)
{
    if (cascade == 0)
    {
        return texture(
            sampler2D(shadowDepthTexture, shadowDepthSampler),
            uv
        ).r;
    }

    if (cascade == 1)
    {
        return texture(
            sampler2D(directionalCascade1Depth, shadowDepthSampler),
            uv
        ).r;
    }

    return texture(
        sampler2D(directionalCascade2Depth, shadowDepthSampler),
        uv
    ).r;
}

float CalculateDirectionalShadowVisibilityForCascade(
    vec3 normal,
    int cascade
)
{
    vec4 lightClip =
        shadowData.directionalLightViewProjection[cascade] *
        vec4(inWorldPosition, 1.0);

    if (lightClip.w <= 0.0001)
    {
        return 1.0;
    }

    vec3 projected = lightClip.xyz / lightClip.w;
    vec2 shadowUv = vec2(projected.x, -projected.y) * 0.5 + 0.5;

    if (projected.z <= 0.0 ||
        projected.z >= 1.0 ||
        any(lessThan(shadowUv, vec2(0.0))) ||
        any(greaterThan(shadowUv, vec2(1.0))))
    {
        return 1.0;
    }

    ivec2 shadowSize = textureSize(
        sampler2D(shadowDepthTexture, shadowDepthSampler),
        0
    );
    vec2 texelSize = 1.0 / vec2(shadowSize);

    float normalLightDot = max(
        dot(normal, normalize(lightingData.lightDirection.xyz)),
        0.0
    );

    float bias = max(
        0.0010 * (1.0 - normalLightDot),
        0.0002
    );

    float visibility = 0.0;
    float totalWeight = 0.0;

    for (int y = -1; y <= 1; ++y)
    {
        for (int x = -1; x <= 1; ++x)
        {
            float weightX = x == 0 ? 2.0 : 1.0;
            float weightY = y == 0 ? 2.0 : 1.0;
            float sampleWeight = weightX * weightY;

            vec2 sampleUv = shadowUv +
                vec2(float(x), float(y)) * texelSize * 1.25;

            float closestDepth = SampleDirectionalShadowDepth(
                cascade,
                sampleUv
            );

            float sampleVisibility =
                projected.z - bias <= closestDepth ? 1.0 : 0.0;

            visibility += sampleVisibility * sampleWeight;
            totalWeight += sampleWeight;
        }
    }

    return visibility / totalWeight;
}

float CalculateDirectionalShadowVisibility(vec3 normal)
{
    float firstSplit = shadowData.directionalCascadeSplits.x;
    float secondSplit = shadowData.directionalCascadeSplits.y;
    float farDistance = shadowData.directionalCascadeSplits.z;

    if (inViewDepth > farDistance)
    {
        return 1.0;
    }

    float blendFraction = shadowData.directionalCascadeSplits.w;
    float firstBlendWidth = firstSplit * blendFraction;
    float secondBlendWidth = secondSplit * blendFraction;

    if (inViewDepth < firstSplit - firstBlendWidth)
    {
        return CalculateDirectionalShadowVisibilityForCascade(normal, 0);
    }

    if (inViewDepth < firstSplit + firstBlendWidth)
    {
        float nearVisibility =
            CalculateDirectionalShadowVisibilityForCascade(normal, 0);
        float farVisibility =
            CalculateDirectionalShadowVisibilityForCascade(normal, 1);

        float blend = smoothstep(
            firstSplit - firstBlendWidth,
            firstSplit + firstBlendWidth,
            inViewDepth
        );

        return mix(nearVisibility, farVisibility, blend);
    }

    if (inViewDepth < secondSplit - secondBlendWidth)
    {
        return CalculateDirectionalShadowVisibilityForCascade(normal, 1);
    }

    if (inViewDepth < secondSplit + secondBlendWidth)
    {
        float nearVisibility =
            CalculateDirectionalShadowVisibilityForCascade(normal, 1);
        float farVisibility =
            CalculateDirectionalShadowVisibilityForCascade(normal, 2);

        float blend = smoothstep(
            secondSplit - secondBlendWidth,
            secondSplit + secondBlendWidth,
            inViewDepth
        );

        return mix(nearVisibility, farVisibility, blend);
    }

    return CalculateDirectionalShadowVisibilityForCascade(normal, 2);
}

float SamplePointShadowDepth(int face, vec2 uv)
{
    if (face == 0)
    {
        return texture(
            sampler2D(pointShadowPositiveXDepth, shadowDepthSampler),
            uv
        ).r;
    }

    if (face == 1)
    {
        return texture(
            sampler2D(pointShadowNegativeXDepth, shadowDepthSampler),
            uv
        ).r;
    }

    if (face == 2)
    {
        return texture(
            sampler2D(pointShadowPositiveYDepth, shadowDepthSampler),
            uv
        ).r;
    }

    if (face == 3)
    {
        return texture(
            sampler2D(pointShadowNegativeYDepth, shadowDepthSampler),
            uv
        ).r;
    }

    if (face == 4)
    {
        return texture(
            sampler2D(pointShadowPositiveZDepth, shadowDepthSampler),
            uv
        ).r;
    }

    return texture(
        sampler2D(pointShadowNegativeZDepth, shadowDepthSampler),
        uv
    ).r;
}

float CalculatePointShadowVisibility(vec3 normal)
{
    vec3 lightToFragment =
        inWorldPosition - shadowData.pointLightPositionRange.xyz;

    float fragmentDistance = length(lightToFragment);
    float lightRange = shadowData.pointLightPositionRange.w;

    if (fragmentDistance <= 0.0001 ||
        fragmentDistance >= lightRange)
    {
        return 1.0;
    }

    vec3 absoluteDirection = abs(lightToFragment);
    int face = 0;

    if (absoluteDirection.x >= absoluteDirection.y &&
        absoluteDirection.x >= absoluteDirection.z)
    {
        face = lightToFragment.x >= 0.0 ? 0 : 1;
    }
    else if (absoluteDirection.y >= absoluteDirection.z)
    {
        face = lightToFragment.y >= 0.0 ? 2 : 3;
    }
    else
    {
        face = lightToFragment.z >= 0.0 ? 4 : 5;
    }

    vec4 lightClip =
        shadowData.pointLightViewProjection[face] *
        vec4(inWorldPosition, 1.0);

    if (lightClip.w <= 0.0001)
    {
        return 1.0;
    }

    vec3 projected = lightClip.xyz / lightClip.w;
    vec2 shadowUv = vec2(projected.x, -projected.y) * 0.5 + 0.5;

    if (projected.z <= 0.0 ||
        projected.z >= 1.0 ||
        any(lessThan(shadowUv, vec2(0.0))) ||
        any(greaterThan(shadowUv, vec2(1.0))))
    {
        return 1.0;
    }

    vec3 directionToLight = normalize(-lightToFragment);
    float normalLightDot = max(dot(normal, directionToLight), 0.0);

    float bias = max(
        0.0012 * (1.0 - normalLightDot),
        0.00025
    );

    // All six faces for the active point light share one resolution.
    ivec2 pointShadowSize = textureSize(
        sampler2D(pointShadowPositiveXDepth, shadowDepthSampler),
        0
    );
    vec2 texelSize = 1.0 / vec2(pointShadowSize);
    float visibility = 0.0;
    float totalWeight = 0.0;

    for (int y = -1; y <= 1; ++y)
    {
        for (int x = -1; x <= 1; ++x)
        {
            float weightX = x == 0 ? 2.0 : 1.0;
            float weightY = y == 0 ? 2.0 : 1.0;
            float sampleWeight = weightX * weightY;

            vec2 sampleUv = shadowUv +
                vec2(float(x), float(y)) * texelSize * 1.25;

            float closestDepth = SamplePointShadowDepth(
                face,
                sampleUv
            );

            float sampleVisibility =
                projected.z - bias <= closestDepth ? 1.0 : 0.0;

            visibility += sampleVisibility * sampleWeight;
            totalWeight += sampleWeight;
        }
    }

    return visibility / totalWeight;
}

float CalculateSpotShadowVisibility(vec3 normal)
{
    vec4 lightClip =
        shadowData.spotLightViewProjection *
        vec4(inWorldPosition, 1.0);

    if (lightClip.w <= 0.0001)
    {
        return 1.0;
    }

    vec3 projected = lightClip.xyz / lightClip.w;
    vec2 shadowUv = vec2(projected.x, -projected.y) * 0.5 + 0.5;

    if (projected.z <= 0.0 ||
        projected.z >= 1.0 ||
        any(lessThan(shadowUv, vec2(0.0))) ||
        any(greaterThan(shadowUv, vec2(1.0))))
    {
        return 1.0;
    }

    ivec2 shadowSize = textureSize(
        sampler2D(spotShadowDepthTexture, shadowDepthSampler),
        0
    );
    vec2 texelSize = 1.0 / vec2(shadowSize);

    vec3 directionToLight = normalize(
        shadowData.spotLightPositionRange.xyz - inWorldPosition
    );

    float normalLightDot = max(
        dot(normal, directionToLight),
        0.0
    );

    float bias = max(
        0.0012 * (1.0 - normalLightDot),
        0.00025
    );

    float visibility = 0.0;
    float totalWeight = 0.0;

    for (int y = -1; y <= 1; ++y)
    {
        for (int x = -1; x <= 1; ++x)
        {
            float weightX = x == 0 ? 2.0 : 1.0;
            float weightY = y == 0 ? 2.0 : 1.0;
            float sampleWeight = weightX * weightY;

            vec2 sampleUv = shadowUv +
                vec2(float(x), float(y)) * texelSize * 1.25;

            float closestDepth = texture(
                sampler2D(spotShadowDepthTexture, shadowDepthSampler),
                sampleUv
            ).r;

            float sampleVisibility =
                projected.z - bias <= closestDepth ? 1.0 : 0.0;

            visibility += sampleVisibility * sampleWeight;
            totalWeight += sampleWeight;
        }
    }

    return visibility / totalWeight;
}


void main()
{
    if (lightingData.shadowDebugSettings.x > 0.5)
    {
        outColor = vec4(GetDirectionalCascadeDebugColor(inViewDepth, shadowData.directionalCascadeSplits), 1.0);
        return;
    }

    vec3 normal = normalize(inWorldNormal);
    vec3 lightDirection = normalize(lightingData.lightDirection.xyz);

    float directionalDiffuse = max(dot(normal, lightDirection), 0.0);

    float ambientStrength = lightingData.surfaceResponse.x;
    float diffuseStrength = lightingData.surfaceResponse.y;
    float directionalIntensity = lightingData.lightColorIntensity.w;

    vec3 ambientLighting = vec3(ambientStrength);

    float directionalShadow =
        CalculateDirectionalShadowVisibility(normal);

    vec3 directionalLighting =
        lightingData.lightColorIntensity.rgb *
        (
            directionalDiffuse *
            diffuseStrength *
            directionalIntensity *
            directionalShadow
        );

    vec3 pointLighting = vec3(0.0);
    int pointLightCount = clamp(
        int(lightingData.surfaceResponse.z),
        0,
        4
    );

    for (int index = 0; index < pointLightCount; ++index)
    {
        PointLight light = lightingData.pointLights[index];

        vec3 toLight = light.positionRange.xyz - inWorldPosition;
        float distanceToLight = length(toLight);
        float lightRange = light.positionRange.w;

        if (distanceToLight <= 0.0001 || distanceToLight >= lightRange)
        {
            continue;
        }

        vec3 directionToLight = toLight / distanceToLight;

        float diffuse = max(dot(normal, directionToLight), 0.0);

        float attenuationDenominator = dot(
            light.attenuation.xyz,
            vec3(
                1.0,
                distanceToLight,
                distanceToLight * distanceToLight
            )
        );

        float attenuation =
            1.0 / max(attenuationDenominator, 0.0001);

        // Fade smoothly near the configured range boundary.
        float rangeFade = 1.0 - smoothstep(
            lightRange * 0.80,
            lightRange,
            distanceToLight
        );

        float shadowVisibility = index == 0
            ? CalculatePointShadowVisibility(normal)
            : 1.0;

        pointLighting +=
            light.colorIntensity.rgb *
            (
                light.colorIntensity.w *
                diffuseStrength *
                diffuse *
                attenuation *
                rangeFade *
                shadowVisibility
            );
    }

    vec3 spotLighting = vec3(0.0);
    int spotLightCount = clamp(
        int(lightingData.surfaceResponse.w),
        0,
        4
    );

    for (int index = 0; index < spotLightCount; ++index)
    {
        SpotLight light = lightingData.spotLights[index];

        vec3 toLight = light.positionRange.xyz - inWorldPosition;
        float distanceToLight = length(toLight);
        float lightRange = light.positionRange.w;

        if (distanceToLight <= 0.0001 || distanceToLight >= lightRange)
        {
            continue;
        }

        vec3 directionToLight = toLight / distanceToLight;
        vec3 spotDirection = normalize(light.directionOuterCos.xyz);

        // The spotlight direction points away from the light source.
        float coneCosine = dot(spotDirection, -directionToLight);
        float outerConeCos = light.directionOuterCos.w;
        float innerConeCos = light.attenuationInnerCos.w;

        if (coneCosine <= outerConeCos)
        {
            continue;
        }

        float coneFade = smoothstep(
            outerConeCos,
            innerConeCos,
            coneCosine
        );

        float diffuse = max(dot(normal, directionToLight), 0.0);

        float attenuationDenominator = dot(
            light.attenuationInnerCos.xyz,
            vec3(
                1.0,
                distanceToLight,
                distanceToLight * distanceToLight
            )
        );

        float attenuation =
            1.0 / max(attenuationDenominator, 0.0001);

        // Fade smoothly near the configured range boundary.
        float rangeFade = 1.0 - smoothstep(
            lightRange * 0.80,
            lightRange,
            distanceToLight
        );

        float shadowVisibility = index == 0
            ? CalculateSpotShadowVisibility(normal)
            : 1.0;

        spotLighting +=
            light.colorIntensity.rgb *
            (
                light.colorIntensity.w *
                diffuseStrength *
                diffuse *
                attenuation *
                coneFade *
                rangeFade *
                shadowVisibility
            );
    }

    vec3 illumination =
        ambientLighting +
        directionalLighting +
        pointLighting +
        spotLighting;

    outColor = vec4(inColor * illumination, 1.0);
}
