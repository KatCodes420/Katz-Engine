#version 450
#extension GL_GOOGLE_include_directive : require

#include "shadow_cascade_debug.glsl"

layout(set = 0, binding = 0, std140) uniform CascadeDebugTestBlock
{
    vec4 cascadeSplits;
    vec4 testSettings;
} cascadeTestData;

layout(location = 0) out vec4 outColor;

void main()
{
    vec3 color = GetDirectionalCascadeDebugColor(
        cascadeTestData.testSettings.x,
        cascadeTestData.cascadeSplits
    );

    outColor = vec4(color, 1.0);
}
