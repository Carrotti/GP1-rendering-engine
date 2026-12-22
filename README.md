# Graphics Programming 1 Rendering Engine

A C++20 rendering engine with three interchangeable renderers: a CPU path tracer, a CPU rasterizer and an OpenGL rasterizer. All three share the same scene, camera and material system.

![Path traced scene](readme-img/path-tracer.png)

## Renderers

### Software path tracer

- Progressive, multithreaded global illumination
- Uniform, cosine-weighted and GGX importance sampling, switchable at runtime
- Direct light sampling (next event estimation) and Russian roulette
- Reflection and refraction, with Beer-Lambert absorption inside glass
- Alpha cutouts, alpha blending and tinted shadows through thin glass
- Environment map lighting and emissive materials
- BVH-accelerated triangle meshes
- Denoising with Intel Open Image Denoise, guided by albedo and normal buffers

### Software rasterizer

- Triangle rasterization written from scratch on the CPU
- Depth buffer and perspective-correct attribute interpolation
- Triangle lists and strips, with configurable face culling
- Alpha cutouts and sorted alpha blending

### Hardware rasterizer

- OpenGL with GLSL shaders
- Reversed depth buffer
- Point, trilinear and anisotropic texture filtering
- Alpha cutouts and alpha blending
- Up to 8 directional lights
- OpenGL debug output in debug builds

### Shared

- Unlit, Lambert and metallic/roughness PBR materials
- Model loading through Assimp
- Reinhard and ACES tone mapping

## Building

You need:

- Python 3
- Visual Studio with the C++ workload (the default setup uses MSVC)
- CMake 3.25 or newer
- A CPU with AVX2
- For the hardware rasterizer, a GPU with OpenGL support (4.6 recommended)

1. Open a command prompt in the repo folder and run the setup script:

   ```bat
   python bootstrap.py
   ```

   It creates a virtual environment, installs Conan and, if needed, Ninja, then downloads the libraries and generates the CMake presets for debug and release. If it asks for `ludus-server` credentials and you have none, answer `n` to use Conan Center instead.

2. Open the repo folder in Visual Studio, pick a CMake preset, then build and run `GraphicsProgramming`.

You only need to run the script again after a clean or when the dependencies change.

If you start the executable by hand, run it from its own folder, because it loads `resources/` relative to the working directory.

Use a release build for the path tracer. Debug builds are much slower.

## Choosing a renderer

The renderer is selected at compile time. Uncomment exactly one of these lines at the top of `source/main.cpp`, then rebuild:

```cpp
#define SOFTWARE_PATH_TRACER
//#define SOFTWARE_RASTERIZER
//#define HARDWARE_RASTERIZER
```

The scenes for each renderer are listed further down in the same file.

## Controls

The key bindings and camera controls are printed to the console at startup.

## Project structure

```
source/
  main.cpp      Entry point, renderer and scene selection
  core/         Asset loading, textures, timing and other shared code
  scene/        Scenes and primitives
  shading/      Materials and debug views
  renderers/    The three renderers and the ray intersection code
  denoiser/     Open Image Denoise wrapper
  bvh/          tinybvh (third party)
external/oidn/  Open Image Denoise (third party)
resources/      Shaders and scene assets
```

## Beyond the course

The renderers follow the course material. I added these parts on top of it:

- **Denoising:** integrated the Open Image Denoise library.
- **BVH acceleration:** integrated the tinybvh library.
- **Emissive materials**
- **Partial frame rendering:** the path tracer can spread one pass over several frames to stay responsive. It is off by default; set `_WHOLE_FRAME_RENDER` to `0` in `source/renderers/software_path_tracer.cpp` to turn it on.
- **Wireframe and BVH debug views** 

## Known limitations

- Glass is perfectly smooth and gets no direct light sampling, so it takes longer to converge.
- Solid glass blocks shadow rays, so light that refracts through it only arrives through random bounces.
- The hardware rasterizer only supports triangle meshes and directional lights.

## Credits

Built for the Graphics Programming 1 course (2026-2027) at Howest, Digital Arts and Entertainment, on top of the course framework by Matthieu Delaere.

Libraries: [tinybvh](https://github.com/jbikker/tinybvh), [Open Image Denoise](https://www.openimagedenoise.org), [SDL3](https://www.libsdl.org), [Assimp](https://github.com/assimp/assimp), [glad](https://github.com/Dav1dde/glad), [spdlog](https://github.com/gabime/spdlog) and [stb](https://github.com/nothings/stb).

The framework code is copyright Matthieu Delaere, all rights reserved. Third-party libraries keep their own licenses.
