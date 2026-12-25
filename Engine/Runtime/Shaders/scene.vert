#version 450

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inColor;
layout(location = 2) in vec3 inNormal;

layout(set = 0, binding = 0, std140) uniform CameraBlock
{
    mat4 viewProjection;
    vec4 cameraPosition;
} cameraData;

layout(set = 1, binding = 0, std140) uniform ObjectBlock
{
    mat4 model;
} objectData;

layout(location = 0) out vec3 outColor;
layout(location = 1) out vec3 outWorldNormal;
layout(location = 2) out vec3 outWorldPosition;
layout(location = 3) out float outViewDepth;

void main()
{
    mat4 model = objectData.model;

    vec4 worldPosition = model * vec4(inPosition, 1.0);
    gl_Position = cameraData.viewProjection * worldPosition;
    // For this perspective camera, clip-space W is positive view depth.
    outViewDepth = gl_Position.w;

    mat3 normalMatrix = transpose(inverse(mat3(model)));
    outWorldNormal = normalize(normalMatrix * inNormal);
    outWorldPosition = worldPosition.xyz;
    outColor = inColor;
}
