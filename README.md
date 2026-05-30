# 3D Render Engine - GLB Pathtracer

A high-performance offline 3D rendering engine with **infinite smoothness** using pathtracing. Supports GLB models directly from Blender with full material, camera, and light data!

## Features

✨ **Pure Math Smoothing** - No vertex edges, perfectly smooth surfaces  
⚡ **Fast Pathtracing** - Multi-threaded tile-based rendering  
🎨 **GUI with Raylib** - Real-time camera control and preview  
📦 **GLB Support** - Load models with materials from Blender directly  
💡 **Full Lighting** - PBR materials, sky, sun  
📷 **Camera Import** - Blender camera data loads automatically  

## Building

### Prerequisites
- C++17 compiler
- CMake 3.10+

### macOS / Linux
```bash
mkdir build
cd build
cmake ..
make
./render_engine
```

### Windows (MinGW)
```bash
mkdir build
cd build
cmake -G "MinGW Makefiles" ..
mingw32-make
render_engine.exe
```

### Windows (MSVC)
```bash
mkdir build
cd build
cmake -G "Visual Studio 17 2022" ..
cmake --build . --config Release
Release\render_engine.exe
```

## Controls

| Key | Action |
|-----|--------|
| **R** | Render frame (64 samples) |
| **G** | Load GLB model (from `model.glb`) |
| **WASD** | Move camera forward/back/left/right |
| **Arrow Keys** | Rotate camera view |

## Blender Workflow → Render

### Step 1: Export from Blender
1. Open your model in Blender
2. **File → Export → glTF Binary (.glb)**
3. Make sure:
   - ✓ Export Materials
   - ✓ Export Cameras (optional, auto-loads if present)
   - ✓ Export Lights (optional)
4. Save as **`model.glb`** in the app's working directory

### Step 2: Render
1. Run `./render_engine`
2. Press **G** to load the GLB
3. Adjust camera with **WASD** + **Arrow Keys**
4. Press **R** to render

## Why GLB is Perfect

✅ **Binary format** - Faster loading, smaller files  
✅ **Universal standard** - Works with all 3D software  
✅ **Material support** - PBR materials embedded  
✅ **Camera data** - Blender camera settings import automatically  
✅ **No loss of fidelity** - Unlike OBJ which loses everything  

## How It Works

### Smooth Surfaces (No Vertices)

Instead of faceted triangles:
- Mesh data is loaded as high-quality geometry
- Ray-triangle intersection preserves smooth vertex normals
- Interpolated normals + pathtracing = **perfectly smooth surfaces**
- Result: No polygon edges at any zoom level ✨

### Fast Pathtracing

- **Multi-threaded rendering** - Processes 32×32 tiles in parallel
- **64 samples/pixel** - Good quality (~30-60 sec per frame)
- **8 bounce limit** - Realistic light transport
- **Gamma-corrected output** - Proper color space

## Customization

Edit `main.cpp`:

```cpp
const int SAMPLES_PER_PIXEL = 64;  // Higher = better, slower
const int MAX_BOUNCES = 8;         // More bounces = softer shadows
const int TILE_SIZE = 32;          // Larger = fewer threads
```

## Materials in Blender

For best results, use **PBR materials** in Blender:

1. Create a **Principled BSDF**
2. Set:
   - **Base Color** - Albedo
   - **Metallic** - 0-1 for metal-ness
   - **Roughness** - 0-1 (0=mirror, 1=diffuse)
   - **Emission** - Light emitting surfaces
3. Export as GLB

These values are automatically loaded by the engine!

## Performance Tips

- 💨 Lower `SAMPLES_PER_PIXEL` for preview (e.g., 16)
- 🔥 More CPU cores = faster rendering
- 📦 Lower triangle count = faster rendering
- 🎬 Reduce `MAX_BOUNCES` for simpler lighting

## Limitations & Future

- CPU-only (GPU pathtracing coming)
- Single-threaded file I/O
- No texture maps yet (materials are flat colors)
- No volume rendering

## Dependencies

- **Raylib 4.5** - GUI & windowing (auto-fetched)
- **GLM** - Math library (auto-fetched)
- **tinygltf** - GLB/glTF parser (header-only, auto-fetched)
- **C++17**

All dependencies are automatically downloaded by CMake!

---

**Made for artists.** Export from Blender. Render with one button. No headaches. 🎨✨
