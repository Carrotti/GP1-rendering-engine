#version 450 core

layout(location = 0) in vec3 a_Position;
layout(location = 1) in vec3 a_Color;
layout(location = 2) in vec2 a_TexCoord;
layout(location = 3) in vec3 a_Normal;
layout(location = 4) in vec3 a_Tangent;
layout(location = 5) in vec3 a_Bitangent;

uniform mat4 u_World;
uniform mat4 u_ViewProjection;

layout(location = 0) out vec3 v_Color;
layout(location = 1) out vec2 v_TexCoord;
layout(location = 2) out vec3 v_WorldPosition;
layout(location = 3) out vec3 v_WorldNormal;
layout(location = 4) out vec3 v_WorldTangent;
layout(location = 5) out vec3 v_WorldBitangent;

void main()
{
	vec4 world_pos = u_World * vec4(a_Position, 1.0);
	gl_Position = u_ViewProjection * world_pos;
	v_Color = a_Color;
	v_TexCoord = a_TexCoord;
	v_WorldPosition = world_pos.xyz;
	v_WorldNormal = normalize(mat3(u_World) * a_Normal);
	v_WorldTangent = normalize(mat3(u_World) * a_Tangent);
	v_WorldBitangent = normalize(mat3(u_World) * a_Bitangent);
}