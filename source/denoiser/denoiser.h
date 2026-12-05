//==============================================================
//  Graphics Programming 1 (2026-2027)
//  Denoiser: thin wrapper around Intel Open Image Denoise (OIDN)
//==============================================================
#ifndef DENOISER_HEADER
#define DENOISER_HEADER

//--- Standard Includes ---
#include <cstdint>
#include <memory>
#include <vector>

namespace gfx
{
	// Wraps OIDN's "RT" filter with albedo + normal AOVs.
	// When GFX_HAS_OIDN is not defined this compiles to a no-op (IsAvailable() == false),
	// so the project still builds on machines without the library.
	class Denoiser final
	{
	public:
		Denoiser();
		~Denoiser();
		Denoiser(const Denoiser&) = delete;
		Denoiser& operator=(const Denoiser&) = delete;

		[[nodiscard]] bool IsAvailable() const;

		// All buffers are tightly packed RGB floats (width * height * 3).
		//  color  : linear HDR radiance, averaged over samples, BEFORE tone mapping
		//  albedo : albedo in [0, 1], averaged over samples
		//  normal : world-space normal in [-1, 1], averaged over samples
		// albedo and normal are prefiltered (denoised) IN PLACE first, so they are modified.
		// Returns false when OIDN is unavailable or reports an error; output is then not valid.
		bool Denoise(const std::vector<float>& color, std::vector<float>& albedo,
			std::vector<float>& normal, std::vector<float>& output,
			uint32_t width, uint32_t height);

	private:
		struct Impl;
		std::unique_ptr<Impl> impl_;
	};
}
#endif //DENOISER_HEADER
