---
name: github-actions
description: Kalahari CI/CD on GitHub Actions (Windows/Linux/macOS workflows, vcpkg, caching). Use when diagnosing CI failures or editing .github/workflows.
---

# GitHub Actions - Kalahari CI/CD

## Project CI Structure

```
.github/workflows/
├── ci-windows.yml    # windows-latest: MSVC + vcpkg (submodule) + Ninja, Debug+Release, 120 min, vcpkg binary cache
├── ci-linux.yml      # ubuntu-24.04: GCC + system packages from apt (NO vcpkg)
│                     #   job "build": Release, 100 min
│                     #   job "quality": the quality gate (pull requests), 20 min
│                     #   job "clang-tidy": the changed lines, 4 jobs in parallel (pull requests), 150 min
│                     #   job "analysis": sanitizers, coverage, SonarQube Cloud, 240 min
└── ci-macos.yml      # macos-15 + Xcode 16 (pinned): Clang + vcpkg (submodule) + Ninja, Debug+Release, 90 min
```

All workflows: trigger on push/PR to `main`/`develop` + `workflow_dispatch`; tests via
`ctest --output-on-failure` (Catch2 tests registered via `catch_discover_tests`); Release binaries uploaded as artifacts (7 days).

## Build Matrix

| Platform | Compiler | Dependencies | Build types |
|----------|----------|--------------|-------------|
| Windows | MSVC (`ilammy/msvc-dev-cmd`) | vcpkg, triplet `x64-windows`, binary cache key `windows-msvc-vcpkg-binary-v1-*` | Debug, Release |
| Linux | GCC (+ sanitizer/coverage/clang-tidy job) | apt: `qt6-base-dev`, `qt6-svg-dev`, `qt6-tools-dev`, `libspdlog-dev`, `nlohmann-json3-dev`, `libzip-dev`, `libcurl4-openssl-dev`, `libhunspell-dev`, `catch2`, `pybind11-dev`, ... | Release |
| macOS | Apple Clang | vcpkg (default triplet), cache key `macos-clang-vcpkg-v3-*` | Debug, Release |

## Dependencies (vcpkg.json)

Default feature `qt6`: `qtbase` (widgets, gui, network, openssl, sql; xcb/fontconfig on Linux),
`qtsvg`, `qttools` (all `>= 6.5.0`). Always: `curl`, `spdlog`, `nlohmann-json`, `hunspell`,
`libzip[bzip2]`, `catch2`, `python3`, `pybind11`. Versions pinned by `builtin-baseline`.

## Known Issues

- **macOS runner pinned (2026-10-03):** `macos-latest` moved to an Xcode whose clang rejects
  Qt 6.9.1 from vcpkg (`__yield` in `qyieldcpu.h`). The workflow pins `macos-15` + Xcode 16;
  unpin once the vcpkg baseline brings a Qt release with the upstream fix.

## Common Failure Patterns

### 1. vcpkg Cache Issues
**Symptom:** "vcpkg hash mismatch" or unexpected rebuild
**Solution:** Increment cache key version
```yaml
key: windows-msvc-vcpkg-v5-${{ hashFiles('vcpkg.json') }}  # v4 → v5
```

### 2. Qt6 Not Found
**Symptom:** "Could not find Qt6" during CMake configure
**Causes:**
- vcpkg install failed silently
- Wrong triplet
- Cache corrupted

**Solution:**
```yaml
# Ensure triplet matches platform
-DVCPKG_TARGET_TRIPLET=x64-windows  # or x64-linux, x64-osx
```

### 3. MSVC Not Found (Windows)
**Symptom:** "cl is not recognized" or MSVC errors
**Solution:** Ensure msvc-dev-cmd runs before CMake
```yaml
- uses: ilammy/msvc-dev-cmd@v1
  with:
    arch: x64
```

### 4. Timeout (90 min exceeded)
**Symptom:** Job cancelled after 90 minutes
**Causes:**
- vcpkg building from source (cache miss)
- Slow network

**Solution:**
- Check cache hit in logs
- Increase timeout if needed (max 360 min)

### 5. Permission Denied
**Symptom:** Cannot write to directory
**Solution:** Check working directory, use `${{ github.workspace }}`

### 6. Submodule Issues
**Symptom:** Missing files, CMake can't find sources
**Solution:**
```yaml
- uses: actions/checkout@v4
  with:
    submodules: recursive
```

## Best Practices

### Cache Configuration
```yaml
- uses: actions/cache@v4
  with:
    path: |
      vcpkg
      build/vcpkg_installed
    key: ${{ runner.os }}-vcpkg-v4-${{ hashFiles('vcpkg.json') }}-${{ matrix.build_type }}
    restore-keys: |
      ${{ runner.os }}-vcpkg-v4-${{ hashFiles('vcpkg.json') }}-
      ${{ runner.os }}-vcpkg-v4-
```

### Timeout
```yaml
timeout-minutes: 90  # Prevent runaway builds
```

### Matrix Strategy
```yaml
strategy:
  matrix:
    build_type: [Debug, Release]
  fail-fast: false  # Don't cancel other jobs if one fails
```

### Artifacts (Release only)
```yaml
- uses: actions/upload-artifact@v4
  if: matrix.build_type == 'Release'
  with:
    name: kalahari-${{ runner.os }}-${{ matrix.build_type }}
    path: build/bin/kalahari*
    retention-days: 7
```

## Workflow Template

```yaml
name: PLATFORM

on:
  push:
    branches: [ main, develop ]
  pull_request:
    branches: [ main, develop ]
  workflow_dispatch:

jobs:
  build:
    name: Platform Build & Test
    runs-on: platform-latest
    timeout-minutes: 90

    strategy:
      matrix:
        build_type: [Debug, Release]
      fail-fast: false

    steps:
    - uses: actions/checkout@v4
      with:
        submodules: recursive

    # Platform-specific setup...

    - name: Cache vcpkg
      uses: actions/cache@v4
      with:
        path: |
          vcpkg
          build/vcpkg_installed
        key: ${{ runner.os }}-vcpkg-v4-${{ hashFiles('vcpkg.json') }}-${{ matrix.build_type }}

    - name: Configure CMake
      run: |
        cmake -B build \
          -DCMAKE_BUILD_TYPE=${{ matrix.build_type }} \
          -DCMAKE_TOOLCHAIN_FILE=${{ github.workspace }}/vcpkg/scripts/buildsystems/vcpkg.cmake \
          -G Ninja

    - name: Build
      run: cmake --build build --config ${{ matrix.build_type }} --parallel

    - name: Test
      run: ctest --test-dir build --output-on-failure
```

## Debugging Tips

1. **Check cache hit:** Look for "Cache hit" vs "Cache miss" in logs
2. **vcpkg logs:** Check `build/vcpkg_installed/vcpkg/issue_body.md`
3. **CMake logs:** Check `build/CMakeCache.txt`
4. **Enable debug:** Add `ACTIONS_STEP_DEBUG: true` to secrets

## Links

- [GitHub Actions Docs](https://docs.github.com/en/actions)
- [vcpkg Documentation](https://vcpkg.io/en/docs/README.html)
- [ilammy/msvc-dev-cmd](https://github.com/ilammy/msvc-dev-cmd)
