# Installation

!!! abstract "TL;DR"
    - To get the viewer, the recorder and the tools: build from source.
    - To instrument a Python program: install the Python package, which also brings `rtm_gui`
      and `rtm_recorder`.
    - To instrument a C++ program: create the Conan package `real-time-monitor` and link
      against it.

Linux and macOS are supported.

## Build from source

You need CMake 3.28 or newer, Conan 2.10 or newer, and a compiler with C++23 support for the
viewer (GCC 13 or newer on Linux, Apple Clang on macOS). The library itself only needs C++17.

The viewer uses GLFW, which the build downloads from GitHub the first time you configure.
On Debian or Ubuntu, install the libraries it needs:

```bash
sudo apt-get install libwayland-dev libxkbcommon-dev libx11-dev libxrandr-dev \
    libxinerama-dev libxcursor-dev libxi-dev libgl-dev
```

On macOS, install the Xcode Command Line Tools with `xcode-select --install`.

Then, from the repository root:

```bash
./setup_build.sh build
cmake -B build -DCMAKE_TOOLCHAIN_FILE=build/toolchain.cmake -DCMAKE_BUILD_TYPE=Release -DBUILD_MONITOR=ON
cmake --build build -j
```

`setup_build.sh` picks the newest compiler it finds, writes a Conan profile and a CMake
toolchain file into `build/`, and installs the dependencies there. Configure CMake in the
same directory: it looks for the Conan files in its own build directory.

!!! warning "Pass `-DBUILD_MONITOR=ON`"
    The generated `toolchain.cmake` sets `CMAKE_SYSTEM_NAME`, so CMake treats every build
    that uses it as a cross-compilation, even a native one. `BUILD_MONITOR` defaults to `OFF`
    when cross-compiling: without the option, the build skips the viewer.

The build produces:

| Path | What it is |
|:-----|:-----------|
| `build/monitor/rtm_gui` | The viewer |
| `build/tools/recorder/rtm_recorder` | The recorder |
| `build/tools/generator/rtm_generator` | Writes synthetic probe data, to try the viewer |
| `build/lib/librtm.a` | The probe library |

### Build options

| Option | Default | Effect |
|:-------|:--------|:-------|
| `BUILD_MONITOR` | `ON`, or `OFF` when cross-compiling | Builds `rtm_gui` |
| `BUILD_TOOLS` | `ON` | Builds `rtm_recorder` and `rtm_generator` |
| `BUILD_TESTS` | `ON` | Builds `rtm_test`; run it with `ctest --test-dir build` |

### Cross-compile for ARM64 Linux

`setup_build.sh` can target ARM64 Linux boards from an x86_64 host. Install the cross
compiler first (`sudo apt install gcc-aarch64-linux-gnu g++-aarch64-linux-gnu`), then:

```bash
./setup_build.sh build_aarch64 --target linux-aarch64
cmake -B build_aarch64 -DCMAKE_TOOLCHAIN_FILE=build_aarch64/toolchain.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build_aarch64 -j
```

This builds the library, the recorder and the generator for the board. Run the viewer on
your workstation and copy the `.tick` files to it.

## Python package

The package provides the `real_time_monitor` module and installs `rtm_gui` and
`rtm_recorder` next to your Python interpreter.

```bash
pip install real-time-monitor
```

Releases lag behind the main branch. To get the viewer described in this guide, build the
package from a checkout instead. This needs CMake 3.30 or newer and, on Linux, the GLFW
libraries listed above:

```bash
pip install .
```

`uv pip install .` works as well. The package build runs `setup_build.sh` itself. To keep
the build directory between two installs and avoid a full rebuild, prepare it once and pass
it to the build. This form disables build isolation, so `scikit-build-core`, `nanobind` and
`conan` must already be installed in the environment:

```bash
./setup_build.sh /tmp/build
uv pip install --no-build-isolation -Cbuild-dir=/tmp/build -v .
```

Check the installation:

```bash
python -c "from real_time_monitor import Probe"
rtm_recorder --help
```

## Use the library in a C++ project

The Conan recipe is in `conan/all`. Create the package in your local Conan cache, reusing
the profile written by `setup_build.sh` (here with the version `dev`):

```bash
./setup_build.sh build
conan create conan/all --build=missing --version dev -pr:b build/profile.txt -pr:h build/profile.txt
```

The package contains the `rtm` library and `rtm_recorder`, but not the viewer. Require it
from your project:

```ini
[requires]
real-time-monitor/dev

[generators]
CMakeDeps
CMakeToolchain
```

```cmake
find_package(real-time-monitor REQUIRED)
target_link_libraries(my_app PRIVATE real-time-monitor::real-time-monitor)
```

The package also defines the imported target `real-time-monitor::rtm_recorder`, for example
to start the recorder from a test. Next: [Instrument a loop](../user-guide/probe.md).
