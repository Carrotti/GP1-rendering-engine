//==============================================================
//  Graphics Programming 1 (2026-2027)
//  Authors : Matthieu Delaere
//  Copyright (c) 2026 Matthieu Delaere. All rights reserved.
//==============================================================
#include <software_rasterizer.h>
#include <scenes.h>
#include <cstdlib>
#include <limits>
#include <primitives.h>
#include <vector2.h>
#include <scene_manager.h>
#include <vector4.h>
using namespace gfx;

// =============================================================================
// Construction / Destruction
// =============================================================================
SoftwareRasterizer::SoftwareRasterizer(Context* const context)
	: Renderer(context)
{}

SoftwareRasterizer::~SoftwareRasterizer() = default;

// =============================================================================
// Public Functions
// =============================================================================
void SoftwareRasterizer::Render()
{
	assert(context_ && "Context not available!");

	const SurfaceInfo& surface_info = context_->surface_info;
	const uint32_t total_pixels{ surface_info.width * surface_info.height };
	ColorRgba background(.19f, .21f, .26f);
	std::fill_n(surface_info.pixel_buffer, total_pixels,
		SDL_MapRGB(surface_info.pixel_format_details, nullptr,
			uint8_t(background.r * 255),
			uint8_t(background.g * 255),
			uint8_t(background.b * 255)));

	Scene* active_scene{ context_->scene_manager->GetActiveScene() };
	if (!active_scene) return;

	depth_buffer_.clear();
	depth_buffer_.assign(total_pixels, kClearDepth);

	const float aspect_ratio{ static_cast<float>(surface_info.width) / static_cast<float>(surface_info.height) };
	const float FOV{ std::tan(active_scene->camera.GetFovAngle() * std::numbers::pi_v<float> / 360.f) };

	Matrix view_matrix{ active_scene->camera.GetView() };
	Matrix proj_matrix{ active_scene->camera.GetProjection(FOV, aspect_ratio) };

	for (const auto& object : active_scene->objects)
	{
		const Matrix world_matrix{ object.instance_transformation.has_value() ?
			object.instance_transformation.value() :
			Matrix{} };

		//make copy of mesh and transform that
		TriangleMesh mesh{ *active_scene->primitives_factory.GetAs<TriangleMesh>(object.primitive_index) };
		TransformMesh(&mesh, world_matrix, view_matrix, proj_matrix);

		uint32_t indices_count{ static_cast<uint32_t>(mesh.indices.size()) };
		for (uint32_t vertex_idx{}; vertex_idx < indices_count; vertex_idx += 3)
		{
			Vertex v0{ mesh.vertices.at(mesh.indices.at(vertex_idx)) };
			Vertex v1{ mesh.vertices.at(mesh.indices.at(vertex_idx + 1)) };
			Vertex v2{ mesh.vertices.at(mesh.indices.at(vertex_idx + 2)) };
			if (NotInFrustum(v0.position) || NotInFrustum(v1.position) || NotInFrustum(v2.position)) continue;
			NdcToScreen(v0.position, surface_info.width, surface_info.height);
			NdcToScreen(v1.position, surface_info.width, surface_info.height);
			NdcToScreen(v2.position, surface_info.width, surface_info.height);
			//vertices now in screen/raster space

			RasterizeTriangle(v0, v1, v2, object.primitive_index, active_scene, mesh.cull_mode);
		}
	}
	if (context_->debug_params.visualization_mode == VisualizationMode::kDepth)
	{
		for (uint32_t pixel_index{}; pixel_index < total_pixels; ++pixel_index)
		{
			const float depth = depth_buffer_[pixel_index];
			surface_info.pixel_buffer[pixel_index] = SDL_MapRGB(
				surface_info.pixel_format_details, nullptr,
				static_cast<uint8_t>(depth * 255),
				static_cast<uint8_t>(depth * 255),
				static_cast<uint8_t>(depth * 255));
		}
	}
}

void gfx::SoftwareRasterizer::NdcToScreen(Vector4& position, uint32_t width, uint32_t height)
{
	position.x = (position.x + 1.f) / 2.f * width; // [-1,1] -> [0,width]
	position.y = (1.f - (position.y + 1.f) / 2.f) * height; // [-1,1] -> [0,height] mirrored
}

void SoftwareRasterizer::RasterizeTriangle(const Vertex& v0, const Vertex& v1, const Vertex& v2,
	[[maybe_unused]] uint32_t object_id, [[maybe_unused]] const Scene* scene, CullMode cull_mode)
{

	const uint32_t width{ context_->surface_info.width };
	const uint32_t height{ context_->surface_info.height };

	const uint32_t min_x{ static_cast<uint32_t>(std::clamp(std::min({v0.position.x, v1.position.x, v2.position.x}), 0.f, width - 1.f)) };
	const uint32_t max_x{ static_cast<uint32_t>(std::clamp(std::max({v0.position.x, v1.position.x, v2.position.x}), 0.f, width - 1.f)) };
	const uint32_t min_y{ static_cast<uint32_t>(std::clamp(std::min({v0.position.y, v1.position.y, v2.position.y}), 0.f, height - 1.f)) };
	const uint32_t max_y{ static_cast<uint32_t>(std::clamp(std::max({v0.position.y, v1.position.y, v2.position.y}), 0.f, height - 1.f)) };

	for (uint32_t px{ min_x }; px < max_x; ++px)
	{
		for (uint32_t py{ min_y }; py < max_y ; ++py)
		{

			if (context_->debug_params.show_bounding_boxes)
			{
				ColorRgba color( static_cast<float>(object_id & 1), static_cast<float>((object_id >> 1) & 1), static_cast<float>((object_id >> 2) & 1));
				context_->surface_info.pixel_buffer[px + py * width] = SDL_MapRGB(
					context_->surface_info.pixel_format_details, nullptr,
					uint8_t(color.r * 255),
					uint8_t(color.g * 255),
					uint8_t(color.b * 255));
				continue;
			}
			RasterHitRecord hit{};
			//positions and pixel are in raster space
			const Vector2 pixel{ px + 0.5f, py + 0.5f };
			if (PointInTriangle(v0, v1, v2, pixel, cull_mode, hit))
			{
				ColorRgba color{ ColorRgba::White() };
				if (hit.barycentric_coordinates.has_value())
				{
					const float z{ InterpolateAttribute(
						std::array{ v0.position.z, v1.position.z, v2.position.z },
						hit.barycentric_coordinates.value()) };
					if (z < depth_buffer_[px + py * width])
						continue;
					else
						depth_buffer_[px + py * width] = z;
					if (v0.color.has_value())
						color = InterpolateAttribute(
							std::array{ v0.color.value(), v1.color.value(), v2.color.value() },
							hit.barycentric_coordinates.value());
				}
				context_->surface_info.pixel_buffer[px + py * width] = SDL_MapRGB(
					context_->surface_info.pixel_format_details, nullptr,
					uint8_t(color.r * 255),
					uint8_t(color.g * 255),
					uint8_t(color.b * 255));
			}

		}
	}
}

bool SoftwareRasterizer::PointInTriangle(const Vertex& v0, const Vertex& v1, const Vertex& v2, const Vector2& pixel, CullMode cull_mode, RasterHitRecord& hit_record)
{
	Vector4 p0{ v0.position }, p1{ v1.position }, p2{ v2.position };
	const Vector2 e0{ p1 - p0 };
	const Vector2 e1{ p2 - p1 };
	const Vector2 e2{ p0 - p2 };

	const float area{ Vector2::Cross(e0, -e2) };
	if (cull_mode == CullMode::kBackFaceCulling && area <= 0.f) return false;
	else if (cull_mode == CullMode::kFrontFaceCulling && area >= 0.f) return false;
	else if (area == 0.f) return false;


	const float a0{ Vector2::Cross(e0, pixel - p0) };
	const float a1{ Vector2::Cross(e1, pixel - p1) };
	const float a2{ Vector2::Cross(e2, pixel - p2) };
	if ((a0 > 0.f && a1 > 0.f && a2 > 0.f && area > 0.f) ||
		(a0 < 0.f && a1 < 0.f && a2 < 0.f && area < 0.f))
	{
		const float w1{ a2 / area };
		const float w2{ a0 / area };
		hit_record.barycentric_coordinates = Vector2(w1, w2);
		return true;
	}
	return false;
}

void SoftwareRasterizer::TransformMesh(TriangleMesh* mesh, const Matrix& world_matrix, const Matrix& view_matrix, const Matrix& projection_matrix)
{
	Matrix wvp_matrix{ world_matrix * view_matrix * projection_matrix };
	for (Vertex& v : mesh->vertices)
	{
		//apply wvp to go into clip space
		v.position = wvp_matrix.TransformPoint(v.position);
		
		//perspective divide
		v.position.x /= v.position.w;
		v.position.y /= v.position.w;
		v.position.z /= v.position.w;
		//vertices now in ndc
	}
}

bool SoftwareRasterizer::NotInFrustum(const Vector4& ndc_position)
{
	return
		ndc_position.x < -1 || ndc_position.x > 1 ||
		ndc_position.y < -1 || ndc_position.y > 1 ||
		ndc_position.z < 0 || ndc_position.z > 1;
}

