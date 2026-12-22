#version 450 core

layout(location = 0) in vec3 v_Color;
layout(location = 1) in vec2 v_TexCoord;
layout(location = 2) in vec3 v_WorldPosition;
layout(location = 3) in vec3 v_WorldNormal;

const uint TEX_ALBEDO = 0u;
const uint TEX_METALLIC_ROUGHNESS = 1u;
const uint TEX_NORMAL = 2u;
const uint TEX_OCCLUSION = 3u;
const uint TEX_THICKNESS = 4u;
const uint TEX_COUNT = 5u;

uniform vec4 u_AlbedoFactor;
uniform uint u_TextureFlags;

layout(binding = 0) uniform sampler2D u_Textures[TEX_COUNT];

struct Light
{
	vec3 direction;
	vec3 color;
	float intensity;
};
const int MAX_LIGHTS = 8;
uniform int u_LightCount;
uniform Light u_Lights[MAX_LIGHTS];

const float PI = 3.14159265359;

bool HasTexture(uint slot) { return (u_TextureFlags & (1u << slot)) != 0u; }

out vec4 FragColor;

void main()
{
	vec4 albedo = u_AlbedoFactor;
	if (HasTexture(TEX_ALBEDO))
		albedo *= texture(u_Textures[TEX_ALBEDO], v_TexCoord);

	albedo.rgb *= v_Color;

	vec3 normal = normalize(v_WorldNormal);
	vec3 lo = vec3(0.0);
	for (int i = 0; i < u_LightCount; ++i)
	{
		vec3 light_dir = -normalize(u_Lights[i].direction);
		float n_dot_l = max(dot(normal, light_dir), 0.0);
		vec3 radiance = u_Lights[i].color * u_Lights[i].intensity;

		lo += radiance * albedo.rgb * n_dot_l / PI;
	}
	FragColor = vec4(lo, 1.0);
}
