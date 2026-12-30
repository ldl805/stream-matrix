# StreamMatrix

[![Latest Release](https://img.shields.io/github/v/release/ldl805/stream-matrix?color=blue&logo=github)](https://github.com/ldl805/stream-matrix/releases/latest)
[![GitHub Stars](https://img.shields.io/github/stars/ldl805/stream-matrix?style=social)](https://github.com/ldl805/stream-matrix/stargazers)
[![License: GPL v3](https://img.shields.io/badge/License-GPLv3-blue.svg)](https://www.gnu.org/licenses/gpl-3.0)
[![C++17](https://img.shields.io/badge/C%2B%2B-17-00599C?logo=cplusplus)](https://isocpp.org/)
[![Qt Framework](https://img.shields.io/badge/Qt-5.15-41CD52?logo=qt)](https://www.qt.io/)
[![Platform: Linux, Windows & Raspberry Pi](https://img.shields.io/badge/Platform-Linux%20%7C%20Windows%20%7C%20Raspberry%20Pi-C51A4A?logo=raspberrypi)](https://www.raspberrypi.com/)

**StreamMatrix** is a high-performance, low-latency video matrix application for monitoring multiple live **RTSP, RTSPS, RTMP, HTTP, and local video feeds** simultaneously. Built with Qt Quick (QML) and FFmpeg, it runs natively on **Linux (`x86_64` & `arm64`)**, **Windows (`x86_64`)**, **Docker**, and single-board computers like the **Raspberry Pi 4 & 5**.

> ⭐ **Enjoying StreamMatrix?** Please consider [**starring this repository on GitHub**](https://github.com/ldl805/stream-matrix)! Stars help others discover the project and motivate continued development.

---

## 🚀 What's New in v2.3.0

**v2.3.0** is a major stability, performance, and polish milestone featuring **80+ bug fixes** and **40+ performance, UX, and packaging improvements** across the entire codebase—including off-GUI-thread Raspberry Pi 5 DRM frame transfers, reliable ARM64 `hwaccel: auto` + software fallback, drag-to-pan while zoomed, `rtsps://` support, zero-overhead debug logging, debounced config saves, text-input-safe keyboard shortcuts, hardened non-root Docker images, and full deduplication of legacy `CCTV_Viewer` assets. See [CHANGELOG.md](CHANGELOG.md) for the full breakdown.

---

## 📦 Installation

Download pre-built packages from the [**Latest GitHub Release**](https://github.com/ldl805/stream-matrix/releases/latest):

| Platform | Architecture | Package Format | Quick Install / Usage |
| :--- | :--- | :--- | :--- |
| **Windows** | `x86_64` | `.exe` Installer / `.zip` Portable | Run `stream-matrix-<ver>-Windows-x86_64.exe` or extract the `.zip` archive |
| **Raspberry Pi OS / Debian** | `arm64` | `.deb` Package (`bookworm` / `trixie`) | `sudo apt install ./stream-matrix_<ver>_debian-<distro>_arm64.deb` |
| **Ubuntu** | `amd64` / `arm64` | `.deb` Package | `sudo apt install ./stream-matrix_<ver>_<arch>.deb` |
| **Generic Linux** | `x86_64` / `aarch64` | `.tar.gz` Archive | Extract archive and run `bin/stream-matrix` |
| **Docker** | `amd64` / `arm64` | Container Image | `docker run -p 127.0.0.1:6080:6080 -v ./config:/config liedel/stream-matrix:latest` |

---

## ✨ Key Features

- **Low-Latency Multi-Stream Engine**: Hardware-accelerated decoding (`drm`, `vaapi`, `d3d11va`, `dxva2`, or `auto` with automatic software fallback), off-GUI-thread HW→CPU frame transfers on Pi 5, multi-threaded ARM NEON / x86 software decoding, keyframe-aware queue management, and zero-overhead muted audio bypass.
- **Dual-Profile Sub-Stream Switching**: Configure both a primary `URL` and a lightweight `Sub-Stream URL` per camera—automatically displaying low-bandwidth sub-streams in grid view and switching to full resolution in full-screen.
- **Smart Watchdog & Frame-Preserving Reconnection**: Detects dropped connections or stalled feeds (15s stall tolerance for edge-of-range Wi-Fi cameras) with last-frame retention on transient drops, a subtle live reconnecting badge, exponential backoff with jitter, FFmpeg root-cause diagnostics, and an instant **Retry Now** button.
- **Live Stream Diagnostics HUD**: Toggle an on-screen overlay (<kbd>D</kbd>) showing real-time **FPS**, **Resolution**, **Codec**, **Hardware Acceleration `[HW]`**, and **Bitrate** per viewport (lazy-loaded with zero cost when hidden).
- **Flexible Layouts, Zoom/Pan & Presets**: Customizable $M \times N$ grids with cell spanning, `Ctrl+Wheel` digital zoom + click-and-drag panning with pinned overlays, repositionable left/right sidebar, preset carousel cycling, kiosk mode, and native **Wayland** & **X11** support.

---

## ⌨️ Keyboard Shortcuts

| Shortcut | Action |
| :--- | :--- |
| <kbd>F11</kbd> / <kbd>Double Click</kbd> | Toggle Full-Screen Mode |
| <kbd>Ctrl</kbd> + <kbd>Wheel</kbd> / <kbd>Drag</kbd> | Digital Zoom (up to 10×) & Click-and-Drag Pan |
| <kbd>D</kbd> | Toggle Stream Diagnostics HUD (FPS, Bitrate, Codec, Resolution) |
| <kbd>M</kbd> | Toggle Mute / Unmute for Selected Viewport |
| <kbd>Delete</kbd> | Clear Selected Viewport(s) |
| <kbd>Alt</kbd> + <kbd>1</kbd> .. <kbd>9</kbd> | Switch Directly to Preset 1–9 |
| <kbd>Alt</kbd> + <kbd>←</kbd> / <kbd>→</kbd> | Switch to Previous / Next Preset |
| <kbd>Space</kbd> | Pause / Resume Preset Carousel |
| <kbd>Esc</kbd> | Exit Full-Screen or Deselect Viewport |
| <kbd>Ctrl</kbd> + <kbd>Q</kbd> / <kbd>Q</kbd> / <kbd>Alt</kbd> + <kbd>F4</kbd> | Quit Application (`Q` / `M` / `D` / `Space` are automatically ignored while typing in text fields) |

---

## ⚙️ Recommended RTSP Configuration

In **Settings → Viewport → Default FFmpeg options**, the following defaults are pre-configured for reliable, low-latency RTSP streaming:

```text
-rtsp_transport tcp -fflags nobuffer -timeout 20000000 -probesize 5000000 -analyzeduration 5000000
```

> **Raspberry Pi 5 Note:** The BCM2712 CPU decodes H.264 streams in software using multi-threaded ARM NEON instructions, while HEVC/H.265 automatically uses the dedicated `rpi-hevc-dec` DRM hardware block with off-GUI-thread frame transfer. Leave `-hwaccel drm` off for H.264-only feeds.

---

## 🛠️ Building from Source

### Debian / Ubuntu / Raspberry Pi OS

```bash
# 1. Install build & runtime dependencies (compatible with Debian 12/13 & Ubuntu 22.04/24.04)
sudo apt update
sudo apt install -y \
    build-essential cmake pkg-config libgtest-dev libx11-dev libgl-dev \
    qtbase5-dev qtdeclarative5-dev qtmultimedia5-dev qttools5-dev qttools5-dev-tools \
    libqt5svg5 libqt5multimedia5-plugins \
    qml-module-qtquick2 qml-module-qtquick-layouts qml-module-qtquick-controls \
    qml-module-qtquick-controls2 qml-module-qtquick-dialogs qml-module-qtquick-window2 \
    qml-module-qt-labs-settings qml-module-qtmultimedia qml-module-qtgraphicaleffects \
    libavformat-dev libavcodec-dev libavutil-dev libswscale-dev libswresample-dev \
    libavdevice-dev libva-dev

# 2. Clone, configure, and compile (pass -DBUILD_TESTING=OFF to skip unit tests)
git clone https://github.com/ldl805/stream-matrix.git
cd stream-matrix
cmake -B build -S . -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
ctest --test-dir build --output-on-failure

# 3. Install system-wide (or launch locally via ./run.sh)
sudo cmake --install build
```

<details>
<summary><strong>Windows Build & Packaging (MSYS2 / UCRT64)</strong></summary>

```bash
# 1. Install toolchain, Qt 5, FFmpeg, GTest, and NSIS in MSYS2 UCRT64
pacman -S --needed \
    mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja \
    mingw-w64-ucrt-x86_64-pkgconf mingw-w64-ucrt-x86_64-gtest mingw-w64-ucrt-x86_64-nsis \
    mingw-w64-ucrt-x86_64-qt5-base mingw-w64-ucrt-x86_64-qt5-declarative \
    mingw-w64-ucrt-x86_64-qt5-multimedia mingw-w64-ucrt-x86_64-qt5-quickcontrols \
    mingw-w64-ucrt-x86_64-qt5-quickcontrols2 mingw-w64-ucrt-x86_64-qt5-graphicaleffects \
    mingw-w64-ucrt-x86_64-qt5-svg mingw-w64-ucrt-x86_64-qt5-tools mingw-w64-ucrt-x86_64-ffmpeg

# 2. Configure, build, and run unit tests
cmake -B build -S . -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
ctest --test-dir build --output-on-failure

# 3. Package standalone ZIP archive and NSIS installer
cpack --config build/CPackConfig.cmake -B build -G "ZIP;NSIS"
```
</details>

<details>
<summary><strong>Docker (Web UI via noVNC & Native X11/Wayland)</strong></summary>

StreamMatrix ships a hardened, non-root multi-architecture (`linux/amd64`, `linux/arm64`) Docker image (`liedel/stream-matrix`) that automatically runs a browser-accessible **noVNC Web UI** by default, or uses **native host X11/Wayland display passthrough** when a display socket is mounted.

```bash
# Quick start (Web UI at http://127.0.0.1:6080)
docker run -d \
  --name stream-matrix \
  --restart unless-stopped \
  --shm-size=512m \
  -p 127.0.0.1:6080:6080 \
  -e VNC_PASSWORD=changeme \
  -v ./config:/config \
  liedel/stream-matrix:latest

# Or using Docker Compose
docker compose up -d
```

Optional environment variables:
- `DISPLAY_MODE`: `auto` (default), `novnc`, or `native`
- `SCREEN_WIDTH` / `SCREEN_HEIGHT`: Virtual display resolution in noVNC mode (default `1920`×`1080`)
- `VNC_PASSWORD`: Protect noVNC/VNC access with a password (recommended when exposing beyond localhost)
- Pass `--device /dev/dri:/dev/dri` for GPU hardware decoding (VAAPI/DRM)

</details>

<details>
<summary><strong>Flatpak Build & Run</strong></summary>

```bash
sudo apt install -y flatpak flatpak-builder
flatpak remote-add --if-not-exists flathub https://dl.flathub.org/repo/flathub.flatpakrepo
flatpak install -y flathub org.kde.Platform//5.15-25.08 org.kde.Sdk//5.15-25.08

flatpak-builder --user --install --force-clean build-flatpak org.streammatrix.StreamMatrix.yaml
flatpak run org.streammatrix.StreamMatrix
```
</details>

---

## ⭐ Support the Project

If **StreamMatrix** is useful in your homelab, security setup, or Raspberry Pi dashboard, please **give it a star on GitHub**! Bug reports, feature requests, and pull requests are always welcome.

---

## 📜 Origins & License

- **StreamMatrix** is an independent, modernized fork of [**CCTV Viewer**](https://github.com/iEvgeny/cctv-viewer), originally created by **Evgeny S. Maksimov ([@iEvgeny](https://github.com/iEvgeny))**. We thank Evgeny for establishing the foundational architecture and QML AV pipeline.
- Licensed under the [GNU General Public License v3.0](LICENSE).
- Powered by [FFmpeg](https://ffmpeg.org/) (LGPL/GPL) and the [Qt Framework](https://www.qt.io/) (LGPLv3/GPLv3).
