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

void main()
{
    mat4 model = objectData.model;

    gl_Position =
        cameraData.viewProjection *
        model *
        vec4(inPosition, 1.0);

    mat3 normalMatrix = transpose(inverse(mat3(model)));
    outWorldNormal = normalize(normalMatrix * inNormal);
    outColor = inColor;
}
