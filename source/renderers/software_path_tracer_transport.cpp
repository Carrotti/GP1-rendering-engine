#include "software_path_tracer.h"
#include "samplers.h"
#include "intersections.h"
#include <algorithm>
#include <primitives.h>
#include <scene_manager.h>
#include <color.h>

using namespace gfx;

Vector2 SoftwarePathTracer::GenerateSubpixelJitter([[maybe_unused]] uint32_t pixel_index, uint32_t& hash_state) const
{
	const float jx{ NextFloat(hash_state) };
	const float jy{ NextFloat(hash_state) };
	return { jx,jy };
}



bool SoftwarePathTracer::IsThinWalled(const SurfaceProperties& surface)
{
	return surface.thickness <= 0.f && surface.attenuation_distance >= std::numeric_limits<float>::max();
}


bool SoftwarePathTracer::IsAlphaSkipped(const SurfaceProperties& surface, uint32_t& hash_state)
{
	if (surface.transmission > 0.f) return false;
	switch (surface.alpha_params.mode)
	{
	case AlphaMode::kMask:
		return surface.albedo.a < surface.alpha_params.cutoff;
	case AlphaMode::kBlend:
		return surface.albedo.a < NextFloat(hash_state);
	case AlphaMode::kOpaque:
	default:
		return false;
	}
}


ColorRgba SoftwarePathTracer::TracePath(const Ray& ray, const Scene* scene, uint32_t& hash_state, int max_bounces, PathAOV* aov) const
{
	ColorRgba accumulated_color{ ColorRgba::Black() };
	ColorRgba throughput{ ColorRgba::White() };
	Ray current_ray{ ray };
	MediumState medium{};
	bool aov_done{ aov == nullptr };
	int bounce{};
	while (bounce < max_bounces)
	{
		RayHitRecord hit{};
		if (!SceneClosestHitTest(scene, current_ray, hit, false, medium.inside))
		{
			const ColorRgba env_color{ EnvironmentRadiance(scene, current_ray.direction) };
			if (!aov_done)
			{
				aov->albedo = throughput * env_color;
				aov->albedo.Clamp();
				aov_done = true;
			}
			accumulated_color += throughput * env_color;
			break;
		}

		ShadingInput shading_input{ ConstructShadingInput(hit) };
		const uint32_t obj_idx{ hit.object_index };
		const SceneObject& obj{ scene->objects.at(obj_idx) };
		const Material* material{ scene->materials_factory.Get(obj.material_index) };
		SurfaceProperties surface{ material->GetSurfaceProperties(shading_input, scene->textures_factory) };
		shading_input.world_normal = surface.shading_normal;
		surface.roughness = std::max(surface.roughness, 0.01f);


		// Skip alpha
		if (IsAlphaSkipped(surface, hash_state))
		{
			current_ray.origin += current_ray.direction * (hit.t + 0.001f);
			continue;
		}

		// Beer Lambert
		if (medium.inside && medium.attenuation_distance < std::numeric_limits<float>::max())
		{
			const float exp{ hit.t / medium.attenuation_distance };
			throughput *= ColorRgba(
				std::pow(medium.attenuation_color.r, exp),
				std::pow(medium.attenuation_color.g, exp),
				std::pow(medium.attenuation_color.b, exp));
		}

		// Emissive
		accumulated_color += throughput * surface.emissive;

		// Denoising AOVs
		if (!aov_done)
		{
			const bool is_mirror_or_transmissive{ surface.transmission > 0.f ||
				(surface.metallic > 0.9f && surface.roughness < 0.1f) };

			ColorRgba aov_albedo{ throughput * (surface.transmission > 0.f ? ColorRgba::White() : surface.albedo) };
			aov_albedo.Clamp();
			aov->albedo = aov_albedo;
			aov->normal = shading_input.world_normal;
			aov_done = !is_mirror_or_transmissive;
		}

		// NEE: Direct illumination
		// only for opaque, this is a limitation
		const bool is_transmissive{ surface.transmission > 0.f };
		if (!is_transmissive)
			accumulated_color += throughput * DirectIllumination(shading_input, surface, material, scene, hash_state);

		// Russian roulette termination
		if (bounce >= 3)
		{
			const float survival_probability{ std::clamp(throughput.Luminance(), 0.05f, 0.95f) };
			if (NextFloat(hash_state) > survival_probability)
				break;
			throughput *= 1 / survival_probability;
		}

		// Sample next bounce
		BounceSample bounce_sample{};
		if (is_transmissive)
		{
			bounce_sample = SampleReflectOrRefract(shading_input, surface, medium, hash_state);
		}
		else
		{
			HemisphereSample sample{};
			switch (context_->debug_params.sampling_strategy)
			{
			case SamplingStrategy::kGGX:
				sample = SampleSpecularOrDiffuse(shading_input, surface, hash_state);
				break;
			case SamplingStrategy::kUniform:
				sample = SampleUniformHemisphere(shading_input.world_normal, hash_state);
				break;
			case SamplingStrategy::kCosine:
			default:
				sample = SampleCosineHemisphere(shading_input.world_normal, hash_state);
				break;
			}

			const float n_dot_l{ Vector3::Dot(shading_input.world_normal, sample.direction) };
			if (n_dot_l <= 0.f || sample.pdf < 1e-6f) break;

			shading_input.light_direction = sample.direction;
			shading_input.is_indirect = true;
			bounce_sample.direction = sample.direction;
			bounce_sample.weight = CalcBrdf(material, shading_input, surface) * n_dot_l / sample.pdf;
		}
		
		throughput *= bounce_sample.weight;


		// Start next ray from correct side of the surface
		const bool same_side_as_normal{ Vector3::Dot(bounce_sample.direction, shading_input.world_normal) > 0.f };

		current_ray = Ray
		{
			same_side_as_normal
				? shading_input.shadow_origin
				: shading_input.world_position - shading_input.world_normal * 0.001f,
			bounce_sample.direction,
			0.001f,
			std::numeric_limits<float>::max()
		};

		++bounce;
	}

	if (context_->debug_params.visualization_mode == VisualizationMode::kBounceCount)
	{
		constexpr float kHeatmapScale{ 5.f };
		const float t{ std::clamp(static_cast<float>(bounce) / kHeatmapScale, 0.f, 1.f) };
		const float r{ std::clamp(2.f * t - 1.f, 0.f, 1.f) };
		const float g{ t < 0.5f ? 2.f * t : 2.f * (1.f - t) };
		const float b{ std::clamp(1.f - 2.f * t, 0.f, 1.f) };
		return ColorRgba(r, g, b);
	}
	return accumulated_color;
}

BounceSample SoftwarePathTracer::SampleReflectOrRefract(const ShadingInput& input, const SurfaceProperties& surface, MediumState& medium, uint32_t& hash_state)
{
	const Vector3 incoming{ -input.view_direction };
	Vector3 normal{ input.world_normal };
	if (Vector3::Dot(incoming, normal) > 0.f)
		normal = -normal;
	if (IsThinWalled(surface))
	{
		if (NextFloat(hash_state) < FresnelFunction_Schlick(normal, input.view_direction, surface.f0).r)
			return { Vector3::Reflect(incoming, normal), ColorRgba::White() };
		else
			return { incoming, surface.albedo };
	}

	const float eta{ medium.inside ? surface.ior : 1.f / surface.ior };
	const Vector3 refracted{ Vector3::Refract(incoming, normal, eta) };
	const bool tir{ refracted.SqrMagnitude() < 1e-8f };
	const Vector3 schlick_dir{ medium.inside ? -refracted : input.view_direction };
	const float fresnel{ tir ? 1.f : FresnelFunction_Schlick(normal, schlick_dir, surface.f0).r };

	if (tir || NextFloat(hash_state) < fresnel)
		return { Vector3::Reflect(incoming, normal), ColorRgba::White() };

	medium.inside = !medium.inside;
	medium.attenuation_color = medium.inside ? surface.attenuation_color : ColorRgba::White();
	medium.attenuation_distance = medium.inside ? surface.attenuation_distance : std::numeric_limits<float>::max();
	return { refracted, surface.albedo };
}