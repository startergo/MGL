# MGL Project Context

## Project Overview

**MGL (Mesa Graphics Layer on Metal)** is an OpenGL 4.6 implementation that runs on Apple's Metal framework. It enables desktop OpenGL applications to work on macOS through hardware-accelerated rendering.

### Purpose
- Provides **desktop OpenGL 4.6** on macOS where Apple only supports OpenGL 4.1
- Enables Linux OpenGL applications to run in QEMU VMs with Metal acceleration
- Dual-path architecture: **ANGLE ES Mode** (OpenGL ES 3.0) and **MGL Core Mode** (Desktop OpenGL 4.6)

---

## Project Structure

```
MGL/
├── MGL/                          # Main source code
│   ├── Code/                     # Core implementation
│   ├── Code/ObjC/                # Objective-C Metal bridge code
│   └── Code/GLSL/                # Shader compatibility layer
├── MGL Tests/                    # Test suite (25+ tests)
├── external/                     # Dependencies
│   └── glfw/                     # GLFW submodule (Linux app compatibility)
├── patches/                      # 24 integrated patch files
├── docs/                         # Additional documentation
├── MGL.xcodeproj/               # Xcode project
├── build-mgl-stack.sh            # Main build script
├── Makefile                      # MGL build configuration
├── README.md                     # Core documentation
├── INTEGRATION.md                # Architecture details
└── BUILD-MGL-STACK.md            # Build process guide
```

---

## Architecture Overview

### Dual-Path Rendering System

| Mode | Environment Variable | Path | Use Case |
|------|---------------------|------|----------|
| **ANGLE ES Mode** | `gl=es` | OpenGL ES 3.0 → ANGLE → Metal | Guest OpenGL ES, lightweight apps |
| **MGL Core Mode** | `gl=core` (default) | Desktop OpenGL 4.6 → MGL → Metal | Full desktop OpenGL 4.6 features |

### Core Components

1. **Dispatch Tables**: OpenGL functions route through dispatch tables to MGL implementations
2. **State Processing**: `processGLState` translates OpenGL state to Metal on each draw call
3. **ObjC Bridge**: C code calls Objective-C methods for Metal API access
4. **SPIRV Translation**: GLSL shaders converted using glslang/SPIRV tools
5. **Shader Compatibility Layer**: Automatic GLSL 1.40 → 3.30+ upgrade

### Integration Points

```
QEMU (cocoa.m)
    ↓ (dynamic library loading)
libepoxy (runtime backend selection)
    ↓ (based on QEMU display option)
    ├── ANGLE (gl=es)
    └── MGL (gl=core)
            ↓
    virglrenderer (guest→host translation)
            ↓
        Metal (GPU rendering)
```

---

## Build System

### Build Strategy
- **Shallow clones** (~200MB) instead of depot_tools (~20GB) - 99% size reduction
- **Incremental builds** with `.patched` marker files
- **Build order**: ANGLE → libepoxy → virglrenderer → QEMU

### Build Script
```bash
./build-mgl-stack.sh          # Main build script
```

### Key Build Features
- Automatic resumption from last successful step
- Parallel build where possible
- Detects existing builds to skip completed steps

---

## Dependencies

| Component | Version | Purpose |
|-----------|---------|---------|
| ANGLE | Latest | OpenGL ES on Metal (ES mode) |
| libepoxy | Modified | Runtime backend selection (MGL vs ANGLE) |
| virglrenderer | Patched | Guest-to-host OpenGL translation |
| QEMU | Patched | Virtualization with MGL integration |
| GLFW | Modified | Window/context creation for tests |
| glslang | Latest | GLSL → SPIRV compilation |
| SPIRV-Cross | Latest | SPIRV → Metal shader translation |

---

## Development Workflow

### Building
```bash
cd /Users/macbookpro/gist-linux-on-apple-silicon/MGL
./build-mgl-stack.sh
```

### Running Tests
```bash
# Run MGL test suite
./MGL\ Tests/run-tests.sh

# QEMU test with ES mode
QEMU_GL=es ./run.sh

# QEMU test with Core mode
QEMU_GL=core ./run.sh
```

### QEMU Integration
```bash
# ES Mode (ANGLE)
QEMU_GL=es ./run.sh

# Core Mode (MGL desktop OpenGL)
QEMU_GL=core ./run.sh
```

---

## Key Architectural Decisions

### 1. Dispatch Table Pattern
Clean separation between OpenGL API and implementation. All OpenGL functions go through dispatch tables that route to MGL implementations.

**File**: `MGL/Code/dispatch.c`

### 2. Runtime Backend Selection
libepoxy dynamically selects between MGL and ANGLE based on `QEMU_GL` environment variable.

**Files**: `libepoxy/` patches, `QEMU/hw/display/cocoa.m`

### 3. Automatic Shader Upgrade
Legacy GLSL 1.40 shaders are automatically upgraded to GLSL 3.30+ for SPIR-V compatibility.

**File**: `MGL/Code/GLSL/` directory

### 4. ObjC Bridge Pattern
C implementation code calls Objective-C methods for Metal API access through a bridge layer.

**File**: `MGL/Code/ObjC/` directory

### 5. State Processing on Draw
OpenGL state is translated to Metal state objects on every draw call via `processGLState()`.

**File**: `MGL/Code/state.c`

---

## Patch System

All patches are stored in `patches/` directory with detailed documentation:

### Build System Patches (8 patches)
- ANGLE macOS build fixes

### Integration Patches (5 patches)
- `libepoxy-runtime-backend-selection.patch` - Runtime MGL/ANGLE selection
- `mgl-integration.patch` - MGL library integration
- `qemu-mgl-integration.patch` - QEMU dynamic loading
- `virglrenderer-mgl.patch` - Guest→host translation
- `angle-integration.patch` - ANGLE ES mode support

### Incremental Build Markers
- `.patched` files track completed build steps
- Build script resumes from last successful step

---

## Common Patterns

### Adding a New OpenGL Function
1. Add function declaration to `MGL/Code/gl.h`
2. Implement in appropriate category file (`MGL/Code/texture.c`, `buffer.c`, etc.)
3. Add to dispatch table in `MGL/Code/dispatch.c`
4. Add ObjC bridge method in `MGL/Code/ObjC/` if Metal API needed
5. Add test case in `MGL Tests/`

### Debugging State Issues
- State processing happens in `processGLState()` in `MGL/Code/state.c`
- Each draw call triggers state translation
- Check Metal state objects are created correctly
- Verify dispatch table routing

### Shader Issues
- GLSL → SPIRV conversion in shader compatibility layer
- Check `MGL/Code/GLSL/` for translation logic
- Verify glslang/SPIRV-Cross integration

---

## Testing

### Test Categories
- **Basic**: Clear color, draw arrays
- **Textures**: 2D, 3D, cube maps
- **Shaders**: Vertex, fragment, geometry
- **FBO**: Render targets, blitting
- **Buffers**: VBO, EBO, UBO
- **Advanced**: Tessellation, compute shaders

### Running Tests
```bash
cd MGL\ Tests/
./run-tests.sh
```

---

## Important Notes

### macOS Limitations
- Apple only supports OpenGL 4.1 natively
- MGL provides OpenGL 4.6 on top of Metal
- No official Vulkan support on macOS (use Metal via MoltenVK)

### Performance Considerations
- State translation on every draw call has overhead
- Shader compilation to SPIRV takes time
- Metal frame pacing differences vs native OpenGL

### Known Issues
- Some GL 4.6 features may not be fully implemented
- Tessellation shader support varies
- Compute shader limitations

---

## Related Files in Parent Project

- `run-fixed.sh` - QEMU launch script
- `test-mgl.sh` - MGL test runner
- `rebuild-mesa.sh` - Mesa rebuild script
- `vm-rebuild-mesa.sh` - VM Mesa rebuild
- `INTEGRATION.md` - Full architecture documentation (parent level)

---

**Last Updated**: 2025-12-25
**Project Status**: Active Development
**Primary Maintainer**: startergo

## Agent skills

### Issue tracker

Issues and specs live as local markdown files under `.scratch/<feature-slug>/` in this repo. See `docs/agents/issue-tracker.md`.

### Triage labels

Default vocabulary: `needs-triage`, `needs-info`, `ready-for-agent`, `ready-for-human`, `wontfix`, recorded as a `Status:` line in each issue file. See `docs/agents/triage-labels.md`.

### Domain docs

Single-context: `GLOSSARY.md` and `docs/adr/` at the repo root. See `docs/agents/domain.md`.
