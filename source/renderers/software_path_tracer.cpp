//==============================================================
//  Graphics Programming 1 (2026-2027)
//  Authors : Matthieu Delaere
//  Copyright (c) 2026 Matthieu Delaere. All rights reserved.
//==============================================================
#include <software_path_tracer.h>
#include <algorithm>
#include <execution>
#include <ranges>
#include <intersections.h>
#include <limits>
#include <cstdint>
#include <cstdlib>
#include <numbers>
#include <vector2.h>
#include <samplers.h>
#include <chrono>
#include <vector>

#define _WHOLE_FRAME_RENDER 1
using namespace gfx;

// =============================================================================
// Construction / Destruction
// =============================================================================
SoftwarePathTracer::SoftwarePathTracer(Context* const context)
	: Renderer(context)
{
}

SoftwarePathTracer::~SoftwarePathTracer() = default;

// =============================================================================
// Public Functions
// =============================================================================
void SoftwarePathTracer::Render()
{
	assert(context_ && "Context not available!");

	Scene* active_scene{ context_->scene_manager->GetActiveScene() };
	if (!active_scene) return;

	const SurfaceInfo& surface_info = context_->surface_info;

	FrameData frame_data
	{
		.width = surface_info.width,
		.height = surface_info.height,
		.aspect_ratio = static_cast<float>(surface_info.width) / static_cast<float>(surface_info.height),
		.FOV = std::tan(active_scene->camera.GetFovAngle() * std::numbers::pi_v<float> / 360.f),
		.scene = active_scene,
		.camera_view = active_scene->camera.GetView()
	};

	uint32_t total_indices{ surface_info.height * surface_info.width };

	const DebugParams& debug_params{ context_->debug_params };
	const VisualizationMode current_vis_mode{ debug_params.visualization_mode };
	const SamplingStrategy current_sampling{ debug_params.sampling_strategy };
	const ToneMapOperator current_tone_map{ debug_params.tone_map_operator };
	const BoundingBoxMode current_bounding_box_mode{ debug_params.bounding_box_mode };
	if (active_scene->scene_changed || 
		accumulation_buffer_.size() != total_indices ||
		aov_buffer_.size() != total_indices ||
		current_vis_mode != last_vis_mode_ ||
		current_sampling != last_sampling_strategy_ ||
		current_tone_map != last_tone_map ||
		current_bounding_box_mode != last_bbox_mode_ ||
		debug_params.max_bounces != last_max_bounces_)
	{
		context_->debug_params.accumulated_samples = 0;
		accumulation_buffer_.assign(total_indices, ColorRgba::Black());
		aov_buffer_.assign(total_indices, PathAOV{});
		last_vis_mode_ = current_vis_mode;
		last_sampling_strategy_ = current_sampling;
		last_tone_map = current_tone_map;
		last_bbox_mode_ = current_bounding_box_mode;
		last_max_bounces_ = debug_params.max_bounces;
		pass_done_ = 0;
	}

	if (pass_done_ == 0 && debug_params.denoise_requested)
	{
		context_->debug_params.denoise_requested = false;
		if (debug_params.accumulated_samples > 0 &&
			debug_params.visualization_mode == VisualizationMode::kNone)
		{
			PresentDenoised();
			context_->debug_params.sampling_paused = true;
		}
		return;
	}

	const bool at_least_one_sample{ debug_params.accumulated_samples >= 1 };
	if (pass_done_ == 0 && at_least_one_sample)
	{
		const bool at_max_samples{ debug_params.accumulated_samples >= debug_params.max_samples };
		if (at_max_samples || debug_params.sampling_paused)
			return;
	}



	using Clock = std::chrono::steady_clock;
	const auto start{ Clock::now() };
	constexpr auto time_budget{ std::chrono::milliseconds(16) };

#if _WHOLE_FRAME_RENDER == 1
	const uint32_t min_block{ total_indices };
#else
	const uint32_t threads{ std::max(1u, std::thread::hardware_concurrency()) };
	const uint32_t min_block{ threads * 256 };
#endif

	if (block_pixels_ == 0)
		block_pixels_ = std::max(min_block, surface_info.width * 4);
	while (pass_done_ < total_indices)
	{
		const uint32_t count{ std::min({ block_pixels_, total_indices - pass_done_, total_indices - next_pixel_index_ }) };
		const auto block_start{ Clock::now() };
		auto block{ std::views::iota(next_pixel_index_, next_pixel_index_ + count) };
#ifdef _DEBUG
		std::for_each(std::execution::seq, block.begin(), block.end(),
			[this, &frame_data](uint32_t pixel_idx) {PerPixelRender(pixel_idx, frame_data);});
#else
		std::for_each(std::execution::par_unseq, block.begin(), block.end(),
			[this, &frame_data](uint32_t pixel_idx) {PerPixelRender(pixel_idx, frame_data);});
#endif
		next_pixel_index_ = (next_pixel_index_ + count) % total_indices;
		pass_done_ += count;

		const double block_ms{ std::chrono::duration<double, std::milli>(Clock::now() - block_start).count() };
		if (block_ms > 0.0)
		{
			const double scale{ std::clamp(3.0 / block_ms, 0.5, 2.0) }; // change gradually
			block_pixels_ = std::clamp(static_cast<uint32_t>(block_pixels_ * scale),
				min_block, total_indices);
			if (context_->debug_params.print_timer)
				std::cout << "Block time: " << block_ms << " ms, next block size: " << block_pixels_ << std::endl;
		}

		if (Clock::now() - start >= time_budget)
			break; // return so main can present what we have so far
	}

	// Pass finished: count the sample and start the next pass from the top.
	if (pass_done_ >= total_indices)
	{
		pass_done_ = 0;
		context_->debug_params.accumulated_samples += debug_params.samples_per_pixel;
	}
}

ColorRgba SoftwarePathTracer::RenderSample(uint32_t pixel_idx, uint32_t px, uint32_t py, const FrameData& frame_data, uint32_t& hash_state, PathAOV* aov)
{
	//calculate ray using NDC
	const Vector2 jitter{ GenerateSubpixelJitter(pixel_idx, hash_state) };
	const float x_ndc{ (2.f * ((static_cast<float>(px) + jitter.x) / frame_data.width) - 1.f) * frame_data.aspect_ratio * frame_data.FOV };
	const float y_ndc{ (1.f - 2.f * ((static_cast<float>(py) + jitter.y) / frame_data.height)) * frame_data.FOV };
	const Vector3 ray_direction{ x_ndc, y_ndc, 1 };
	const Ray world_ray{ .direction = ray_direction.Normalized() };
	const Ray view_ray{ frame_data.camera_view.TransformRay(world_ray) };

	ColorRgba sample_color{};
	if (context_->debug_params.visualization_mode == VisualizationMode::kNone
		|| context_->debug_params.visualization_mode == VisualizationMode::kBounceCount)
		sample_color = TracePath(view_ray, frame_data.scene, hash_state, context_->debug_params.max_bounces, aov);
	else
		sample_color = RenderDebugViews(view_ray, frame_data, hash_state);

	if (!std::isfinite(sample_color.r) || !std::isfinite(sample_color.g) ||
		!std::isfinite(sample_color.b) || !std::isfinite(sample_color.a))
		return ColorRgba::Black();
	return sample_color;
}

void SoftwarePathTracer::PerPixelRender(uint32_t pixel_idx, const FrameData& frame_data)
{
	const DebugParams& debug_params{ context_->debug_params };
	const uint32_t samples_per_pixel{ std::max(debug_params.samples_per_pixel, 1u) };
	uint32_t hash_state{ LowBias32(pixel_idx ^ (debug_params.accumulated_samples * 2654435761u)) };
	const uint32_t px{ pixel_idx % frame_data.width };
	const uint32_t py{ pixel_idx / frame_data.width };

	for (uint32_t s{}; s < samples_per_pixel; ++s)
	{
		PathAOV aov{};
		accumulation_buffer_[pixel_idx] += RenderSample(pixel_idx, px, py, frame_data, hash_state, &aov);
		aov_buffer_[pixel_idx] += aov;
	}

	const float total_samples{ static_cast<float>((debug_params.accumulated_samples + samples_per_pixel)) };
	ColorRgba final_color{ accumulation_buffer_[pixel_idx] * (1.f / total_samples) };


	if (debug_params.visualization_mode == VisualizationMode::kNone ||
		debug_params.visualization_mode == VisualizationMode::kDirectOnly)
	{
		final_color = final_color.Tonemap(debug_params.tone_map_operator);
		final_color = final_color.ToSrgb();
	}

	final_color.Clamp();
	// Write to surface
	context_->surface_info.pixel_buffer[px + (py * frame_data.width)] = SDL_MapRGB(
		context_->surface_info.pixel_format_details, nullptr,
		static_cast<uint8_t>(final_color.r * 255),
		static_cast<uint8_t>(final_color.g * 255),
		static_cast<uint8_t>(final_color.b * 255));
}

void SoftwarePathTracer::PresentDenoised()
{
	const SurfaceInfo& info{ context_->surface_info };
	const uint32_t pixel_count{ info.width * info.height };
	const float inv{ 1.f / static_cast<float>(context_->debug_params.accumulated_samples) };
	std::vector<float> color_buffer(pixel_count * 3);
	std::vector<float> albedo_buffer(pixel_count * 3);
	std::vector<float> normal_buffer(pixel_count * 3);
	std::vector<float> denoised;
	for (uint32_t i = 0; i < pixel_count; ++i)
	{
		const ColorRgba color{ accumulation_buffer_[i] * inv };
		const ColorRgba albedo{ aov_buffer_[i].albedo * inv };
		const Vector3 normal{ aov_buffer_[i].normal * inv };
		color_buffer[3 * i] = color.r; color_buffer[3 * i + 1] = color.g; color_buffer[3 * i + 2] = color.b;
		albedo_buffer[3 * i] = albedo.r; albedo_buffer[3 * i + 1] = albedo.g; albedo_buffer[3 * i + 2] = albedo.b;
		normal_buffer[3 * i] = normal.x; normal_buffer[3 * i + 1] = normal.y; normal_buffer[3 * i + 2] = normal.z;
	}
	const bool did_denoise{ denoiser_.Denoise(color_buffer, albedo_buffer, normal_buffer, denoised, info.width, info.height) };
	if (!did_denoise) std::cout << "Denoiser not available or failed to denoise." << std::endl;
	const std::vector<float>& src{ did_denoise ? denoised : color_buffer };
	for (uint32_t i = 0; i < pixel_count; ++i)
	{
		ColorRgba c{ src[3 * i], src[3 * i + 1], src[3 * i + 2] };
		c = c.Tonemap(context_->debug_params.tone_map_operator).ToSrgb();
		c.Clamp();
		info.pixel_buffer[i] = SDL_MapRGB(info.pixel_format_details, nullptr,
			static_cast<uint8_t>(c.r * 255), static_cast<uint8_t>(c.g * 255), static_cast<uint8_t>(c.b * 255));
	}
}