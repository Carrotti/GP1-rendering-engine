//==============================================================
//  Graphics Programming 1 (2026-2027)
//  Authors : Matthieu Delaere
//  Copyright (c) 2026 Matthieu Delaere. All rights reserved.
//==============================================================
#ifndef SOFTWARE_RASTERIZER_HEADER
#define SOFTWARE_RASTERIZER_HEADER

//--- Standard Includes ---

//--- Framework Includes ---
#include <renderer.h>

namespace gfx
{
	//--- Software Rasterizer ---
	class SoftwareRasterizer final : public Renderer
	{
	public:
		//--- Construction / Destruction ---
		SoftwareRasterizer(Context* const context);
		~SoftwareRasterizer() override;

		SoftwareRasterizer(const SoftwareRasterizer&) = delete;
		SoftwareRasterizer& operator=(const SoftwareRasterizer&) = delete;
		SoftwareRasterizer(SoftwareRasterizer&&) = delete;
		SoftwareRasterizer& operator=(SoftwareRasterizer&&) = delete;

		//--- Public Functions ---
		void Render() override;

		static void NdcToScreen(Vector4& position, uint32_t width, uint32_t height);
		void RasterizeTriangle(const Vertex& v0, const Vertex& v1, const Vertex& v2, 
			uint32_t object_id, const Scene* scene, CullMode cull_mode, bool is_opaque_pass = true);
		static bool PointInTriangle(const Vertex& v0, const Vertex& v1, const Vertex& v2, 
			const Vector2& pixel, CullMode cull_mode, RasterHitRecord& hit_record);
		void TransformMesh(TriangleMesh* mesh, const Matrix& world_matrix, const Matrix& view_matrix, const Matrix& projection_matrix);
		static bool NotInFrustum(const Vector4& ndc_position);

		template<typename T>
		static T InterpolateAttribute(const std::array<T, 3>& attributes, const Vector2& barycentric_coordinates,
			const std::optional<std::array<float, 3>>& depths = std::nullopt, float inv_interpolated_depth_w = 1.f);

		void InterpolateAllAttributes(const Vertex& v0, const Vertex& v1, const Vertex& v2,
			const RasterHitRecord& hit_record,
			const std::optional<std::array<float, 3>>& vertex_depths,
			float inv_interpolated_depth_w, ShadingInput& shading_input);

		std::optional<ColorRgba> ShadeFragment(ShadingInput shading_input, uint32_t object_id, const Scene* scene);

		std::vector<float> depth_buffer_{};
		static constexpr float kClearDepth{ 0 };

		static Vector3 GetWorldPositionFromDepth(float depth, int px, int py, uint32_t screen_width, uint32_t screen_height,
			const Matrix& inv_projection, const Matrix& inv_view);


		Matrix inv_view{};
		Matrix inv_proj{};
		Vector3 camera_pos{};

		static ColorRgba CalculateRadiance(const Light* light, const Vector3& world_position);

		static void BufferColor(const SurfaceInfo& surface_info, uint32_t pixel_idx, const ColorRgba& color);

		void PerObjectFunction(const SceneObject& object, const Scene* active_scene, 
			const Matrix& view_matrix, const Matrix& proj_matrix, const SurfaceInfo& surface_info, bool is_opaque_pass);
	};



}
#endif //SOFTWARE_RASTERIZER_HEADER
