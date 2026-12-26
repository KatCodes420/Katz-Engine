vec3 GetDirectionalCascadeDebugColor(
    float viewDepth,
    vec4 cascadeSplits
)
{
    float firstSplit = cascadeSplits.x;
    float secondSplit = cascadeSplits.y;
    float farDistance = cascadeSplits.z;
    float blendFraction = cascadeSplits.w;

    float firstBlend = max(firstSplit * blendFraction, 0.001);
    float secondBlend = max(secondSplit * blendFraction, 0.001);

    const vec3 nearColor = vec3(1.0, 0.16, 0.12);
    const vec3 middleColor = vec3(0.12, 1.0, 0.25);
    const vec3 farColor = vec3(0.18, 0.38, 1.0);

    if (viewDepth < firstSplit - firstBlend)
    {
        return nearColor;
    }

    if (viewDepth < firstSplit + firstBlend)
    {
        float blend = smoothstep(
            firstSplit - firstBlend,
            firstSplit + firstBlend,
            viewDepth
        );
        return mix(nearColor, middleColor, blend);
    }

    if (viewDepth < secondSplit - secondBlend)
    {
        return middleColor;
    }

    if (viewDepth < secondSplit + secondBlend)
    {
        float blend = smoothstep(
            secondSplit - secondBlend,
            secondSplit + secondBlend,
            viewDepth
        );
        return mix(middleColor, farColor, blend);
    }

    return viewDepth > farDistance ? vec3(0.16) : farColor;
}
