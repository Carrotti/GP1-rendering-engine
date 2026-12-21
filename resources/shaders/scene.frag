#version 450 core

layout(location = 0) in vec3 v_Color;

uniform vec4 u_AlbedoFactor;

out vec4 FragColor;

void main()
{
	vec4 albedo = u_AlbedoFactor;
	albedo.rgb *= v_Color;
	FragColor = albedo;
}
