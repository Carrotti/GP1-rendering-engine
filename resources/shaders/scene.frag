#version 450 core

layout(location = 0) in vec3 v_Color;
layout(location = 1) in vec2 v_TexCoord;
layout(location = 2) in vec3 v_WorldPosition;
layout(location = 3) in vec3 v_WorldNormal;
layout(location = 4) in vec3 v_WorldTangent;
layout(location = 5) in vec3 v_WorldBitangent;

const uint TEX_ALBEDO = 0u;
const uint TEX_METALLIC_ROUGHNESS = 1u;
const uint TEX_NORMAL = 2u;
const uint TEX_OCCLUSION = 3u;
const uint TEX_THICKNESS = 4u;
const uint TEX_COUNT = 5u;

uniform vec4 u_AlbedoFactor;
uniform uint u_TextureFlags;
uniform float u_MetallicFactor;
uniform float u_RoughnessFactor;
uniform float u_IOR;
uniform int u_ToneMapOperator;
uniform int u_VisualizationMode;
uniform int u_AlphaMode;
uniform float u_AlphaCutoff;

uniform vec3 u_CameraPosition;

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

float GeometrySchlickGGX(float n_dot_v, float roughness)
{
	float a = roughness + 1.0;
	float k = (a * a) / 8.0;
	return n_dot_v / (n_dot_v * (1.0 - k) + k);
}

float GeometrySmith(vec3 n, vec3 v, vec3 l, float roughness)
{
	float n_dot_v = max(dot(n, v), 0.0);
	float n_dot_l = max(dot(n, l), 0.0);
	return GeometrySchlickGGX(n_dot_v, roughness) * GeometrySchlickGGX(n_dot_l, roughness);
}

vec3 FresnelSchlick(float cos_theta, vec3 f0)
{
	return f0 + (1.0 - f0) * pow(1.0 - cos_theta, 5.0);
}

float DistributionGGX(vec3 n, vec3 h, float roughness)
{
	float a = roughness * roughness;
	float a2 = a * a;
	float n_dot_h = max(dot(n, h), 0.0);
	float d = (n_dot_h * n_dot_h) * (a2 - 1.0) + 1.0;
	return a2 / (PI * d * d);
}

vec3 TonemapReinhard(vec3 color)
{
	float lum = 0.2126 * color.r + 0.7152 * color.g + 0.0722 * color.b;
	if (lum <= 0.0) return vec3(0.0);
	float mapped = lum / (1.0 + lum);
	return color * (mapped / lum);
}

vec3 TonemapACESNarkowicz(vec3 color)
{
	const float a = 2.51;
	const float b = 0.03;
	const float c = 2.43;
	const float d = 0.59;
	const float e = 0.14;
	return clamp((color * (a * color + b)) / (color * (c * color + d) + e), 0.0, 1.0);
}

vec3 TonemapACESHill(vec3 color)
{
	vec3 aces = vec3(
		0.59719 * color.r + 0.35458 * color.g + 0.04823 * color.b,
		0.07600 * color.r + 0.90834 * color.g + 0.01566 * color.b,
		0.02840 * color.r + 0.13383 * color.g + 0.83777 * color.b);

	vec3 va = aces * (aces + 0.0245786) - 0.000090537;
	vec3 vb = aces * (0.983729 * aces + 0.4329510) + 0.238081;
	vec3 mapped = va / vb;

	return clamp(vec3(
		1.60475 * mapped.r - 0.53108 * mapped.g - 0.07367 * mapped.b,
		-0.10208 * mapped.r + 1.10813 * mapped.g - 0.00605 * mapped.b,
		-0.00327 * mapped.r - 0.07276 * mapped.g + 1.07602 * mapped.b), 0.0, 1.0);
}

vec3 ApplyToneMapping(vec3 color)
{
	if (u_ToneMapOperator == 1) return TonemapReinhard(color);
	if (u_ToneMapOperator == 2) return TonemapACESNarkowicz(color);
	if (u_ToneMapOperator == 3) return TonemapACESHill(color);
	return color;
}

vec3 ApplyNormalMapping(vec3 world_normal, vec3 world_tangent, vec3 world_bitangent)
{
	vec3 tangent_normal = texture(u_Textures[TEX_NORMAL], v_TexCoord).rgb;
	tangent_normal = tangent_normal * 2.0 - 1.0;

	tangent_normal.z = sqrt(max(0.0,
		1.0 - tangent_normal.x * tangent_normal.x 
			- tangent_normal.y * tangent_normal.y));

	mat3 TBN = mat3(normalize(world_tangent), normalize(world_bitangent), normalize(world_normal));
	return normalize(TBN * tangent_normal);
}

void main()
{
	vec4 albedo = u_AlbedoFactor;
	if (HasTexture(TEX_ALBEDO))
		albedo *= texture(u_Textures[TEX_ALBEDO], v_TexCoord);
	albedo.rgb *= v_Color;

	if (u_AlphaMode == 1 && albedo.a < u_AlphaCutoff)
		discard;

	vec3 normal = normalize(v_WorldNormal);
	if (HasTexture(TEX_NORMAL))
	{
		normal = ApplyNormalMapping(v_WorldNormal, v_WorldTangent, v_WorldBitangent);
	}

	float occlusion = 1.0;
	if (HasTexture(TEX_OCCLUSION))
	{
		occlusion = texture(u_Textures[TEX_OCCLUSION], v_TexCoord).r;
	}

	float metallic = u_MetallicFactor;
	float roughness = u_RoughnessFactor;
	if (HasTexture(TEX_METALLIC_ROUGHNESS))
	{
		vec4 mr = texture(u_Textures[TEX_METALLIC_ROUGHNESS], v_TexCoord);
		roughness *= mr.g;
		metallic *= mr.b;
	}

	float f0_dielectric = pow((u_IOR - 1.0) / (u_IOR + 1.0), 2.0);
	vec3 f0 = mix(vec3(f0_dielectric), albedo.rgb, metallic);
	vec3 view_dir = normalize(u_CameraPosition - v_WorldPosition);

	vec3 lo = vec3(0.0);
	for (int i = 0; i < u_LightCount; ++i)
	{
		vec3 light_dir = -normalize(u_Lights[i].direction);
		vec3 half_vec = normalize(view_dir + light_dir);
		vec3 F = FresnelSchlick(max(dot(half_vec, view_dir), 0.0), f0);
		float D = DistributionGGX(normal, half_vec, roughness);
		float G = GeometrySmith(normal, view_dir, light_dir, roughness);

		float n_dot_l = max(dot(normal, light_dir), 0.0);
		float n_dot_v = max(dot(normal, view_dir), 0.0);
		float denom = 4.0 * n_dot_v * n_dot_l;
		vec3 specular = (F * D * G) / max(denom, 0.0001);

		vec3 kd = (vec3(1.0) - F) * (1.0 - metallic);
		vec3 diffuse = kd * albedo.rgb / PI;

		vec3 radiance = u_Lights[i].color * u_Lights[i].intensity;

		lo += (diffuse + specular) * radiance * n_dot_l;
	}
	lo *= occlusion;
	if (u_VisualizationMode == 1)
	{ FragColor = vec4(normal * 0.5 + 0.5, 1.0); return; }
	if (u_VisualizationMode == 2)
	{ FragColor = vec4(albedo.rgb, 1.0); return; } 
	if (u_VisualizationMode == 3)
	{ FragColor = vec4(vec3(gl_FragCoord.z), 1.0); return; }
	if (u_VisualizationMode == 4)
	{ FragColor = vec4(v_TexCoord, 0.0, 1.0); return; }
	if (u_VisualizationMode == 5)
	{ FragColor = vec4(0.0, roughness, metallic, 1.0); return; } 

	vec3 color = ApplyToneMapping(lo);
	float alpha = (u_AlphaMode == 2) ? albedo.a : 1.0;
	FragColor = vec4(color, alpha);
}
