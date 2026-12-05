# Android Platform Examples

Android examples using NativeActivity for both C and C++ APIs.

## Available Examples

### C Examples (`c/`)
- **cube/** - Rotating textured cube with depth testing
- **compute/** - Compute shader with animated texture

### C++ Examples (`cpp/`)
- **cube/** - Rotating textured cube with depth testing  
- **compute/** - Compute shader generating animated texture with post-processing

## Quick Start

```bash
# 1. Build native libraries and shaders
./scripts/build_android.sh

# 2. Build APK (C++ examples)
cd examples/platform/android/cpp/cube  # or: cpp/compute
./gradlew assembleDebug

# 3. Install on device
adb install app/build/outputs/apk/debug/app-debug.apk
```

## Remote Backend

Launch extras select the remote backend and its server, such as a `gfx_remote_server` on the same network:

```bash
adb shell am start -n com.example.gfx.cube.cpp/android.app.NativeActivity \
    -e backend remote -e remote 192.168.1.20:7380 -e token <token> -e encoding jpeg
```

`backend` is `vulkan` (default) or `remote`; `remote` is the server's address; `token` is the server's token;
`encoding` is `delta-lz4` (default), `jpeg` or `raw`; `validation` is `1` (default) or `0`. The packages are
`com.example.gfx.cube`, `com.example.gfx.compute`, `com.example.gfx.cube.cpp` and `com.example.gfx.compute.cpp`.

## View Logs

```bash
adb logcat -s GFX_CUBE_CPP      # C++ cube
adb logcat -s GFX_COMPUTE_CPP   # C++ compute
```

## Requirements

- Android NDK r27+ (for C++20 support)
- Java 17 (for Gradle)
- Device with Vulkan support
