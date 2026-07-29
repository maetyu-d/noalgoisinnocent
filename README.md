# Recursive 3D Growth — offline C++ path tracer

This is a native C++17 port of the recursive architectural growth in the
original HTML generator. The procedural model stays deterministic by seed;
the canvas renderer is replaced by a multithreaded path tracer.

## Native macOS app

Build the GUI application:

```sh
./build_app.sh
open "build/Recursive Growth Studio.app"
```

The app provides live controls for the procedural structure, camera, materials,
and render quality. Rendering runs in the background, with progress, cancellation,
an image preview, and **Save PNG…**. The C++ renderer is embedded in the app
bundle, so the finished `.app` can be launched from Finder.

The background defaults to pure black. Lighting presets include softbox,
dramatic cool light, and warm directional light; material families include the
original palette, concrete, metal, clay, and ivory. The **Maximum** export preset
renders at 12,000 × 10,000 pixels.

The **Volumetric** structure mode ports the recursive full-3D subdivision
generator. It exposes Global Size, Recursive Scale, Feature Scale, Subdivision
Depth, and Void Probability while sharing every camera,
lighting, material, background, quality, and export control with the growth
modes.

The **Furniture** mode applies the same recursive volumetric subdivision to
functional furniture seeds. Available forms are Table + Two Chairs, Brutalist
Chair, Brutalist Bench, Brutalist Table, Brutalist Shelving, and Abstract
Structure. Essential supports and surfaces remain solid, while secondary braces
can inherit the algorithm's hollow-frame and void behavior. Frame Thickness is
available specifically for those hollow furniture cells.

## Build

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

No external libraries are required.

## Render

```sh
./build/growth_renderer --preset final --output growth.png
```

Useful examples:

```sh
# Fast preview
./build/growth_renderer --preset preview --seed 284731 --output preview.png

# High-resolution brutalist monochrome image
./build/growth_renderer --width 3840 --height 2160 --samples 1024 \
  --bounces 8 --mode brutalist --monochrome --seed 284731 --output final.png

# Ordered accretive structure with a different camera
./build/growth_renderer --mode ordered --yaw -35 --pitch 24 \
  --fov 38 --seed 91842 --output ordered.png
```

Run `growth_renderer --help` for every option. Rendering progress is printed
periodically. The output is an 8-bit sRGB PNG written directly by the program.

### Quality notes

- `--preset preview`: 960×640, 32 samples, 5 bounces.
- `--preset high`: 1920×1080, 256 samples, 7 bounces.
- `--preset final`: 3200×2000, 1024 samples, 9 bounces.
- `--preset maximum`: 12000×10000, 512 samples, 9 bounces.
- Increase `--samples` to reduce noise. Render time scales almost linearly.
- `--aperture 0` is pin-sharp. Values around `0.01–0.03` add subtle depth of field.
- `--anchors` controls the overall cloud size; `--depth` controls recursive detail.

The renderer includes a bounding-volume hierarchy, next-event lighting from a
large area light, cosine-weighted indirect illumination, Russian roulette,
anti-aliasing, optional depth of field, ACES-style tone mapping, and a procedural
studio environment.
