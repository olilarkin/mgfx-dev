# Linux Setup

For preset builds use CMake 3.25+, Ninja, ccache and a C++20 toolchain
with `std::format` and `std::span`. Check the versions supplied by your
distribution and [initialize the submodules](../README.md#building)
before configuring.

## Ubuntu/Debian

### Install Dependencies

```bash
sudo apt-get update && sudo apt-get install -y \
    build-essential git cmake ninja-build pkg-config clang ccache python3 \
    libasound2-dev libpulse-dev libaudio-dev libfribidi-dev libjack-dev \
    libsndio-dev libx11-dev libxext-dev libxrandr-dev libxcursor-dev \
    libxfixes-dev libxi-dev libxss-dev libxtst-dev libxkbcommon-dev \
    libdrm-dev libgbm-dev libgl1-mesa-dev libgles2-mesa-dev libegl1-mesa-dev \
    libdbus-1-dev libibus-1.0-dev libudev-dev libthai-dev \
    libfontconfig1-dev libfreetype-dev libglu1-mesa-dev \
    libx11-xcb-dev libxcb1-dev libxcb-xkb-dev \
    libpipewire-0.3-dev libwayland-dev libdecor-0-dev liburing-dev
```

For optional WebView support, also install the WebKitGTK 4.1 and GTK 3
development packages. CMake skips the Linux backend if it cannot find
both, even when `MGFX_ENABLE_WEBVIEW=ON`.

```bash
sudo apt-get install -y libwebkit2gtk-4.1-dev libgtk-3-dev
```

### Build

```bash
cmake --preset release
cmake --build --preset release
```

## Fedora

### Install Dependencies

```bash
sudo dnf install gcc gcc-c++ git cmake ninja-build clang ccache python3 \
    alsa-lib-devel fribidi-devel pulseaudio-libs-devel pipewire-devel \
    libX11-devel libXext-devel libXrandr-devel libXcursor-devel libXfixes-devel \
    libXi-devel libXScrnSaver-devel libXtst-devel dbus-devel ibus-devel \
    systemd-devel mesa-libGL-devel libxkbcommon-devel mesa-libGLES-devel \
    mesa-libEGL-devel vulkan-devel wayland-devel wayland-protocols-devel \
    libdrm-devel mesa-libgbm-devel libusb1-devel libdecor-devel \
    pipewire-jack-audio-connection-kit-devel libthai-devel \
    fontconfig-devel freetype-devel libxcb-devel
```

Fedora 40+ also needs: `zlib-ng-compat-static`

## Arch Linux

### Install Dependencies

```bash
sudo pacman -S base-devel git cmake ninja clang ccache python \
    alsa-lib hidapi ibus jack libdecor libthai fribidi libgl libpulse \
    libusb libx11 libxcursor libxext libxfixes libxi libxinerama \
    libxkbcommon libxrandr libxrender libxss libxtst mesa pipewire \
    sndio vulkan-headers wayland wayland-protocols fontconfig freetype2
```

## openSUSE Tumbleweed

### Install Dependencies

```bash
sudo zypper in gcc gcc-c++ git cmake ninja clang ccache python3 \
    libunwind-devel libusb-1_0-devel Mesa-libGL-devel libxkbcommon-devel \
    libdrm-devel libgbm-devel pipewire-devel libpulse-devel sndio-devel \
    Mesa-libEGL-devel alsa-devel xwayland-devel wayland-devel \
    wayland-protocols-devel libthai-devel fribidi-devel \
    fontconfig-devel freetype2-devel libxcb-devel
```

## Troubleshooting

### Missing Skia Libraries

If you get errors about missing Skia libraries (e.g., `libskia.a`), the prebuilt Skia package for your architecture may not be available yet. Check the [skia-builder releases](https://github.com/olilarkin/skia-builder/releases) for available platforms.

### Wayland Support

For Wayland support, ensure these packages are installed:
- `libwayland-dev` (Ubuntu/Debian)
- `wayland-devel wayland-protocols-devel` (Fedora)
- `wayland wayland-protocols` (Arch)

### Camera Support

Camera capture requires V4L2 (Video4Linux2), which is included in the Linux kernel. No additional packages are needed, but you may need to add your user to the `video` group:

```bash
sudo usermod -a -G video $USER
```

Log out and back in for the group change to take effect.
