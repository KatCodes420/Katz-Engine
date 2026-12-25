#version 450

layout(location = 0) in vec3 inPosition;

layout(set = 0, binding = 0, std140) uniform CameraBlock
{
    mat4 viewProjection;
    vec4 cameraPosition;
} cameraData;

layout(set = 1, binding = 0, std140) uniform ObjectBlock
{
    mat4 model;
} objectData;

void main()
{
    gl_Position =
        cameraData.viewProjection *
        objectData.model *
        vec4(inPosition, 1.0);
}
