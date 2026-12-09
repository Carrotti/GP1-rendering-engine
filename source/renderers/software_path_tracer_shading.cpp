#include "software_path_tracer.h"
#include "intersections.h"

using namespace gfx;


ShadingInput SoftwarePathTracer::ConstructShadingInput(const RayHitRecord& hit) const
{
	const Scene* scene{ context_->scene_manager->GetActiveScene() };
	ShadingInput shading_input{};
	const SceneObject& object{ scene->objects[hit.object_index] };
	const Ray& ray{ hit.ray };
	shading_input.view_direction = -ray.direction;
	shading_input.world_position = ray.origin + ray.direction * hit.t;


	const Primitive* prim{ scene->primitives_factory.Get(object.primitive_index) };
	switch (prim->type)
	{
	case PrimitiveType::kSphere:
	{
		const Sphere* sphere{ scene->primitives_factory.GetAs<Sphere>(object.primitive_index) };
		shading_input.world_normal = (shading_input.world_position - sphere->origin).Normalized();
		shading_input.shadow_origin = shading_input.world_position;
		break;
	}
	case PrimitiveType::kPlane:
	{
		const Plane* plane{ scene->primitives_factory.GetAs<Plane>(object.primitive_index) };
		shading_input.world_normal = plane->normal;
		shading_input.shadow_origin = shading_input.world_position;
		break;
	}
	case PrimitiveType::kTriangle:
	{
		const Triangle* triangle{ scene->primitives_factory.GetAs<Triangle>(object.primitive_index) };
		shading_input.world_normal = triangle->normal;
		shading_input.shadow_origin = shading_input.world_position;/*
		if (Vector3::Dot(shading_input.world_normal, -ray.direction) < 0.f)
			shading_input.world_normal = -shading_input.world_normal;*/
		break;
	}
	case PrimitiveType::kTriangleMesh:
	{
		const TriangleMesh* triangle_mesh{ scene->primitives_factory.GetAs<TriangleMesh>(object.primitive_index) };

		const Vertex v0{ triangle_mesh->vertices[hit.vertex_indices.value()[0]] };
		const Vertex v1{ triangle_mesh->vertices[hit.vertex_indices.value()[1]] };
		const Vertex v2{ triangle_mesh->vertices[hit.vertex_indices.value()[2]] };

		Vector3 face_normal{ Vector3::Cross(v1.position - v0.position,v2.position - v0.position).Normalized() };
		if (Vector3::Dot(face_normal, -ray.direction) < 0.f) face_normal = -face_normal;

		const Vector3 n0{ v0.normal.value() };
		const Vector3 n1{ v1.normal.value() };
		const Vector3 n2{ v2.normal.value() };
		const float u{ hit.barycentric_coordinates.value()[0] };
		const float v{ hit.barycentric_coordinates.value()[1] };
		const float w{ 1 - u - v };

		shading_input.world_normal = (w * n0 + u * n1 + v * n2).Normalized();
		if (Vector3::Dot(shading_input.world_normal, face_normal) < 0.f)
			shading_input.world_normal = -shading_input.world_normal;

		if (v0.bitangent.has_value() && v1.bitangent.has_value() && v2.bitangent.has_value()
			&& v0.tangent.has_value() && v1.tangent.has_value() && v2.tangent.has_value())
		{
			shading_input.world_bitangent = (w * v0.bitangent.value() + u * v1.bitangent.value() + v * v2.bitangent.value()).Normalized();
			shading_input.world_tangent = (w * v0.tangent.value() + u * v1.tangent.value() + v * v2.tangent.value()).Normalized();
		}

		if (v0.texture_coordinates.has_value() && v1.texture_coordinates.has_value() && v2.texture_coordinates.has_value())
		{
			const Vector2 t0{ v0.texture_coordinates.value() };
			const Vector2 t1{ v1.texture_coordinates.value() };
			const Vector2 t2{ v2.texture_coordinates.value() };
			shading_input.texture_coordinates.emplace(t0.x * w + t1.x * u + t2.x * v, t0.y * w + t1.y * u + t2.y * v);
		}

		//shadow origin
		Vector3 tmpu{ shading_input.world_position - v0.position };
		Vector3 tmpv{ shading_input.world_position - v1.position };
		Vector3 tmpw{ shading_input.world_position - v2.position };
		const float dotu{ std::min(0.f, Vector3::Dot(tmpu, n0)) };
		const float dotv{ std::min(0.f, Vector3::Dot(tmpv, n1)) };
		const float dotw{ std::min(0.f, Vector3::Dot(tmpw, n2)) };
		tmpu -= dotu * n0;
		tmpv -= dotv * n1;
		tmpw -= dotw * n2;
		shading_input.shadow_origin = shading_input.world_position + w * tmpu + u * tmpv + v * tmpw + face_normal * 0.001f;
		break;
	}
	default:
		//unhandled case
		break;
	}

	if (object.instance_transformation.has_value())
	{
		const Matrix& object_transform{ object.instance_transformation.value() };
		shading_input.world_position = object_transform.TransformPoint(shading_input.world_position);
		shading_input.world_normal = object_transform.TransformNormal(shading_input.world_normal);
		shading_input.shadow_origin = object_transform.TransformPoint(shading_input.shadow_origin);
		shading_input.view_direction = object_transform.TransformVector(shading_input.view_direction).Normalized();
	}
	return shading_input;
}


float SoftwarePathTracer::CalcCosine(const Vector3& normal, const Vector3& light_dir)
{
	return std::max(0.f, Vector3::Dot(normal, light_dir));
}

ColorRgba SoftwarePathTracer::CalcBrdf(const Material* material, const ShadingInput& input,
	const SurfaceProperties& surface)
{
	return material->Shade(input, surface);
}

ColorRgba SoftwarePathTracer::CalcRadiance(const Light* light, const ShadingInput& shading_input)
{
	//radiance - calculate using the light parameters directly
	switch (light->type)
	{
	case LightType::kPoint:
		return light->color * light->intensity / (light->origin - shading_input.world_position).SqrMagnitude();
	case LightType::kDirectional:
		return light->color * light->intensity;
	default:
		return ColorRgba{};
	}
}

ColorRgba gfx::SoftwarePathTracer::DirectIllumination(const ShadingInput& shading_input,
	const SurfaceProperties& surface, const Material* material,
	const Scene* scene, uint32_t& hash_state) const
{
	ColorRgba result{ ColorRgba::Black() };
	ShadingInput input{ shading_input };

	for (const Light* light : scene->lights_factory.GetAll())
	{
		Vector3 light_dir{ light->type == LightType::kDirectional ?
			-light->direction :
			(light->origin - input.shadow_origin) };

		float light_dist{ light_dir.Normalize() };
		const float cosine{ CalcCosine(surface.shading_normal, light_dir) };
		if (cosine <= 0.f) continue;
		
		const Ray shadow_ray{
			input.shadow_origin,
			light_dir,
			1e-3f,
			light->type == LightType::kDirectional ? std::numeric_limits<float>::max() : light_dist
		};
		const ColorRgba shadow_transmittance{ ShadowTransmittance(shadow_ray, scene, hash_state) };
		if (shadow_transmittance.Luminance() < 0.001f) continue;

		input.light_direction = light_dir;
		const ColorRgba radiance{ CalcRadiance(light, input) };
		const ColorRgba brdf{ CalcBrdf(material, input, surface) };

		result += shadow_transmittance * radiance * brdf * cosine;
	}

	return result;
}

ColorRgba gfx::SoftwarePathTracer::EnvironmentRadiance(const Scene* scene, const Vector3& direction)
{
	if (!scene->environment_map.has_value())
		return scene->background_color;
	const EnvironmentMap& env{ scene->environment_map.value() };

	Vector3 dir{ direction };
	if (env.flip_horizontal)
		dir.x = -dir.x;
	if (env.rotation_degrees != 0.f)
	{
		const float rot_rad{ env.rotation_degrees * std::numbers::pi_v<float> / 180.f };
		const float cos_r{ std::cos(rot_rad) };
		const float sin_r{ std::sin(rot_rad) };
		dir = Vector3(
			cos_r * dir.x + sin_r * dir.z,
			dir.y,
			-sin_r * dir.x + cos_r * dir.z);
	}
	return env.texture.SampleDirection(dir) * env.intensity;
}

ColorRgba SoftwarePathTracer::ShadowTransmittance(const Ray& shadow_ray, const Scene* scene, uint32_t& hash_state) const
{
	ColorRgba transmittance{ ColorRgba::White() };
	Ray ray{ shadow_ray };
	RayHitRecord hit{};
	while (SceneClosestHitTest(scene, ray, hit, false, true))
	{
		ShadingInput shading_input{ ConstructShadingInput(hit) };
		const uint32_t obj_idx{ hit.object_index };
		const SceneObject& obj{ scene->objects.at(obj_idx) };
		const Material* material{ scene->materials_factory.Get(obj.material_index) };
		const SurfaceProperties surface{ material->GetSurfaceProperties(shading_input, scene->textures_factory) };
		if (!IsAlphaSkipped(surface, hash_state))
		{
			if (surface.transmission > 0.f && IsThinWalled(surface))
			{
				const float fresnel{ FresnelFunction_Schlick(shading_input.world_normal, -ray.direction, surface.f0).r };
				transmittance *= surface.albedo * (1.f - fresnel);
				if (transmittance.Luminance() < 0.001f)
					return ColorRgba::Black();
			}
			else
				return ColorRgba::Black();
		}
		const float traveled{ hit.t + 0.001f };
		ray.origin += ray.direction * traveled;
		ray.max -= traveled;
		hit = {};
	}
	return transmittance;
}