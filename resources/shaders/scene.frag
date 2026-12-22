#version 450 core

layout(location = 0) in vec3 v_Color;
layout(location = 1) in vec2 v_TexCoord;

const uint TEX_ALBEDO = 0u;
const uint TEX_METALLIC_ROUGHNESS = 1u;
const uint TEX_NORMAL = 2u;
const uint TEX_OCCLUSION = 3u;
const uint TEX_THICKNESS = 4u;
const uint TEX_COUNT = 5u;

uniform vec4 u_AlbedoFactor;
uniform uint u_TextureFlags; // bit 0 = albedo tex flag

layout(binding = 0) uniform sampler2D u_Textures[TEX_COUNT];

bool HasTexture(uint slot) { return (u_TextureFlags & (1u << slot)) != 0u; }

out vec4 FragColor;

void main()
{
	vec4 albedo = u_AlbedoFactor;
	if (HasTexture(TEX_ALBEDO))
		albedo *= texture(u_Textures[TEX_ALBEDO], v_TexCoord);

	albedo.rgb *= v_Color;
	FragColor = albedo;
}
