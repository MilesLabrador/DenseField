# DenseField Setup Guide

Comprehensive step-by-step instructions for integrating DenseField into your Unreal Engine 5 project.

## Prerequisites

- **Unreal Engine 5.7+** (download from [Epic Games Launcher](https://www.epicgames.com/))
- **Xcode 14+** with Command Line Tools
- **Git** (for cloning the repository)
- A `.npz` NeRF model file (e.g., from [PlenOctree dataset](https://github.com/akar-studios/plenoctree))

## Installation Steps

### 1. Clone or Download DenseField

```bash
cd ~/Documents/GitHub
git clone https://github.com/MilesLabrador/DenseField.git
# or download as ZIP from GitHub
```

### 2. Create or Open a UE5.7+ Project

**Option A: New Project**
```bash
# Via Epic Games Launcher:
# - Create New Project → Blank (C++)
# - Select UE5.7
# - Choose Mac as platform
# - Name: MyNeRFProject
```

**Option B: Existing Project**
```bash
# Just open your existing UE5 project
```

### 3. Copy the Plugin

```bash
# Copy DenseField plugin to your project
cp -r ~/Documents/GitHub/DenseField/Plugins/DenseField \
      ~/Documents/Unreal\ Projects/MyNeRFProject/Plugins/

# Verify structure
ls -la ~/Documents/Unreal\ Projects/MyNeRFProject/Plugins/DenseField/
```

Expected structure:
```
Plugins/
├── DenseField/
│   ├── Binaries/
│   ├── Intermediate/
│   ├── Shaders/
│   ├── Source/
│   ├── NeRFVolRendPlugin.uplugin
│   └── ...
```

### 4. Regenerate the Visual Studio Solution

```bash
cd ~/Documents/Unreal\ Projects/MyNeRFProject

# Delete old build artifacts
rm -rf Binaries Intermediate Build *.sln

# Regenerate
/Volumes/UEDRIVE/Epic\ Games/UE_5.7/Engine/Build/BatchFiles/Mac/Build.sh \
  MyNeRFProjectEditor Mac Development \
  ~/Documents/Unreal\ Projects/MyNeRFProject/MyNeRFProject.uproject
```

**Note:** Replace:
- `/Volumes/UEDRIVE/...` with your actual UE5.7 installation path
- `MyNeRFProject` with your actual project name
- Path to your `.uproject` file

**Expected build time:** 3–10 minutes (first build is slowest due to plugin compilation)

### 5. Open the Project in UE5 Editor

```bash
# Option A: Via command line
/Volumes/UEDRIVE/Epic\ Games/UE_5.7/Engine/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor \
  ~/Documents/Unreal\ Projects/MyNeRFProject/MyNeRFProject.uproject

# Option B: Via Epic Games Launcher
# - Launch → Projects → MyNeRFProject
```

### 6. Enable the DenseField Plugin

1. In the UE5 editor, go to **Edit → Plugins**
2. Search for **"DenseField"**
3. Click the **Enable** checkbox
4. Restart the editor when prompted

After restart, you should see "DenseField" in the Plugins list with a green checkmark.

### 7. Prepare Your NeRF Model Data

1. **Obtain a `.npz` model file:**
   - Download from [PlenOctree Dataset](https://github.com/akar-studios/plenoctree) (e.g., `lego.npz`)
   - Or export from your own NeRF training pipeline

2. **Place in your project:**
   ```bash
   cp ~/Downloads/lego.npz \
       ~/Documents/Unreal\ Projects/MyNeRFProject/Content/
   ```

3. **Or store elsewhere and note the path** — you'll specify it in component properties

### 8. Create a Test Level

1. **Create a new level:**
   - File → New Level
   - Select "Blank Level"
   - Save as `TestNeRF.umap`

2. **Add a NeRF Actor to the scene:**
   - Right-click in Outliner
   - Select "Actor → Place Actor"
   - Or drag from Content Browser

3. **Add NeRF Render Component:**
   - Select the Actor in Outliner
   - Details Panel → **Add Component**
   - Search for **"NeRF Render Component"**
   - Click to add

### 9. Configure the NeRF Component

In the **Details Panel**, set these properties:

| Property | Value | Notes |
|----------|-------|-------|
| **NeRF Origin In World** | `(245, 245, 200)` | Position of NeRF (0,0,0) in UE5 world, cm |
| **Cm Per NeRF Unit** | `100.0` | Scale: 1 NeRF unit = 100 cm (= 1 meter) |
| **Step Size** | `0.001` | Ray march step size (smaller = higher quality, slower) |
| **Sigma Threshold** | `0.001` | Density threshold for early exit |
| **Stop Threshold** | `0.995` | Opacity threshold (stop when opaque) |

**Finding the right NeRF Origin:**
- Import the `.npz` in an external tool (e.g., Python/Jupyter) to see bounding box
- Or place camera at different positions and adjust until NeRF appears

### 10. Add Post-Process Material

The NeRF output must be composited over the scene using the post-process material:

1. **Create a Post Process Volume:**
   - Place → Post Process Volume
   - In Details, enable **"Unbound"** (so it covers entire world)

2. **Add the composite material:**
   - Details → Rendering Features → **Post Process Materials**
   - Click **+ Add Element**
   - Material: Search for **M_NeRFComposite**
   - Priority: `1`

3. **Verify the material was created:**
   - It should be in `Plugins/DenseField/Content/` or auto-generated

### 11. Test Your Setup

1. **Press Play** (or click "Play in Editor")
2. **Expected result:**
   - NeRF model appears at NeRF Origin position
   - Correct perspective as camera moves
   - View-dependent lighting (subtle color shifts with camera angle)
   - Proper occlusion with scene geometry

3. **Troubleshooting:**
   - If blank: Check NeRF Origin position
   - If slow: Increase Step Size (lower quality but faster)
   - If black: Verify `.npz` file path and format

## Advanced Configuration

### Adjusting Rendering Quality

| Parameter | Effect | Trade-off |
|-----------|--------|-----------|
| **Step Size** ↓ | Higher quality | Slower render |
| **Sigma Threshold** ↑ | Skip empty regions faster | May miss detail |
| **Stop Threshold** ↓ | More translucent, blended | May show noise |

### Using Custom Models

1. Export your trained NeRF to `.npz` (PlenOctree format)
2. Copy to project Content folder
3. Update NeRF component path property
4. Adjust **Cm Per NeRF Unit** and **NeRF Origin** to match model scale

### Combining with UE5 Geometry

1. Model your scene in UE5 (static meshes, landscapes, etc.)
2. Add NeRF component as described
3. Layer the post-process material
4. NeRF will composite correctly with proper occlusion

### Performance Optimization

- Use **CPU path** for offline renders (via native standalone executable)
- Use **Metal GPU path** for real-time in UE5 (automatic on macOS)
- Profile with **Stat Unit** in UE5 console to identify bottlenecks

## Native Development (Optional)

For CPU/Metal standalone development outside UE5:

```bash
cd ~/Documents/GitHub/DenseField/native

# Build with CMake
cmake -S . -B build
make -C build

# Run (generates output.ppm / output.png)
./build/NeRFVolRend
```

See `native/CMakeLists.txt` for build options.

## Troubleshooting

### "Plugin failed to load"
```
Error: Could not find compiled DLL/dylib for plugin
```
**Solution:**
- Regenerate Visual Studio solution: `rm -rf Binaries Intermediate && Build.sh ...`
- Ensure Xcode and Metal SDK are installed: `xcode-select --install`
- Check UE5 build logs: `~/Documents/Unreal\ Projects/MyNeRFProject/Saved/Logs/`

### "NeRF not visible"
- ✓ Component is added to an Actor
- ✓ `.npz` file path is correct and readable
- ✓ NeRF Origin is near where NeRF actually is (try `(0, 0, 0)` first)
- ✓ Post-process material is applied
- ✓ Camera is close enough (typically 100–500 cm from origin)

### "Incorrect colors or lighting"
- Check Spherical Harmonics are enabled in component
- Verify `.npz` contains SH coefficients (not just density)
- Try adjusting **Sigma Threshold** and **Stop Threshold**

### "Occlusion not working"
- Post-process material must be in an **Unbound** Post Process Volume
- Material must be `M_NeRFComposite` (not a custom material)
- Check render target format (RGBA16f or RGBA32f)
- See [Plugins/DenseField/DEPTH_OCCLUSION_WRITEUP.md](Plugins/DenseField/DEPTH_OCCLUSION_WRITEUP.md) for Metal-specific details

### "Slow performance"
- Increase **Step Size** (trade quality for speed)
- Lower resolution render target
- Use GPU path (Metal) instead of CPU
- Profile with UE5 stat tools: `stat scenerendering`, `stat rendering`

## Platform Support

| Platform | Status | Notes |
|----------|--------|-------|
| **macOS (Apple Silicon)** | ✅ Tested | Primary development platform |
| **macOS (Intel)** | ✅ Tested | Metal still available |
| **Windows** | 🚧 Planned | Requires DX12 backend port |
| **Linux** | 🚧 Planned | Requires Vulkan backend |

## Next Steps

1. Read [README.md](README.md) for architecture overview
2. Explore `Plugins/DenseField/Source/` for implementation details
3. Check `Plugins/DenseField/DEPTH_OCCLUSION_WRITEUP.md` for occlusion strategy
4. Experiment with different NeRF models and scenes

## Getting Help

- **Issue tracker:** GitHub Issues (if public)
- **Documentation:** See `Plugins/DenseField/` for additional writeups
- **Contact:** mileslabrador@latemirage.com

---

**Last Updated:** May 2026
