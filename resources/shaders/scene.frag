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
uniform float u_MetallicFactor;
uniform float u_RoughnessFactor;
uniform float u_IOR;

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

void main()
{
	vec4 albedo = u_AlbedoFactor;
	if (HasTexture(TEX_ALBEDO))
		albedo *= texture(u_Textures[TEX_ALBEDO], v_TexCoord);

	albedo.rgb *= v_Color;

	vec3 normal = normalize(v_WorldNormal);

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
	FragColor = vec4(lo, 1.0);
}
