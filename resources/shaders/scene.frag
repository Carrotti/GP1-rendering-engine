#version 450 core

layout(location = 0) in vec3 v_Color;
layout(location = 1) in vec2 v_TexCoord;

uniform vec4 u_AlbedoFactor;
uniform uint u_TextureFlags; // bit 0 = albedo tex flag

layout(binding = 0) uniform sampler2D u_AlbedoTexture;

out vec4 FragColor;

void main()
{
	vec4 albedo = u_AlbedoFactor;
	if ((u_TextureFlags & 0x1) != 0)
		albedo *= texture(u_AlbedoTexture, v_TexCoord);

	albedo.rgb *= v_Color;
	FragColor = albedo;
}
