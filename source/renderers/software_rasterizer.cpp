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

	const Matrix view_matrix{ active_scene->camera.GetView() };
	const Matrix proj_matrix{ active_scene->camera.GetProjection(FOV, aspect_ratio) };
	inv_view = view_matrix.GetInverse();
	inv_proj = proj_matrix.GetInverse();
	camera_pos = active_scene->camera.GetPosition();

	for (const auto& object : active_scene->objects)
	{
		const Matrix world_matrix{ object.instance_transformation.has_value() ?
			object.instance_transformation.value() :
			Matrix{} };

		//make copy of mesh and transform that
		TriangleMesh mesh{ *active_scene->primitives_factory.GetAs<TriangleMesh>(object.primitive_index) };
		TransformMesh(&mesh, world_matrix, view_matrix, proj_matrix);
		uint32_t indices_count{ static_cast<uint32_t>(mesh.indices.size()) };

		Vertex v0, v1, v2;
		//TODO: fix code duplication
		switch (mesh.primitive_topology)
		{
		case PrimitiveTopology::kTriangleList:
			for (uint32_t vertex_idx{}; vertex_idx < indices_count; vertex_idx += 3)
			{
				v0 = mesh.vertices.at(mesh.indices.at(vertex_idx));
				v1 = mesh.vertices.at(mesh.indices.at(vertex_idx + 1));
				v2 = mesh.vertices.at(mesh.indices.at(vertex_idx + 2));

				if (NotInFrustum(v0.position) || NotInFrustum(v1.position) || NotInFrustum(v2.position)) continue;
				NdcToScreen(v0.position, surface_info.width, surface_info.height);
				NdcToScreen(v1.position, surface_info.width, surface_info.height);
				NdcToScreen(v2.position, surface_info.width, surface_info.height);
				//vertices now in screen/raster space

				RasterizeTriangle(v0, v1, v2, object.primitive_index, active_scene, mesh.cull_mode);
			}
			break;
		case PrimitiveTopology::kTriangleStrip:
			for (uint32_t vertex_idx{}; vertex_idx < indices_count - 2; ++vertex_idx)
			{
				v0 = mesh.vertices.at(mesh.indices.at(vertex_idx));
				v1 = mesh.vertices.at(mesh.indices.at(vertex_idx + 1));
				v2 = mesh.vertices.at(mesh.indices.at(vertex_idx + 2));
				if ((vertex_idx & 1) == 1) std::swap(v1, v2);

				if (NotInFrustum(v0.position) || NotInFrustum(v1.position) || NotInFrustum(v2.position)) continue;
				NdcToScreen(v0.position, surface_info.width, surface_info.height);
				NdcToScreen(v1.position, surface_info.width, surface_info.height);
				NdcToScreen(v2.position, surface_info.width, surface_info.height);
				//vertices now in screen/raster space

				RasterizeTriangle(v0, v1, v2, object.primitive_index, active_scene, mesh.cull_mode);
			}
			break;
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

void SoftwareRasterizer::RasterizeTriangle(const Vertex& v0, const Vertex& v1, const Vertex& v2,
	uint32_t object_id, [[maybe_unused]] const Scene* scene, CullMode cull_mode)
{

	const uint32_t width{ context_->surface_info.width };
	const uint32_t height{ context_->surface_info.height };

	//bounding box
	const uint32_t min_x{ static_cast<uint32_t>(std::clamp(std::min({v0.position.x, v1.position.x, v2.position.x}), 0.f, width - 1.f)) };
	const uint32_t max_x{ static_cast<uint32_t>(std::clamp(std::max({v0.position.x, v1.position.x, v2.position.x}), 0.f, width - 1.f)) };
	const uint32_t min_y{ static_cast<uint32_t>(std::clamp(std::min({v0.position.y, v1.position.y, v2.position.y}), 0.f, height - 1.f)) };
	const uint32_t max_y{ static_cast<uint32_t>(std::clamp(std::max({v0.position.y, v1.position.y, v2.position.y}), 0.f, height - 1.f)) };

	for (uint32_t px{ min_x }; px < max_x; ++px)
	{
		for (uint32_t py{ min_y }; py < max_y; ++py)
		{

			if (context_->debug_params.show_bounding_boxes)
			{
				ColorRgba color(static_cast<float>(object_id & 1), static_cast<float>((object_id >> 1) & 1), static_cast<float>((object_id >> 2) & 1));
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
				//depth test
				const float z{ InterpolateAttribute(std::array{v0.position.z,v1.position.z, v2.position.z}, hit.barycentric_coordinates.value()) };
				if (z < depth_buffer_[px + py * width]) continue;
				else depth_buffer_[px + py * width] = z;

				ShadingInput shading_input{};
				std::optional<std::array<float, 3>> vertex_depths{ { v0.position.w, v1.position.w, v2.position.w } };
				float inv_interpolated_depth_w{ 1.f /
					InterpolateAttribute(std::array{1.f / v0.position.w, 1.f / v1.position.w, 1.f / v2.position.w},
						hit.barycentric_coordinates.value()) };
				InterpolateAllAttributes(v0, v1, v2, hit, vertex_depths, inv_interpolated_depth_w, shading_input);

				const Vector3 world_position{ GetWorldPositionFromDepth(1 / inv_interpolated_depth_w,px,py,width,height,inv_proj,inv_view) };
				shading_input.world_position = world_position;
				shading_input.view_direction = Vector3(camera_pos - world_position).Normalized();
				ColorRgba final_color{ ShadeFragment(shading_input, object_id, scene) };
				final_color.Clamp();

				context_->surface_info.pixel_buffer[px + py * width] = SDL_MapRGB(
					context_->surface_info.pixel_format_details, nullptr,
					uint8_t(final_color.r * 255),
					uint8_t(final_color.g * 255),
					uint8_t(final_color.b * 255));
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
	if ((a0 >= 0.f && a1 >= 0.f && a2 >= 0.f && area > 0.f) ||
		(a0 <= 0.f && a1 <= 0.f && a2 <= 0.f && area < 0.f))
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

		if (v.normal.has_value())
			v.normal = world_matrix.TransformNormal(v.normal.value());
		if (v.tangent.has_value())
			v.tangent = world_matrix.TransformVector(v.tangent.value());
		if (v.bitangent.has_value())
			v.bitangent = world_matrix.TransformVector(v.bitangent.value());
	}
}

bool SoftwareRasterizer::NotInFrustum(const Vector4& ndc_position)
{
	return
		ndc_position.x < -1 || ndc_position.x > 1 ||
		ndc_position.y < -1 || ndc_position.y > 1 ||
		ndc_position.z < 0 || ndc_position.z > 1;
}

void gfx::SoftwareRasterizer::InterpolateAllAttributes(const Vertex& v0, const Vertex& v1, const Vertex& v2,
	const RasterHitRecord& hit_record, const std::optional<std::array<float, 3>>& vertex_depths,
	float inv_interpolated_depth_w, ShadingInput& shading_input)
{
	if (!hit_record.barycentric_coordinates.has_value()) return;

	shading_input.world_position = InterpolateAttribute(std::array{ v0.position,v1.position,v2.position },
		hit_record.barycentric_coordinates.value(), vertex_depths, inv_interpolated_depth_w);

	if (v0.color.has_value() && v1.color.has_value() && v2.color.has_value())
		shading_input.color = InterpolateAttribute(
			std::array{ v0.color.value(),v1.color.value(),v2.color.value() },
			hit_record.barycentric_coordinates.value(), vertex_depths, inv_interpolated_depth_w);

	if (v0.texture_coordinates.has_value() && v1.texture_coordinates.has_value() && v2.texture_coordinates.has_value())
		shading_input.texture_coordinates = InterpolateAttribute(
			std::array{ v0.texture_coordinates.value(),v1.texture_coordinates.value(),v2.texture_coordinates.value() },
			hit_record.barycentric_coordinates.value(), vertex_depths, inv_interpolated_depth_w);

	if (v0.normal.has_value() && v1.normal.has_value() && v2.normal.has_value())
		shading_input.world_normal = InterpolateAttribute(
			std::array{ v0.normal.value(),v1.normal.value(),v2.normal.value() },
			hit_record.barycentric_coordinates.value(), vertex_depths, inv_interpolated_depth_w).Normalized();

	if (v0.tangent.has_value() && v1.tangent.has_value() && v2.tangent.has_value())
		shading_input.world_tangent = InterpolateAttribute(
			std::array{ v0.tangent.value(),v1.tangent.value(),v2.tangent.value() },
			hit_record.barycentric_coordinates.value(), vertex_depths, inv_interpolated_depth_w).Normalized();

	if (v0.bitangent.has_value() && v1.bitangent.has_value() && v2.bitangent.has_value())
		shading_input.world_bitangent = InterpolateAttribute(
			std::array{ v0.bitangent.value(),v1.bitangent.value(),v2.bitangent.value() },
			hit_record.barycentric_coordinates.value(), vertex_depths, inv_interpolated_depth_w).Normalized();
}

ColorRgba gfx::SoftwareRasterizer::ShadeFragment(ShadingInput shading_input, uint32_t object_id, const Scene* scene)
{

	const SceneObject& object{ scene->objects.at(object_id) };
	Material* material{ scene->materials_factory.Get(object.material_index) };
	const SurfaceProperties& surface{ material->GetSurfaceProperties(shading_input, scene->textures_factory) };
	shading_input.world_normal = surface.shading_normal;

	switch (context_->debug_params.visualization_mode)
	{
	case VisualizationMode::kAlbedo:
		return surface.albedo;
	case VisualizationMode::kMetallicRoughness:
		return ColorRgba(0, surface.roughness, surface.metallic);
	case VisualizationMode::kNormals:
	{
		const Vector3& n = shading_input.world_normal;
		return ColorRgba(
			(n.x + 1.f) * 0.5f,
			(n.y + 1.f) * 0.5f,
			(n.z + 1.f) * 0.5f);
	}
	case VisualizationMode::kUV:
		if (shading_input.texture_coordinates.has_value())
			return { shading_input.texture_coordinates.value().x, shading_input.texture_coordinates.value().y, 0 };
		else
			return ColorRgba::Black();
	default:
	{
		if (dynamic_cast<UnlitMaterial*>(material))
		{
			return material->Shade(shading_input, surface).ToSrgb();
		}
		else
		{
			ColorRgba accumulated_color{};
			for (const Light* light : scene->lights_factory.GetAll())
			{
				Vector3 light_dir{ light->type == LightType::kDirectional ?
					-light->direction :
					(light->origin - shading_input.world_position).Normalized() };
				float cos_theta{ std::max(Vector3::Dot(shading_input.world_normal, light_dir), 0.f) };
				ColorRgba radiance{ CalculateRadiance(light, shading_input.world_position) };
				shading_input.light_direction = light_dir;
				ColorRgba brdf{ material->Shade(shading_input, surface) };
				accumulated_color += radiance * cos_theta * brdf;
			}
			return accumulated_color.ToSrgb();
		}
	}
	}
}

void gfx::SoftwareRasterizer::NdcToScreen(Vector4& position, uint32_t width, uint32_t height)
{
	position.x = (position.x + 1.f) / 2.f * width; // [-1,1] -> [0,width]
	position.y = (1.f - (position.y + 1.f) / 2.f) * height; // [-1,1] -> [0,height] mirrored
}

Vector3 gfx::SoftwareRasterizer::GetWorldPositionFromDepth(float depth, int px, int py, uint32_t screen_width, uint32_t screen_height, const Matrix& inv_projection, const Matrix& inv_view)
{
	//initial values are screen space
	
	//normalize
	const float n{ (px + 0.5f) / screen_width };
	const float m{ (py + 0.5f) / screen_height };

	//to ndc
	const Vector4 ndc{
		n * 2 - 1,
		(1 - m) * 2 - 1,
		depth, 1};

	//to view space
	Vector4 view{ inv_projection.TransformPoint(ndc) };
	view /= view.w; //undo perspective divide

	//to world space
	return inv_view.TransformPoint(view);
}

ColorRgba gfx::SoftwareRasterizer::CalculateRadiance(const Light* light, const Vector3& world_position)
{
	switch (light->type)
	{
	case LightType::kDirectional:
		return light->color * light->intensity;
	case LightType::kPoint:
		return light->color * light->intensity / (light->origin - world_position).SqrMagnitude();
	default:
		return ColorRgba::Black();
	}
}

template<typename T>
T SoftwareRasterizer::InterpolateAttribute(const std::array<T, 3>& attributes, const Vector2& barycentric_coordinates,
	const std::optional<std::array<float, 3>>& depths, float inv_interpolated_depth_w)
{
	const float w1{ barycentric_coordinates.x };
	const float w2{ barycentric_coordinates.y };
	const float w0{ 1 - w1 - w2 };
	if (depths.has_value())
	{
		return (attributes[0] / depths.value()[0] * w0 + 
			attributes[1] / depths.value()[1] * w1 + 
			attributes[2] / depths.value()[2] * w2) * 
			inv_interpolated_depth_w;
	}
	else
		return attributes[0] * w0 + attributes[1] * w1 + attributes[2] * w2;
}