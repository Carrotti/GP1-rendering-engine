//==============================================================
//  Graphics Programming 1 (2026-2027)
//  Authors : Matthieu Delaere
//  Copyright (c) 2026 Matthieu Delaere. All rights reserved.
//==============================================================
#ifndef SOFTWARE_PATH_TRACER_HEADER
#define SOFTWARE_PATH_TRACER_HEADER

//--- Standard Includes ---

//--- Framework Includes ---
#include <renderer.h>
#include "denoiser.h"

namespace gfx
{
	struct MediumState
	{
		bool inside{ false };
		ColorRgba attenuation_color{ ColorRgba::White() };
		float attenuation_distance{ std::numeric_limits<float>::max() };
	};

	struct BounceSample
	{
		Vector3 direction{};
		ColorRgba weight{ ColorRgba::Black() };
	};

	struct PathAOV
	{
		ColorRgba albedo{};
		Vector3 normal{};
		PathAOV operator+=(const PathAOV& other)
		{
			albedo += other.albedo;
			normal += other.normal;
			return *this;
		}
	};

	//--- Software Path Tracer ---
	class SoftwarePathTracer final : public Renderer
	{
	private:
		//--- Renderer ---
		struct FrameData
		{
			uint32_t width{};
			uint32_t height{};
			float aspect_ratio{};
			float FOV{};
			const Scene* scene{};
			const Matrix& camera_view{};
		};
		ColorRgba RenderSample(uint32_t pixel_idx, uint32_t px, uint32_t py, const FrameData& frame_data, uint32_t& hash_state, PathAOV* aov = nullptr);
		void PerPixelRender(uint32_t pixel_idx, const FrameData& frame_data);
		uint32_t next_pixel_index_{ 0 };
		uint32_t pass_done_{ 0 };
		uint32_t block_pixels_{ 0 };
		std::vector<ColorRgba> accumulation_buffer_{};

		//--- Denoiser ---
		Denoiser denoiser_{};

		std::vector<PathAOV> aov_buffer_{};
		void PresentDenoised();

		//--- Shading ---
		static float CalcCosine(const Vector3& normal, const Vector3& light_dir);
		static ColorRgba CalcBrdf(const Material* material, const ShadingInput& input, const SurfaceProperties& surface);
		static ColorRgba CalcRadiance(const Light* light, const ShadingInput& shading_input);

		ShadingInput ConstructShadingInput(const RayHitRecord& hit) const;

		ColorRgba DirectIllumination(const ShadingInput& shading_input, 
			const SurfaceProperties& surface, const Material* material, 
			const Scene* scene, uint32_t& hash_state) const;

		static ColorRgba EnvironmentRadiance(const Scene* scene, const Vector3& direction);
		ColorRgba ShadowTransmittance(const Ray& shadow_ray, const Scene* scene, uint32_t& hash_state) const;

		//--- Path Tracing ---
		ColorRgba TracePath(const Ray& ray, const Scene* scene,
			uint32_t& hash_state, int max_bounces = 8, PathAOV* aov = nullptr) const;

		Vector2 GenerateSubpixelJitter(uint32_t pixel_index, uint32_t& hash_state) const;

		static bool IsAlphaSkipped(const SurfaceProperties& surface, uint32_t& hash_state);
		static bool IsThinWalled(const SurfaceProperties& surface);
		static BounceSample SampleReflectOrRefract(const ShadingInput& input, const SurfaceProperties& surface, MediumState& medium, uint32_t& hash_state);


		//--- Debug ---
		ColorRgba RenderDebugViews(const Ray& view_ray, const FrameData& frame_data, uint32_t& hash_state);

		VisualizationMode last_vis_mode_{};
		SamplingStrategy last_sampling_strategy_{ SamplingStrategy::kCosine };
		ToneMapOperator last_tone_map{};
		BoundingBoxMode last_bbox_mode_{};
		uint32_t last_max_bounces_{};

		static constexpr float kWireframeLineWidthPx{ 1.5f };
		static constexpr float kBoxLineWidthPx{ 1.5f };
		static bool IsOnTriangleEdge(const Scene* scene, const SceneObject& object, const RayHitRecord& hit, const float half_width);
		static bool RayBoxInterval(const AABB& box, const Ray& ray, float& t_enter, float& t_exit);
		static bool IsBoxEdge(const AABB& box, const Vector3& p, const float h);
		static bool BoxEdgeHit(const AABB& box, const Ray& local_ray, const float max_t, const float footprint_per_t, float& hit_t);
		static ColorRgba BvhDepthColor(const uint32_t depth);
		static bool BoundingBoxOverlay(const Scene* scene, const Ray& view_ray, const float scene_t, const float footprint_per_t, const BoundingBoxMode mode, ColorRgba& out_color);

	public:
		//--- Construction / Destruction ---
		SoftwarePathTracer(Context* const context);
		~SoftwarePathTracer() override;

		SoftwarePathTracer(const SoftwarePathTracer&) = delete;
		SoftwarePathTracer& operator=(const SoftwarePathTracer&) = delete;
		SoftwarePathTracer(SoftwarePathTracer&&) = delete;
		SoftwarePathTracer& operator=(SoftwarePathTracer&&) = delete;

		//--- Public Functions ---
		void Render() override;
	};
}
#endif //SOFTWARE_PATH_TRACER_HEADER
