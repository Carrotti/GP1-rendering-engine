//==============================================================
//  Graphics Programming 1 (2026-2027)
//  Authors : Matthieu Delaere
//  Copyright (c) 2026 Matthieu Delaere. All rights reserved.
//==============================================================
#ifndef GPU_MATERIAL_DATA_HEADER
#define GPU_MATERIAL_DATA_HEADER

//--- Standard Includes ---
#include <limits>
#include <cstdint>

//--- Framework Includes ---
#include <matrix.h>
#include <materials.h>

namespace gfx
{
	enum class TextureSlot : int
	{
		kAlbedo = 0,
		kMetallicRoughness = 1,
		kNormal = 2,
		kOcclusion = 3,
		kThickness = 4,
		kCount
	};

	// Flattened, GPU-friendly material data covering all material types.
	// Extracted once per draw call from the polymorphic Material hierarchy.
	struct GpuMaterialData final
	{
		// Color parameters.
		ColorRgba albedo_factor{ ColorRgba::White() };
		ColorRgba attenuation_color{ ColorRgba::White() };

		// Scalar parameters.
		float metallic_factor = 0.f;
		float roughness_factor = 1.f;
		float reflectance_factor = 0.04f;
		float diffuse_reflectance = 1.f;
		float transmission_factor = 0.f;
		float ior = 1.5f;
		float attenuation_distance = std::numeric_limits<float>::max();
		float thickness_factor = 0.f;
		AlphaCoverageParams alpha_params{};

		// Texture indices into the scene's texture factory (-1 = no texture).
		int32_t textures[static_cast<int>(TextureSlot::kCount)]
			= { -1, -1, -1, -1, -1 };
	};

	// Maps the polymorphic Material hierarchy to a flat, GPU-friendly struct.
	// All dynamic_cast logic is isolated here. Callers just use GpuMaterialData.
	inline GpuMaterialData ExtractMaterialData(const Material* material)
	{
		GpuMaterialData data{};
		if (!material) return data;

		if (const auto* pbr = dynamic_cast<const PbrMaterial*>(material))
		{
			const auto& p = pbr->GetParams();
			data.albedo_factor = p.albedo_color_factor;
			data.metallic_factor = p.metallic_factor;
			data.roughness_factor = p.roughness_factor;
			data.reflectance_factor = p.reflectance_factor;
			data.transmission_factor = p.transmission_factor;
			data.ior = p.ior;
			data.attenuation_color = p.attenuation_color;
			data.attenuation_distance = p.attenuation_distance;
			data.thickness_factor = p.thickness_factor;
			data.alpha_params = p.alpha_params;

			if (p.albedo_color_texture.has_value())
				data.textures[static_cast<int>(TextureSlot::kAlbedo)]
					= static_cast<int32_t>(p.albedo_color_texture.value());
			if (p.metallic_roughness_texture.has_value())
				data.textures[static_cast<int>(TextureSlot::kMetallicRoughness)]
					= static_cast<int32_t>(p.metallic_roughness_texture.value());
			if (p.normal_texture.has_value())
				data.textures[static_cast<int>(TextureSlot::kNormal)]
					= static_cast<int32_t>(p.normal_texture.value());
			if (p.occlusion_texture.has_value())
				data.textures[static_cast<int>(TextureSlot::kOcclusion)]
					= static_cast<int32_t>(p.occlusion_texture.value());
			if (p.thickness_texture.has_value())
				data.textures[static_cast<int>(TextureSlot::kThickness)]
					= static_cast<int32_t>(p.thickness_texture.value());
		}
		else if (const auto* lambert = dynamic_cast<const LambertMaterial*>(material))
		{
			const auto& p = lambert->GetParams();
			data.albedo_factor = p.diffuse_color;
			data.diffuse_reflectance = p.diffuse_reflectance;
			data.alpha_params = p.alpha_params;

			if (p.diffuse_texture.has_value())
				data.textures[static_cast<int>(TextureSlot::kAlbedo)]
					= static_cast<int32_t>(p.diffuse_texture.value());
			if (p.normal_texture.has_value())
				data.textures[static_cast<int>(TextureSlot::kNormal)]
					= static_cast<int32_t>(p.normal_texture.value());
		}
		else if (const auto* unlit = dynamic_cast<const UnlitMaterial*>(material))
		{
			const auto& p = unlit->GetParams();
			data.albedo_factor = p.color;
			data.alpha_params = p.alpha_params;

			if (p.color_texture.has_value())
				data.textures[static_cast<int>(TextureSlot::kAlbedo)]
					= static_cast<int32_t>(p.color_texture.value());
		}

		return data;
	}
}
#endif //GPU_MATERIAL_DATA_HEADER
