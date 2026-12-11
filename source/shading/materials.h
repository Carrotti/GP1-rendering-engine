//==============================================================
//  Graphics Programming 1 (2026-2027)
//  Authors : Matthieu Delaere
//  Copyright (c) 2026 Matthieu Delaere. All rights reserved.
//==============================================================
#ifndef MATERIALS_HEADER
#define MATERIALS_HEADER

//--- Standard Includes ---
#include <cassert>
#include <optional>

//--- Framework Includes ---
#include <vector2.h>
#include <vector3.h>
#include <color.h>
#include <brdfs.h>
#include <texture.h>
#include <factory.h>
#include <debug_views.h>
#include <cmath>
#include <matrix.h>

namespace gfx
{
	//--- Shading Input ---
	struct ShadingInput final
	{
		Vector3 view_direction{};
		Vector3 light_direction{};
		Vector3 world_normal{};
		Vector3 world_position{};
		Vector3 shadow_origin{};
		std::optional<Vector3> color{};
		std::optional<Vector3> world_tangent{};
		std::optional<Vector3> world_bitangent{};
		std::optional<Vector2> texture_coordinates{};
		bool is_indirect{ false };
	};

	//--- Alpha Coverage ---
	enum class AlphaMode : uint8_t
	{
		kOpaque,
		kMask,
		kBlend
	};

	struct AlphaCoverageParams final
	{
		float cutoff{ 0.5f };
		AlphaMode mode{ AlphaMode::kOpaque };
	};

	//--- Material Parameters ---
	struct UnlitMaterialParams final
	{
		ColorRgba color{ ColorRgba::White() };
		std::optional<uint32_t> color_texture{};
		AlphaCoverageParams alpha_params{};
	};

	struct LambertMaterialParams final
	{
		ColorRgba diffuse_color{ ColorRgba::White() };
		float diffuse_reflectance{ 1.f };
		std::optional<uint32_t> diffuse_texture{};
		std::optional<uint32_t> normal_texture{};
		AlphaCoverageParams alpha_params{};
	};

	struct PbrMaterialParams final
	{
		ColorRgba albedo_color_factor{ ColorRgba::White() };
		float metallic_factor{ 0.f };
		float roughness_factor{ 1.f };
		float reflectance_factor{ 0.04f };
		float transmission_factor{ 0.f };
		float ior{ 1.5f };
		ColorRgba attenuation_color{ ColorRgba::White() };
		float attenuation_distance{ std::numeric_limits<float>::max() };
		float thickness_factor{ 0.f };
		ColorRgba emissive_factor{ ColorRgba::Black() };
		float emissive_strength{ 1.f };
		std::optional<uint32_t> albedo_color_texture{};
		std::optional<uint32_t> metallic_roughness_texture{};
		std::optional<uint32_t> normal_texture{};
		std::optional<uint32_t> occlusion_texture{};
		std::optional<uint32_t> thickness_texture{};
		std::optional<uint32_t> emmissive_texture{};
		AlphaCoverageParams alpha_params{};
	};

	//--- Template Helper Functions ---
	// Use SFINAE for detecting if we have a normal map texture or not.
	template<typename T, typename = void>
	struct has_normal_texture : std::false_type {};

	template<typename T>
	struct has_normal_texture<T, std::void_t<decltype(std::declval<T>().normal_texture)>> :
		std::true_type {};

	template<typename ParamType>
	Vector3 SampleNormal(const ParamType& params, const ShadingInput& input,
		const Factory<Texture>& textures)
	{
		if constexpr (has_normal_texture<ParamType>::value)
		{
			if (params.normal_texture.has_value() && input.texture_coordinates.has_value()
				&& input.world_tangent.has_value() && input.world_bitangent.has_value())
			{
				const Texture* normal_tex{ textures.Get(params.normal_texture.value()) };
				const Vector3 tangent_normal{ normal_tex->SampleNormal(input.texture_coordinates.value()) };
				const Matrix tbn(input.world_tangent.value(), input.world_bitangent.value(), input.world_normal, Vector3{});
				return tbn.TransformVector(tangent_normal).Normalized();

			}
		}
		return input.world_normal; // Default fallback.
	}

	//--- Surface Properties Data ---
	struct SurfaceProperties final
	{
		ColorRgba albedo{ ColorRgba::White() };
		ColorRgba f0{ ColorRgba(.04f, .04f, .04f) };
		ColorRgba emissive{ ColorRgba::Black() };
		ColorRgba attenuation_color{ ColorRgba::White() };
		Vector3 shading_normal{};
		float roughness{ 1.f };
		float metallic{ 0.f };
		float reflectance{ 0.f };
		float transmission{ 0.f };
		float ior{ 1.5f };
		float occlusion{ 1.f };
		float attenuation_distance{ std::numeric_limits<float>::max() };
		float thickness{ 0.f };
		AlphaCoverageParams alpha_params{};
	};


	//--- Material Templating ---
	class Material
	{
	public:
		//--- Constructors & Destructor ---
		Material() = default;
		virtual ~Material() = default;
		Material(const Material&) = default;
		Material& operator=(const Material&) = default;
		Material(Material&&) = default;
		Material& operator=(Material&&) = default;

		//--- Pure Virtual Functions ---
		[[nodiscard]] virtual SurfaceProperties GetSurfaceProperties(const ShadingInput& input,
			const Factory<Texture>& textures) const = 0;
		[[nodiscard]] virtual ColorRgba Shade(const ShadingInput& input,
			const SurfaceProperties& surface) const = 0;
		[[nodiscard]] virtual AlphaMode GetAlphaMode() const = 0;
	};

	template<typename ParamType>
	class MaterialTemplate : public Material
	{
	protected:
		ParamType params_;

	public:
		//--- Constructors & Destructor ---
		MaterialTemplate() = default;
		explicit MaterialTemplate(const ParamType& params) : params_(params) {}
		explicit MaterialTemplate(ParamType&& params) : params_(std::move(params)) {}

		//--- Public Functions ---
		[[nodiscard]] const ParamType& GetParams() const { return params_; }
		[[nodiscard]] AlphaMode GetAlphaMode() const override
		{
			return params_.alpha_params.mode;
		}

		//--- Pure Virtual Functions ---
		[[nodiscard]] SurfaceProperties GetSurfaceProperties(const ShadingInput& input,
			const Factory<Texture>& textures) const override = 0;
		[[nodiscard]] ColorRgba Shade(const ShadingInput& input,
			const SurfaceProperties& surface) const override = 0;
	};

	//--- Materials ---
	class UnlitMaterial final : public MaterialTemplate<UnlitMaterialParams>
	{
	public:
		//--- Constructors ---
		UnlitMaterial() = default;
		explicit UnlitMaterial(const UnlitMaterialParams& params) : MaterialTemplate(params) {}
		explicit UnlitMaterial(UnlitMaterialParams&& params) : MaterialTemplate(std::move(params)) {}

		//--- Overrides ---
		[[nodiscard]] SurfaceProperties GetSurfaceProperties(const ShadingInput& input,
			const Factory<Texture>& textures) const override
		{
			ColorRgba albedo{ params_.color };
			if (input.texture_coordinates.has_value() && params_.color_texture.has_value())
			{
				const Texture* alb_tex{ textures.Get(params_.color_texture.value()) };
				ColorRgba tex_albedo{ alb_tex->Sample(input.texture_coordinates.value()) };
				if (alb_tex->IsSrgb()) tex_albedo = tex_albedo.ToLinear();
				albedo *= tex_albedo;
			}
			if (input.color.has_value())
				albedo *= input.color.value();
			return
			{
				.albedo = albedo,
				.shading_normal = input.world_normal,
				.alpha_params = params_.alpha_params,
			};
		}

		[[nodiscard]] ColorRgba Shade(const ShadingInput& input,
			const SurfaceProperties& surface) const override
		{
			(void)input;
			return surface.albedo;
		}
	};

	class LambertMaterial final : public MaterialTemplate<LambertMaterialParams>
	{
	public:
		//--- Constructors ---
		LambertMaterial() = default;
		explicit LambertMaterial(const LambertMaterialParams& params) : MaterialTemplate(params) {}
		explicit LambertMaterial(LambertMaterialParams&& params) : MaterialTemplate(std::move(params)) {}

		//--- Overrides ---
		[[nodiscard]] SurfaceProperties GetSurfaceProperties(const ShadingInput& input,
			const Factory<Texture>& textures) const override
		{
			ColorRgba albedo{ params_.diffuse_color };
			if (input.texture_coordinates.has_value() && params_.diffuse_texture.has_value())
			{
				const Texture* alb_tex{ textures.Get(params_.diffuse_texture.value()) };
				ColorRgba tex_albedo{ alb_tex->Sample(input.texture_coordinates.value()) };
				if (alb_tex->IsSrgb()) tex_albedo = tex_albedo.ToLinear();
				albedo *= tex_albedo;
			}
			

			return SurfaceProperties
			{
				.albedo = albedo,
				.shading_normal = SampleNormal(params_, input, textures),
				.reflectance = params_.diffuse_reflectance,
				.alpha_params = params_.alpha_params
			};
		}

		[[nodiscard]] ColorRgba Shade(const ShadingInput& input,
			const SurfaceProperties& surface) const override
		{
			(void)input;
			return Lambert(surface.reflectance, surface.albedo);
		}
	};

	class PbrMaterial final : public MaterialTemplate<PbrMaterialParams>
	{
	public:
		//--- Constructors ---
		PbrMaterial() = default;
		explicit PbrMaterial(const PbrMaterialParams& params) : MaterialTemplate(params) {}
		explicit PbrMaterial(PbrMaterialParams&& params) : MaterialTemplate(std::move(params)) {}

		//--- Overrides ---
		[[nodiscard]] SurfaceProperties GetSurfaceProperties(const ShadingInput& input,
			const Factory<Texture>& textures) const override
		{
			ColorRgba albedo{ params_.albedo_color_factor };
			float metallic{ params_.metallic_factor };
			float roughness{ params_.roughness_factor };
			float thickness{ params_.thickness_factor };
			float occlusion{ 1.f };
			ColorRgba emissive{ params_.emissive_factor * params_.emissive_strength };

			if (input.texture_coordinates.has_value())
			{
				if (params_.albedo_color_texture.has_value())
				{
					const Texture* alb_tex{ textures.Get(params_.albedo_color_texture.value()) };
					ColorRgba tex_albedo{ alb_tex->Sample(input.texture_coordinates.value()) };
					if (alb_tex->IsSrgb()) tex_albedo = tex_albedo.ToLinear();
					albedo *= tex_albedo;
				};
				if (params_.metallic_roughness_texture.has_value())
				{
					const Texture* met_rou_tex{ textures.Get(params_.metallic_roughness_texture.value()) };
					const ColorRgba metallic_roughness{ met_rou_tex->Sample(input.texture_coordinates.value()) };
					metallic *= metallic_roughness.b;
					roughness *= metallic_roughness.g;
				};
				if (params_.thickness_texture.has_value())
				{
					const Texture* thickness_texture{ textures.Get(params_.thickness_texture.value()) };
					thickness *= thickness_texture->Sample(input.texture_coordinates.value()).g;
				}
				if (params_.occlusion_texture.has_value())
				{
					const Texture* occlusion_texture{ textures.Get(params_.occlusion_texture.value()) };
					occlusion *= occlusion_texture->Sample(input.texture_coordinates.value()).r;
				}
				if (params_.emmissive_texture.has_value())
				{
					const Texture* emmissive_texture{ textures.Get(params_.emmissive_texture.value()) };
					ColorRgba tex_emissive{ emmissive_texture->Sample(input.texture_coordinates.value()) };
					if (emmissive_texture->IsSrgb()) tex_emissive = tex_emissive.ToLinear();
					emissive *= tex_emissive;
				}
			}

			const float f0_dielectric{ std::powf((params_.ior - 1.f) / (params_.ior + 1.f), 2) };
			const ColorRgba f0{ ColorRgba::Lerp(ColorRgba(f0_dielectric), albedo, metallic) };

			Vector3 normal{ SampleNormal(params_, input, textures) };


			return SurfaceProperties
			{
				.albedo = albedo,
				.f0 = f0,
				.emissive = emissive,
				.attenuation_color = params_.attenuation_color,
				.shading_normal = normal,
				.roughness = roughness,
				.metallic = metallic,
				.reflectance = params_.reflectance_factor,
				.transmission = params_.transmission_factor,
				.ior = params_.ior,
				.occlusion = occlusion,
				.attenuation_distance = params_.attenuation_distance,
				.thickness = thickness,
				.alpha_params = params_.alpha_params
			};
		}

		[[nodiscard]] ColorRgba Shade(const ShadingInput& input,
			const SurfaceProperties& surface) const override
		{
			const Vector3 n{ surface.shading_normal };
			const Vector3 v{ input.view_direction };
			const Vector3 l{ input.light_direction };
			const float r{ surface.roughness };
			const Vector3 half_vector{ (v + l).Normalized() };
			const ColorRgba F{ FresnelFunction_Schlick(half_vector, v, surface.f0) };
			const float D{ NormalDistribution_GGX(n, half_vector, r) };
			const float G{ GeometryFunction_Smith(n, v, l, r, input.is_indirect) };
			const float spec_denom{ 4 * std::max(Vector3::Dot(n, v), 0.f) * std::max(Vector3::Dot(n, l), 0.f) };
			const ColorRgba specular{ (F * D * G) / std::max(spec_denom, 0.0001f) }; 

			ColorRgba kd{ (ColorRgba::White() - F) * (1.f - surface.metallic) };
			const ColorRgba diffuse{ Lambert(kd, surface.albedo) };
			return diffuse + specular;
		}
	};
}
#endif //MATERIALS_HEADER