#version 450

layout(location = 0) in vec3 inColor;
layout(location = 1) in vec3 inWorldNormal;

layout(location = 0) out vec4 outColor;

void main()
{
    // Direction from the surface toward the light source.
    const vec3 lightDirection =
        normalize(vec3(-0.45, 0.80, 0.60));

    const float ambientStrength = 0.22;

    float diffuse = max(
        dot(normalize(inWorldNormal), lightDirection),
        0.0
    );

    float illumination =
        ambientStrength +
        (1.0 - ambientStrength) * diffuse;

    outColor = vec4(inColor * illumination, 1.0);
}
