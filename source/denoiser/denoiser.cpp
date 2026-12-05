//==============================================================
//  Graphics Programming 1 (2026-2027)
//  Denoiser: thin wrapper around Intel Open Image Denoise (OIDN)
//==============================================================
#include "denoiser.h"
#include <iostream>

#ifdef GFX_HAS_OIDN
#include <OpenImageDenoise/oidn.hpp>
#endif

using namespace gfx;

#ifdef GFX_HAS_OIDN

struct Denoiser::Impl
{
	oidn::DeviceRef device{};
	oidn::FilterRef filter{};        // main filter: color + albedo + normal
	oidn::FilterRef albedo_filter{}; // prefilter: denoises the albedo AOV
	oidn::FilterRef normal_filter{}; // prefilter: denoises the normal AOV
	bool ok{ false };

	bool CheckError(const char* stage)
	{
		const char* message{ nullptr };
		if (device.getError(message) == oidn::Error::None)
			return true;
		std::cerr << "[OIDN] " << stage << " failed: " << (message ? message : "unknown error") << '\n';
		return false;
	}
};

Denoiser::Denoiser()
	: impl_{ std::make_unique<Impl>() }
{
	// CPU device: it can read our std::vector memory directly.
	// (A GPU device would need oidn::BufferRef copies instead.)
	impl_->device = oidn::newDevice(oidn::DeviceType::CPU);
	impl_->device.commit();
	if (!impl_->CheckError("Device creation"))
		return;

	impl_->filter = impl_->device.newFilter("RT");
	impl_->albedo_filter = impl_->device.newFilter("RT");
	impl_->normal_filter = impl_->device.newFilter("RT");
	impl_->ok = true;
}

bool Denoiser::IsAvailable() const
{
	return impl_ && impl_->ok;
}

bool Denoiser::Denoise(const std::vector<float>& color, std::vector<float>& albedo,
	std::vector<float>& normal, std::vector<float>& output,
	const uint32_t width, const uint32_t height)
{
	if (!IsAvailable() || width == 0 || height == 0)
		return false;

	const size_t count{ static_cast<size_t>(width) * height * 3 };
	if (color.size() < count || albedo.size() < count || normal.size() < count)
		return false;
	output.resize(count);

	// --- Prefilter the AOVs (in place) ---
	// Alpha blending, glass and the "follow specular" AOVs leave some noise in them.
	// Cleaning them first lets the main filter trust them fully (cleanAux below).
	oidn::FilterRef& albedo_filter{ impl_->albedo_filter };
	albedo_filter.setImage("albedo", albedo.data(), oidn::Format::Float3, width, height);
	albedo_filter.setImage("output", albedo.data(), oidn::Format::Float3, width, height);
	albedo_filter.set("quality", oidn::Quality::High);
	albedo_filter.commit();
	albedo_filter.execute();
	if (!impl_->CheckError("Albedo prefilter"))
		return false;

	oidn::FilterRef& normal_filter{ impl_->normal_filter };
	normal_filter.setImage("normal", normal.data(), oidn::Format::Float3, width, height);
	normal_filter.setImage("output", normal.data(), oidn::Format::Float3, width, height);
	normal_filter.set("quality", oidn::Quality::High);
	normal_filter.commit();
	normal_filter.execute();
	if (!impl_->CheckError("Normal prefilter"))
		return false;

	// --- Main filter ---
	// OIDN only reads color, but its API takes a non-const pointer.
	oidn::FilterRef& filter{ impl_->filter };
	filter.setImage("color", const_cast<float*>(color.data()), oidn::Format::Float3, width, height);
	filter.setImage("albedo", albedo.data(), oidn::Format::Float3, width, height);
	filter.setImage("normal", normal.data(), oidn::Format::Float3, width, height);
	filter.setImage("output", output.data(), oidn::Format::Float3, width, height);
	filter.set("hdr", true);                     // input is HDR radiance (tone mapping happens afterwards)
	filter.set("cleanAux", true);                // the AOVs were just prefiltered: trust them fully
	filter.set("quality", oidn::Quality::High);  // already the default, set explicitly for clarity
	filter.commit();
	filter.execute();
	return impl_->CheckError("Denoise");
}

#else // !GFX_HAS_OIDN

struct Denoiser::Impl {};

Denoiser::Denoiser() = default;

bool Denoiser::IsAvailable() const
{
	return false;
}

bool Denoiser::Denoise(const std::vector<float>&, std::vector<float>&,
	std::vector<float>&, std::vector<float>&, uint32_t, uint32_t)
{
	return false;
}

#endif // GFX_HAS_OIDN

Denoiser::~Denoiser() = default;
