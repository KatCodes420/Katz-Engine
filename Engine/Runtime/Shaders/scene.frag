#version 450

layout(location = 0) in vec3 inColor;
layout(location = 1) in vec3 inWorldNormal;
layout(location = 2) in vec3 inWorldPosition;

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
} lightingData;

layout(set = 3, binding = 0, std140) uniform ShadowCameraBlock
{
    mat4 lightViewProjection;
} shadowData;

layout(set = 4, binding = 0) uniform texture2D shadowDepthTexture;
layout(set = 4, binding = 1) uniform sampler shadowDepthSampler;

layout(location = 0) out vec4 outColor;

float CalculateDirectionalShadowVisibility(vec3 normal)
{
    vec4 lightClip = shadowData.lightViewProjection *
        vec4(inWorldPosition, 1.0);

    if (lightClip.w <= 0.0001)
    {
        return 1.0;
    }

    vec3 projected = lightClip.xyz / lightClip.w;
    vec2 shadowUv = projected.xy * 0.5 + 0.5;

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
        0.0015 * (1.0 - normalLightDot),
        0.00035
    );

    float visibility = 0.0;

    for (int y = -1; y <= 1; ++y)
    {
        for (int x = -1; x <= 1; ++x)
        {
            vec2 sampleUv = shadowUv +
                vec2(float(x), float(y)) * texelSize;

            float closestDepth = texture(
                sampler2D(shadowDepthTexture, shadowDepthSampler),
                sampleUv
            ).r;

            visibility +=
                projected.z - bias <= closestDepth ? 1.0 : 0.0;
        }
    }

    return visibility / 9.0;
}

void main()
{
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

        pointLighting +=
            light.colorIntensity.rgb *
            (
                light.colorIntensity.w *
                diffuseStrength *
                diffuse *
                attenuation *
                rangeFade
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

        spotLighting +=
            light.colorIntensity.rgb *
            (
                light.colorIntensity.w *
                diffuseStrength *
                diffuse *
                attenuation *
                coneFade *
                rangeFade
            );
    }

    vec3 illumination =
        ambientLighting +
        directionalLighting +
        pointLighting +
        spotLighting;

    outColor = vec4(inColor * illumination, 1.0);
}
