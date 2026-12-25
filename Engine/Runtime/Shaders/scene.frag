#version 450

layout(location = 0) in vec3 inColor;
layout(location = 1) in vec3 inWorldNormal;

layout(set = 2, binding = 0, std140) uniform LightingBlock
{
    vec4 lightDirection;
    vec4 lightColorIntensity;
    vec4 surfaceResponse;
} lightingData;

layout(location = 0) out vec4 outColor;

void main()
{
    vec3 normal = normalize(inWorldNormal);
    vec3 lightDirection = normalize(lightingData.lightDirection.xyz);

    float diffuse = max(dot(normal, lightDirection), 0.0);

    float ambientStrength = lightingData.surfaceResponse.x;
    float diffuseStrength = lightingData.surfaceResponse.y;
    float lightIntensity = lightingData.lightColorIntensity.w;

    vec3 ambientLighting = vec3(ambientStrength);
    vec3 diffuseLighting =
        lightingData.lightColorIntensity.rgb *
        (diffuse * diffuseStrength * lightIntensity);

    vec3 illumination = ambientLighting + diffuseLighting;

    outColor = vec4(inColor * illumination, 1.0);
}
