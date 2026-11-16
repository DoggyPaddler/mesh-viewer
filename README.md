# Mesh Viewer

A C++ OpenGL mesh viewer with Blinn-Phong, PBR Basic, and PBR Metallic shading, texture workflows, and environment-map lighting (OpenEXR).

## Features

- OBJ mesh loading and in-app mesh upload.
- Texture set workflow (`diffuse/normal/glossiness/specular`).
- Rendering modes:
	- Blinn-Phong
	- PBR Basic
	- PBR Metallic
- Environment map lighting with EXR support.
- GUI controls for camera/light/material parameters.
- CPU-side AO baking integrated into shading.

## Dependencies

This project uses:

- C++14
- CMake (>= 3.5)
- OpenGL 3.3 Core Profile
- GLFW (via vendored NanoGUI submodule tree)
- NanoGUI (vendored in `lib/nanogui`)
- Eigen
- SOIL (vendored in `lib/soil`)
- OpenEXR (`ImfRgbaFile` / `IlmImf`)
- macOS Cocoa/Carbon frameworks (for current desktop build + file dialog)

## Install (macOS)

Install required system packages:

```bash
brew install cmake eigen openexr
```

Build:

```bash
cmake -S . -B build
cmake --build build -j4
```

Run:

```bash
./build/mesh-viewer
```

## Project Libraries

- `lib/nanogui`: GUI system and OpenGL helpers.
- `lib/soil`: image loading for texture maps.
- `Eigen`: matrix/vector math.
- `OpenEXR`: HDR environment map loading.

## Usage

### Mouse / Camera

- Mouse wheel: zoom camera in/out.
- Right mouse drag: rotate model.
- `Shift + Right mouse drag`: orbit camera around scene center.
- `Shift + drag` (without right button mode): move light position in camera plane.

### GUI Panels

- `Render Options`: switch between Blinn-Phong / PBR Basic / PBR Metallic.
- `Textures`: pick texture set or color workflow.
- `Assets`: choose/delete mesh, open new OBJ.
- `Light` popup:
	- `Env. Map`: choose/open/delete EXR environment maps.
	- `Light`: point-light intensity and XYZ controls.

### Interface Overview

#### Main UI Overview

The base UI layout with default controls and environment-enabled shading:

![Figure 1. Baseline interface under environment lighting: global GUI layout, diffuse/specular controls, and AO-aware shading baseline on Stanford Bunny.](docs/screenshots/01-view.png)

### Render Options

#### Render Mode Switcher (Blinn / PBR Basic / PBR Metallic)

The `Render Options` submenu for switching shading models:

![Figure 2. Rendering mode ablation entry point: Blinn-Phong, PBR Basic, and PBR Metallic selection for controlled BRDF comparison.](docs/screenshots/02-view.png)

### Texture Workflow

#### Texture Workflow Entry

The `Textures` menu supports colorwheel mode and texture-set mode:

![Figure 3. Texture workflow gateway: transition from analytic colorwheel mode to physically-textured material mode.](docs/screenshots/03-view.png)
![Figure 4. Texture pipeline switch control: explicit submenu branch for loading full PBR texture sets.](docs/screenshots/04-view.png)

### Asset Workflow

#### Asset Management (OBJ List / Delete / Open)

`Assets` supports list selection, remove (`x`), and loading new models:

![Figure 5. Asset management panel: multi-mesh list with remove/open operations enabling reproducible geometry-level comparisons.](docs/screenshots/05-view.png)

### Lighting Workflow

#### Light Submenu Structure (Environment Map + Point Light)

`Light` is organized into environment map selection and point-light parameter controls:

![Figure 6. Lighting control decomposition: environment illumination selector coupled with point-light intensity and XYZ position parameters.](docs/screenshots/06-view.png)
![Figure 7. Environment map dataset management: EXR list with delete and open actions for rapid HDRI replacement.](docs/screenshots/07-view.png)

Environment-map switching changes global image-based lighting immediately:

![Figure 8. Environment map condition A: neutral-white background with focused highlights, illustrating reduced color cast and stable AO contrast.](docs/screenshots/08-view.png)
![Figure 9. Environment map condition B: blue-dominant HDRI producing stronger cool-tint reflections and altered indirect lighting distribution.](docs/screenshots/09-view.png)

#### Texture Library Management

Texture presets can be listed, removed, and loaded from disk:

![Figure 10. Texture library browser: multi-preset material catalog with remove/open controls for controlled appearance benchmarking.](docs/screenshots/10-view.png)

### Material Presets (PBR Basic)

#### Material Preset Results

Examples of different texture/material presets on the same model:

![Figure 11. Preset JT-19228 in PBR Basic: pronounced micro-normal relief with broad specular lobes and moderate metallic response.](docs/screenshots/11-view.png)
![Figure 12. Preset metal4 in PBR Basic: high-contrast metallic flakes, sharper specular peaks, and stronger grazing-angle reflections.](docs/screenshots/12-view.png)
![Figure 13. Preset black_L10 in PBR Basic: dark dielectric-metal hybrid appearance with compressed albedo and persistent specular hotspots.](docs/screenshots/13-view.png)

### Environment And Material Interaction

#### Environment + Material Interaction

The same material under different environment maps produces very different reflections and color response:

![Figure 14. Outdoor HDRI condition: warm-ground/cool-sky split lighting with smoother reflection gradients across curved regions.](docs/screenshots/14-view.png)
![Figure 15. Indoor industrial HDRI condition: high-frequency reflected structures and stronger local highlights on metallic facets.](docs/screenshots/15-view.png)

### Multi-Mesh Support

#### Different Mesh With Same Pipeline

A different model (`sample2.obj`) under the same rendering/texture pipeline:

![Figure 16. Cross-geometry validation on cloth mesh: identical shading stack demonstrating transferable AO and specular behavior.](docs/screenshots/16-view.png)
![Figure 17. Cloth-mesh variant view: preserved wrinkle normal detail and coherent highlight tracking under fixed PBR parameters.](docs/screenshots/17-view.png)

### Texture Folder Format

Each texture set directory should include:

- `diffuse.png`
- `normal.png`
- `glossiness.png`

### Text-controlled procedural materials

Install the generator dependency:

```bash
python3 -m pip install -r scripts/requirements.txt
```

Generate a material from a Chinese or English description:

```bash
python3 scripts/generate_pbr_material.py \
  --prompt "深蓝色织物，上面有白色花卉图案，粗糙度 0.75" \
  --size 1024 \
  --output textures/blue_floral_fabric
```

Supported description concepts include stone, metal, painted metal, fabric,
colors, matte/polished finishes, wear, rust, and several patterns (floral,
stripes, checker, dots, hexagon, and scratches).
- `specular.png`

## Automatic Screenshot Capture (macOS)

An automation script is included:

- Script: `scripts/capture_screenshots.sh`
- Output: `docs/screenshots/`

Make executable once:

```bash
chmod +x scripts/capture_screenshots.sh
```

Capture 3 screenshots from the `mesh-viewer` window:

```bash
./scripts/capture_screenshots.sh
```

Useful options:

```bash
./scripts/capture_screenshots.sh --count 5 --interval 2
./scripts/capture_screenshots.sh --output-dir docs/screenshots
./scripts/capture_screenshots.sh --no-launch
./scripts/capture_screenshots.sh --manual
```

Notes:

- The script captures the app window bounds via AppleScript (`System Events`) and uses `screencapture`.
- If Accessibility permission is denied, the script automatically falls back to manual window picking mode.
- On first run, macOS may ask for Accessibility permission for your terminal app.

## Troubleshooting

- Build error about OpenEXR headers/library:
	- Ensure `brew install openexr` completed.
- App launches but textures look wrong:
	- Check texture folder contains the 4 expected files listed above.
- No environment lighting effect:
	- Confirm an EXR is selected under `Light -> Env. Map` and environment mode is active.
- Error `osascript is not allowed assistive access (-25211)`:
	- Enable your terminal in System Settings -> Privacy & Security -> Accessibility.
	- Or run manual mode: `./scripts/capture_screenshots.sh --manual`
