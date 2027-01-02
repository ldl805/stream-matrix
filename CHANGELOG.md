# Changelog

All notable changes to **StreamMatrix** are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [2.3.1] - 2027-01-01

> **Release Summary:** More reliable, lower-overhead background update checks with 24-hour local caching and static release manifest lookups.

### Changed
- **24-Hour Update Check Cooldown & Caching**: Throttled startup update checks to at most once every 24 hours and cached the latest available version locally in settings, eliminating redundant network requests on repeated restarts while still displaying update notifications immediately.
- **Rate-Limit-Free Update Manifest**: Switched the update checker to fetch a lightweight `version.json` release asset (with automatic fallback to the GitHub REST API), avoiding GitHub's 60 req/hr unauthenticated API rate limit on shared networks and NAT gateways.

## [2.3.0] - 2026-12-29

> **Release Summary:** Comprehensive stability, Raspberry Pi / ARM64 performance, UI polish, and Docker/packaging hardening release — delivering **80+ bug fixes** and **40+ performance, UX, and infrastructure improvements** across the AV/FFmpeg engine, C++ core, QML UI, and release pipelines.

### Added
- **Drag-to-Pan While Zoomed**: Zoomed video viewports (`Ctrl+Wheel`) now support click-and-drag panning with automatic boundary re-clamping on window/sidebar resize, while keeping title badges, diagnostics HUD, and reconnect overlays pinned and crisp.
- **Compact Frame-Preserving Reconnect Indicator**: Added a subtle bottom-right pulsing badge when a stream is reconnecting with `preserveFrame` active (`hasVideo === true`), so transient drops and stall recoveries are clearly visible without flashing black.
- **`rtsps://` Support**: Treated `rtsps://` identically to `rtsp://` for real-time pacing, TCP transport defaults, and low-latency demuxer options.

### Changed — Performance & Efficiency
- **Off-GUI-Thread HW→CPU Transfer & Reduced CMA Pressure**: Moved `av_hwframe_transfer_data()` onto the per-stream video decoder thread for DRM/non-GLX paths (Raspberry Pi 5 HEVC) and reduced `MAX_PENDING_FRAMES` from `6` to `3`, keeping the GUI thread responsive and releasing hardware surfaces immediately.
- **Zero-Overhead Debug Logging & Decoder Allocations**: Guarded `logDebug()` behind `isDebugEnabled()`, cached `rttiTypeName<T>()` to eliminate per-call `__cxa_demangle` allocations, reused a scratch `AVFramePtr` in the decoder drain loop, waited on `m_loaderThread` once instead of per packet, and dropped muted audio frames before posting to the GUI thread.
- **Smarter QML & Settings Performance**: Wrapped the per-viewport diagnostics HUD in a `Loader`, bound `clip` only when zoomed, debounced `QSettings` layout JSON saves (`250 ms`), avoided throwaway `ViewportsLayoutModel` allocations per preset, switched `m_framePaceTimer` to `Qt::CoarseTimer`, and extracted `qmlav` into a shared static library so unit tests no longer recompile it.
- **Legacy `CCTV_Viewer` Deduplication**: Removed duplicate `CCTV_Viewer` QML modules, legacy singleton registrations, and redundant `.svg`/`.ico` assets (~150 KB binary savings), and fixed `Compact` theme QRC aliasing to point directly at `StreamMatrix`.

### Fixed
- **AV/FFmpeg Engine**: Fixed `QmlAVDecoder::m_thread` teardown data race, `hwaccel: "auto"` ARM64 Linux `drm` fallback and `avcodec_open2()` software fallback, `QmlAVVideoBuffer_GPU::map()` re-map failure, unchecked `av_frame_get_buffer()` in `swsScale()`, cross-track `clock.leftPts` audio resampling distortion and `AV_NOPTS_VALUE` UB, unchecked `QmlAVResampler` / `AVDictionaryPtr::toString()` returns, `QmlAVPlayer::play()` with `autoLoad=true, autoPlay=false`, non-live `EndOfMedia` infinite loops, `QmlAVWaitingQueue` `takeFront()`/`clear()` race, and `QmlAVHWOutput_VAAPI_GLX` null checks.
- **C++ Core & Qt Models**: Fixed `Ctrl+C` quitting the app inside text fields (plus bare `M`/`D`/`Space` shortcut collisions), `Context::m_config` dual-singleton UAF hazard, `SingleApplication` UID-based lockfile key, `EventFilter` dangling `m_watched` pointer, `ViewportsLayoutModel::normalize()` Qt Model-View contract & item leaks, `setData()`/`set()` signal wiring, and `resize()`/`remove()` overflow/null guards.
- **QML UI & JS Utilities**: Fixed `Qt.Key_Delete` leaving `name` and `subUrl` streaming after camera deletion, `Player.qml` reconnect overlay width binding loop, `SideBar.qml` `TextField` binding breakage and wrong-camera `onEditingFinished` overwrites, `SettingsDialog.qml` 1000× `DoubleValidator` range bug, `PresetIndicator.qml` undefined `pressed` & broken `currentIndex` binding, last-preset deletion crash, compact+fullscreen 48px edge click interception, and `utils.js` negative option parsing (`-threads -1`) & `ifLeftToRight()` typo.
- **Docker, Packaging & CI**: Hardened Docker image with non-root `streammatrix` user, `127.0.0.1:6080` default bind, `-localhost` on `x11vnc`, secure `0600` VNC passwdfile, `git` in builder, `libqt5multimedia5-plugins`, `HEALTHCHECK`, and `entrypoint.sh` trap/GPU-detection fixes; fixed `run.sh` Wayland `DISPLAY` handling, duplicate `.desktop` install, `QT_QML_DEBUG` in Debian `RelWithDebInfo`, synced `debian/control` & `snap/snapcraft.yaml` deps/build flags, and made CI/release workflows prerelease-safe.

## [2.2.3] - 2026-12-13

> **Release Summary:** Faster, smoother RTSP stream reconnection with last-frame retention on transient drops, retry jitter, and clean stall timer resets.

### Changed
- **Faster Initial Reconnect & Jitter**: Reduced default `reconnectInterval` in `QmlAVPlayer` from `6000 ms` to `1500 ms` with up to `250 ms` randomized jitter to prevent simultaneous reconnect spikes against shared NVRs/HomeBases.
- **Seamless First-Attempt Frame Retention**: Updated `QmlAVPlayer::cleanup(bool preserveVideoFrame)` to keep the last decoded video frame on screen during the initial fast reconnect attempt (clearing the surface and displaying the reconnect overlay if attempt 1 fails), with automatic `QVideoSurfaceFormat` reset if resolution or pixel format changes on recovery.
- **Clean Stall Watchdog Recovery**: Preserved the 15s stalled-feed watchdog tolerance for edge-of-range Wi-Fi cameras while preserving the last frame on stall-triggered reconnects and resetting `m_timeSinceLastVideoFrame` cleanly on automatic reconnect attempts.

## [2.2.2] - 2026-12-04

> **Release Summary:** Universal full-screen camera expansion across all matrix layouts, stability bug fixes, and frame/option/UI efficiency optimizations.

### Changed
- **Universal Matrix Full-Screen Expansion**: Fixed `ViewportsLayout.qml` so any multi-camera matrix (`1xN`, `Nx1`, `2x2`, `3x3`, `4x4`, non-square grids) can expand any camera to fill the entire viewscreen (`root`) rather than confining expansion to `2x2`+ or the grid's `GridLayout` bounding box.
- **Persistent `SwsContext` & Cached HW Transfer Formats**: Moved `SwsContext` caching and `av_hwframe_transfer_get_formats()` caching into `QmlAVVideoDecoder` so scaling contexts and HW transfer formats are reused across frames instead of reallocated per frame.
- **Direct Option Lookups & Sidebar State Cache**: Replaced full-map `std::string` scans in `QmlAVOptions::find()` with direct `QVariantMap::constFind()` lookups, and cached parsed `SideBar` item collapse state in `SideBar.qml`.
- **Background Presentation Suspension**: Added `presentationEnabled` to `QmlAVPlayer` so hidden background grid cells skip `QVideoFrame` conversion and surface presentation while one camera is full-screen, keeping live connections active without triggering the stall watchdog.

### Fixed
- **Ctrl+Wheel Full-Screen Focus Race**: Focused the viewport before setting `fullScreen = true` in `ViewportsLayout.qml` so `onFocusChanged` does not immediately exit full screen on unfocused cells.
- **Null-Safety & Metrics Fixes**: Added null checks for `av_pix_fmt_desc_get()` in `QmlAVPixelFormat`, null `avFormatCtx` guard in `QmlAVDemuxer::load()`, zero-height guard in `layoutRatio`, and bitrate reset to `0` when stalled in `QmlAVDemuxer::bitrate()`.

## [2.2.1] - 2026-11-21

> **Release Summary:** Migrates Windows CI and release builds to MSYS2 `UCRT64` and updates Debian/Snap packaging metadata to `stream-matrix`.

### Changed
- **Windows MSYS2 UCRT64 Migration**: Migrated GitHub Actions CI and Release Windows builds from deprecated `MINGW64` to `UCRT64` (`mingw-w64-ucrt-x86_64-*`) after MSYS2 dropped Qt5 packages from `MINGW64`.
- **Debian & Snap Packaging Metadata**: Synced `debian/changelog` with all StreamMatrix releases, updated `debian/control`, `debian/copyright`, `debian/*.ex`, and `snap/snapcraft.yaml` from `cctv-viewer` to `stream-matrix`, and cleaned up `.github/FUNDING.yml`.

## [2.2.0] - 2026-11-14 — The Sidebar Update

> **Release Summary:** *The Sidebar Update* — Repositionable left/right sidebar docking and sidebar loading fix.

### Added
- **Repositionable Left/Right Sidebar Docking**: Added persistent `sidebarPosition` (`"left"` / `"right"`) support with a one-click **Move sidebar left / right** toggle in the sidebar header (`SideBar.qml`) and a **Dock sidebar on the left side** option in **Settings** (`SettingsDialog.qml`). Both the sidebar expansion direction and video grid layout adapt dynamically (`RootWindow.qml`).

### Fixed
- **Sidebar Loading (`id` Collision)**: Fixed a duplicate `id` (`versionFrame`) in `SideBar.qml` that prevented the sidebar from loading and expanding.

## [2.1.4] - 2026-11-13

> **Release Summary:** Low-latency RTSP smoothness and uptime overhaul—replacing single-slot frame overwrites with a bounded 6-frame adaptive PTS frame pacer, expanding packet queue headroom (`160` packets) so keyframe-aware dropping spans full camera GOPs without false multi-second sync stalls, raising decoder frame headroom (`24`), preserving RTSP connections across video surface resets, handling `AVERROR(EAGAIN)` in the demuxer/decoder loops, and disabling redundant RTP TCP packet reordering buffers.

### Changed
- **Bounded 6-Frame Adaptive PTS Frame Pacer in `QmlAVPlayer`**: Replaced the single-slot `m_pendingVideoFrame` overwrite in `onFrameDecoded()` with a bounded 6-frame FIFO deque (`m_pendingVideoFrames`) and a `Qt::PreciseTimer` PTS pacer that spaces out network arrival bursts by their frame PTS intervals (with gentle catch-up compression when 3+ frames queue up) so frames are not skipped within the same VSync while keeping latency minimal.
- **GOP-Spanning Packet Queue Headroom (`VIDEO_PACKETS_LIMIT 160`)**: Increased `VIDEO_PACKETS_LIMIT` from `32` to `160`, `AUDIO_PACKETS_LIMIT` from `32` to `64`, and `VIDEO_FRAMES_LIMIT` from `8` to `24`. Steady-state latency remains unaffected (0–2 packets in queue), while TCP jitter bursts are absorbed without triggering false GOP purges and 2–4 second keyframe sync stalls.
- **Zero-Delay RTSP TCP Demuxer Options**: Added `reorder_queue_size=0` and `max_delay=500000` for real-time RTSP streams and lowered default probing to `analyzeduration=1000000` (1s) and `probesize=500000` (500 KB).
- **Unobtrusive Update Notification**: Added a lightweight, non-blocking release check in the expanded sidebar header (`SideBar.qml`) that quietly displays an `Update available: vX.Y.Z` link when a newer GitHub release is published.

### Fixed
- **Preserve RTSP Connection on Surface Presentation Failure**: Changed `QmlAVPlayer::frameHandler()` to stop and re-initialize the `QAbstractVideoSurface` when `present()` returns `false` instead of calling `cleanup()` and tearing down the live RTSP connection.
- **Transient `AVERROR(EAGAIN)` Handling**: Treated `AVERROR(EAGAIN)` in `QmlAVDemuxer` as a transient condition (1 ms yield and continue) instead of fatal stream termination, and looped `avcodec_send_packet` `EAGAIN` frame draining in `QmlAVDecoder::worker()` so buffered multi-threaded frames never drop packets.
- **Null-Safe Sync Predicate**: Added an explicit null check on `AVPacketPtr` inside `QmlAVDecoder::setKeyframeAwareDrop()`.

## [2.1.3] - 2026-11-03

> **Release Summary:** Low-latency RTSP stream probing and instant first-keyframe lock—deferring `AVFMT_FLAG_NOBUFFER` until after `avformat_find_stream_info()` so the initial IDR keyframe is retained for immediate decoding while eliminating multi-second probe buffering during live playback, resetting the demuxer interrupt timer before stream analysis, and immediately tearing down real-time RTSP sockets on server `EndOfMedia` (`RTCP BYE`).

### Changed
- **Deferred `AVFMT_FLAG_NOBUFFER` & Low-Latency RTSP Probing (`1.5s` / `1 MB`)**: Reduced default real-time `analyzeduration` from `5000000` (5s) to `1500000` (1.5s) and `probesize` from `5000000` (5 MB) to `1000000` (1 MB), and deferred `AVFMT_FLAG_NOBUFFER` until immediately after `avformat_find_stream_info()` completes so the initial IDR keyframe read during probing is preserved for instant first-frame decode without buffering live playback.
- **Immediate Real-Time Socket Teardown on `EndOfMedia` (`AVERROR_EOF`)**: Skipped `waitForEmptyPacketQueue()` drain on `AVERROR_EOF` for real-time streams so RTSP sockets send `TEARDOWN` immediately when an embedded camera/HomeBase sends `RTCP BYE`, and promoted `End of media` and demuxer timeout events to visible `Info`/`Warning` log entries.

### Fixed
- **Demuxer Interrupt Timer Reset Before Stream Info Probing**: Added `m_interruptCallback.resetTimer()` between `avformat_open_input()` and `avformat_find_stream_info()` in `QmlAVDemuxer::load()` so RTSP connection handshake time does not eat into the stream-analysis timeout budget.
- **QML `Connections` Signal Handler Syntax**: Updated `Player.qml` `Connections` handlers to explicit `function onFoo()` syntax to eliminate Qt 5.15 QML runtime deprecation warnings.

## [2.1.2] - 2026-10-26

> **Release Summary:** Major under-the-hood RTSP streaming efficiency and concurrency overhaul for Raspberry Pi 5 and single-board computers (SBCs)—featuring zero-allocation packet moves, lazy decoder thread creation, demuxer-level muted audio discard (`AVDISCARD_ALL`), automatic Pi 5 DRM hardware HEVC decoding with zero-`swscale` NEON transfer, GUI frame coalescing, staggered grid startup, and fixes for the interactive **"Retry Now"** button and live HUD bitrate metrics.

### Changed — Under-the-Hood Improvements (RTSP & Raspberry Pi 5 / SBC Efficiency)
- **Zero-Allocation `AVSmartPtr` Moves & Direct Worker Dispatch**: Refactored `AVSmartPtr` (`AVPacketPtr` / `AVFramePtr`) move semantics to transfer `m_ref` ownership in $O(1)$ without heap-allocating/freeing `AVPacket` structs on every move, added a persistent `m_currentArgs` slot in `QmlAVWaitingQueue::takeFront()`, and replaced per-packet `std::tuple_cat` copies in `QmlAVTask` with direct `std::apply` dispatch.
- **Lazy Decoder Thread Creation & Muted Audio Stream Discard (`AVDISCARD_ALL`)**: Deferred worker thread creation in `QmlAVDecoder` until a stream is actively opened (eliminating idle threads for empty grid tiles and muted audio streams) and configured `AVStream::discard = AVDISCARD_ALL` on muted audio tracks so FFmpeg skips demuxing audio RTP packets at the parser level.
- **Removed Per-Packet Worker `std::this_thread::yield()`**: Eliminated unconditional `std::this_thread::yield()` calls after every task iteration in `QmlAVThread`, preventing hundreds of unnecessary voluntary context switches per second across multi-camera grids while retaining condition-variable sleep when queues are empty.
- **Raspberry Pi 5 Hardware HEVC Decoding (`AV_HWDEVICE_TYPE_DRM`) & `AV_CODEC_FLAG2_FAST`**:
  - Automatically selects `AV_HWDEVICE_TYPE_DRM` on ARM64 Linux when decoding HEVC (`AV_CODEC_ID_HEVC`) via the Pi 5 `rpi-hevc-dec` hardware block while keeping multi-threaded NEON software decode for H.264.
  - Updated `QmlAVVideoFrame::swPixelFormat()` to query `av_hwframe_transfer_get_formats()` when the hardware `sw_format` uses proprietary tiled layouts (`AV_PIX_FMT_RPI4_8` / `SAND128`), transferring directly into Qt-native `AV_PIX_FMT_YUV420P` via FFmpeg's NEON `unsand` routine with zero `swscale` conversion overhead.
  - Enabled `AV_CODEC_FLAG2_FAST` for real-time video streams and added graceful fallback to software decoding if hardware device initialization fails.
- **GUI Video Frame Coalescing**: Added `m_pendingVideoFrame` coalescing in `QmlAVPlayer` so at most one `presentPendingVideoFrame()` call is queued per viewport on the GUI thread at a time; if a burst of decoded frames arrives before the next VSync, intermediate frames are superseded before any `av_hwframe_transfer_data`, `sws_scale`, or OpenGL texture upload occurs.
- **Staggered Grid Startup, Low-Duty Reconnect Spinner & Corrupt Packet Discard**: Staggered `Player.qml` initial stream startup timers (`100 + (viewportIndex % 16) * 60` ms) to avoid simultaneous RTSP handshake spikes on layout switches, replaced dual 60 FPS continuous `RotationAnimator`s on offline tiles with a single 4 Hz stepped `Timer`, and enabled `AVFMT_FLAG_DISCARD_CORRUPT` on real-time streams.

### Added
- **Live Real-Time RTSP Bitrate Measurement**: Added atomic packet byte-rate tracking in `QmlAVDemuxer` so the Diagnostics HUD (<kbd>D</kbd>) reports live kbps for RTSP streams where FFmpeg leaves container-level `avFormatCtx->bit_rate` at `0`.

### Fixed
- **Interactive "Retry Now" Button on Failed Streams**: Fixed `ViewportsLayout.qml` stacking its full-viewport `MouseArea` above `playerContainer` and swallowing mouse hover/click events intended for `Player.qml`'s **"Retry Now"** button; prevented fast double-clicks on **"Retry Now"** from toggling fullscreen and prevented `QmlAVPlayer::retry()` from double-incrementing `reconnectAttempt`.
- **Demuxer `avFormatCtx` Thread-Safety Race**: Fixed a data race / potential use-after-free where `QmlAVPlayer::updateMetrics()` read `m_context->avFormatCtx` on the GUI thread while `m_loaderThread` was concurrently inside `avformat_open_input` or `avformat_find_stream_info`.
- **Decoder Error-Path Resource Cleanup**: Fixed `QmlAVDecoder::open()` leaking `m_avCodecCtx` and leaving the decoder wedged if codec initialization failed mid-setup.
- **Stale HUD Metrics After Stream Stop**: Reset `bitrate`, `videoCodec`, `videoResolution`, `isHWAccelerated`, `framesDecoded`, and `framesDiscarded` in `QmlAVPlayer::cleanup()`.
- **Viewport Layout Model Leaks & Cell Merging**: Added the missing `count` Q_PROPERTY to `ViewportsLayoutModel` (fixing cell merging in `ViewportsLayout.qml::mergeCells()`), deleted removed `ViewportsLayoutItem` `QObject`s in `clear()`/`resize()`/`remove()`/`set()` to prevent memory leaks, and guarded `Context::m_config` with `QQmlEngine::CppOwnership` to prevent double-free on exit.
- **Event Filter & QML Binding Fixes**: Fixed `EventFilter::setEventTypes()` not storing `m_eventTypes`, fixed `SideBar.qml` missing `return` in `highlighted`, fixed `-1` vs `0` index truthiness in `ViewportsLayout.qml`, and fixed `CursorShape.qml` property references.

## [2.1.1] - 2026-10-25

> **Release Summary:** Resolves source-build and QML runtime dependency issues on fresh Debian 13 (Trixie) and Ubuntu installations ([#1](https://github.com/ldl805/stream-matrix/issues/1)), makes Google Test optional during CMake configuration, embeds QML runtime package dependencies into `.deb` installers, and streamlines project documentation and release notes.

### Added
- **Optional Unit Test Compilation (`BUILD_TESTING`)**: Added the standard `BUILD_TESTING` CMake option (enabled by default, disable via `-DBUILD_TESTING=OFF`) in `src/qmlav/CMakeLists.txt` to allow building StreamMatrix without compiling the unit test suite.
- **Graceful Google Test Detection**: Updated `src/qmlav/src/tests/CMakeLists.txt` to probe for Google Test using `find_package(GTest QUIET)` instead of `REQUIRED`, automatically skipping unit test compilation with a status message when `libgtest-dev` is not installed ([#1](https://github.com/ldl805/stream-matrix/issues/1)).
- **Debian `.deb` Runtime QML Dependencies**: Added explicit Qt5 QML runtime module dependencies (`qml-module-qtquick2`, `qml-module-qtquick-layouts`, `qml-module-qtquick-controls`, `qml-module-qtquick-controls2`, `qml-module-qtquick-dialogs`, `qml-module-qtquick-window2`, `qml-module-qt-labs-settings`, `qml-module-qtmultimedia`, `qml-module-qtgraphicaleffects`) to `CPACK_DEBIAN_PACKAGE_DEPENDS` so `apt install ./stream-matrix_*.deb` pulls in all required QML plugins automatically.
- **Automated Release Changelog Extraction**: Updated `.github/workflows/release.yml` to automatically populate GitHub Release notes directly from `CHANGELOG.md` whenever a version tag is pushed.

### Fixed
- **Missing Debian 13 (Trixie) Build & Runtime Dependencies**: Added `libgtest-dev`, `qml-module-qtquick-controls`, `qml-module-qtquick-dialogs`, and `qml-module-qt-labs-settings` to the Debian/Ubuntu installation instructions in `README.md`, fixing `QQmlApplicationEngine failed to load component` (`Qt.labs.settings`, `QtQuick.Dialogs`, and `QtQuick.Controls 1.2` `MessageDialog`) startup failures on fresh Debian 13 systems ([#1](https://github.com/ldl805/stream-matrix/issues/1)).

### Changed
- **Documentation & Changelog Cleanup**: Decluttered `README.md` with a quick-install package table, concise feature summaries, and collapsible platform build sections; expanded `CHANGELOG.md` with release summaries, complete version histories, and comparison links.

## [2.1.0] - 2026-10-20

> **Release Summary:** Introduces native Windows (`x86_64`) support with D3D11VA/DXVA2 hardware decoding, automated portable `.zip` and NSIS `.exe` installer packaging, and multi-platform CI/CD release publishing.

### Added
- **Native Windows Support (`x86_64`)**: Full native Windows build and runtime support using Qt 5 and FFmpeg (`d3d11va` / `dxva2` GPU hardware acceleration and multi-threaded software decoding).
- **Windows Portable & Installer Packages**: Added automated `windeployqt` and MinGW/FFmpeg DLL runtime dependency bundling in CMake/CPack, producing standalone portable `.zip` archives (`stream-matrix-<version>-Windows-x86_64.zip`) and NSIS `.exe` installers (`stream-matrix-<version>-Windows-x86_64.exe`).
- **Windows CI & Automated Release Publishing**: Extended GitHub Actions CI and Release workflows to automatically compile, test, and publish Windows `x86_64` packages alongside Linux `x86_64` and `arm64` packages.
- **Hardware Acceleration Auto-Selection (`-hwaccel auto`)**: Added automatic hardware device selection (`d3d11va`/`dxva2` on Windows, `vaapi`/`drm` on Linux) and HUD `[HW]` detection for `hw_device_ctx`-backed decoders.

### Fixed
- **Windows Local File Path Handling & Playback Pacing**: Fixed `QUrl` local path resolution for Windows drive letters (`C:/...`), trimmed trailing slashes on RTSP stream paths (`/live2/` -> `/live2`) to prevent strict RTSP `404 Stream Not Found` errors, and disabled real-time packet overflow dropping for local media files.
- **Cross-Platform Signal, INI Settings & Lockfile Handling**: Added Windows console control handler (`SetConsoleCtrlHandler`), parent terminal console attachment for CLI flags (`--help`, `--version`), `QSettings::IniFormat` default config storage (`%APPDATA%\StreamMatrix\StreamMatrix.ini`), and `USERNAME` fallback for single-instance lockfiles.

## [2.0.0] - 2026-10-20

> **Release Summary:** Major RTSP pipeline and resource efficiency overhaul—featuring immediate socket teardown on stalled feeds, a 6-second reconnect cooldown for embedded RTSP servers, zero-overhead muted audio skipping, and leaner frame queues for Raspberry Pi 5 multi-camera grids.

### Changed
- **Tuned RTSP AVDictionary & Probe Defaults**: Increased default RTSP socket I/O `timeout` to 20s (`20000000`), `analyzeduration` to 5s (`5000000`), and `probesize` to 5 MB (`5000000`) to reliably capture keyframes and handle transient camera or base-station stalls.
- **6-Second Reconnect Cooldown**: Raised initial reconnect backoff from 2s to 6s (max 30s) to give embedded RTSP servers (such as Eufy HomeBase Pro and NVR appliances) sufficient time to tear down stale TCP sockets and avoid `404 Not Found` session locks.
- **Zero-Overhead Muted Audio Bypass**: Skipped audio packet decoding, resampling (`swr_convert`), and cross-thread signal dispatch at the demuxer level whenever a viewport is muted (`volume == 0`), substantially reducing CPU overhead on multi-camera grids.
- **Leaner Raspberry Pi 5 Queue Limits**: Reduced decoded video frame queue limit (`VIDEO_FRAMES_LIMIT`) from 24 to 8 and packet queue limit (`VIDEO_PACKETS_LIMIT`) from 64 to 32 to lower RAM usage and glass-to-glass latency.
- **FFmpeg 7 Option Compatibility & Sanitization**: Automatically mapped deprecated `-stimeout` options to `-timeout` and filtered out CLI-only flags (`-thread_queue_size`, `-i`) before calling `avformat_open_input`.

### Fixed
- **Stalled-Stream Watchdog Socket Teardown**: Fixed `QmlAVPlayer::updateMetrics()` so stalled streams immediately tear down the dead RTSP socket (`cleanup()`) *before* starting the backoff timer, rather than holding the broken socket open until reconnect execution.
- **Hidden Preset Background Reconnection Leak**: Cancelled active reconnect timers on `stop()` and `setAutoPlay(false)` and gated reconnection on `m_autoPlay`, preventing inactive layout presets from reconnecting in the background and colliding with active camera sessions.
- **Per-Viewport Option Mutation**: Fixed `Player.qml` and `SideBar.qml` mutating `avOptions` in place when merging `defaultAVFormatOptions`.

## [1.2.2] - 2026-10-15

> **Release Summary:** Restores the automated stream reconnection loop and 7-second stalled-stream watchdog (reverting the manual-only experiment from `v1.2.0`) while retaining full interactive retry controls and FFmpeg error diagnostics.

### Changed
- **Automatic Reconnection Loop Restored**: Re-enabled automated exponential backoff reconnection (`scheduleReconnect()`) whenever a live stream drops or encounters an EOF/network error, ensuring unattended wall-mounted monitors recover without manual intervention.
- **Stalled-Stream Watchdog Recovery**: Restored the 7-second frame-starvation watchdog timer in `QmlAVPlayer::updateMetrics()` so silently frozen RTSP sockets automatically cycle and recover.
- **Unified Auto & Manual Retry Overlay**: Preserved the interactive **"Retry Now"** button, live backoff countdown timer, and detailed FFmpeg socket error reporting alongside automatic background recovery.

## [1.2.0] - 2026-10-12

> **Release Summary:** Experimental release that transitioned stream recovery to manual-only retry mode and updated default RTSP FFmpeg documentation (subsequently reverted in `v1.2.2` in favor of automatic watchdog recovery).

### Changed
- **Manual-Only Stream Reconnection (Reverted in 1.2.2)**: Temporarily disabled automatic background reconnect timers in `QmlAVPlayer` so failed streams waited for explicit user interaction via the on-screen **"Retry Now"** button.
- **RTSP FFmpeg Option Guidance**: Updated `README.md` recommended FFmpeg options to highlight hardware decoding caveats on Raspberry Pi 5 (where H.264 uses multi-threaded CPU NEON decoding while hardware decode is reserved for HEVC/H.265).

## [1.1.1] - 2026-10-04

> **Release Summary:** Major RTSP decoding performance and latency update for Raspberry Pi 5 and multi-core systems—enabling active `FF_THREAD_FRAME` multi-threaded decoding and keyframe-aware packet queue dropping.

### Changed
- **Multi-Threaded Frame Decoding**: Ensured multi-threaded slice and frame decoding (`FF_THREAD_FRAME`) is actively utilized by filtering out conflicting `low_delay` flags during video decoder initialization, significantly improving multi-core CPU utilization on devices like Raspberry Pi 5.
- **Keyframe-Aware Overflow Protection**: Refactored packet waiting queue to use `std::deque` with keyframe-aware dropping (`AV_PKT_FLAG_KEY`), jumping cleanly to the next keyframe sync point when network buffers overflow and preventing gray frames or visual smearing.
- **Latency Backlog Reduction**: Reduced video packet buffer limit to ~2 seconds of backlog (64 packets), allowing streams that temporarily lag to rapidly catch up and resynchronize to live playback.
- **Optimized RTSP Startup & Probe Durations**: Tuned stream analysis duration (`analyzeduration`) and probe size (`probesize`) for faster initial camera startup and reconnect times.
- **Cleaned Obsolete Network Flags**: Removed deprecated `stimeout` and UDP-only `buffer_size` from default TCP connection parameters.

## [1.1] - 2026-10-04

> **Release Summary:** Introduces an interactive reconnection overlay with tactile button feedback, real-time attempt & countdown status messages, low-level FFmpeg error diagnostics, and refreshed blue application branding.

### Added
- **Interactive Reconnect Confirmation**: Instant tactile and visual feedback on the **"Retry Now"** button: hover highlights, pointing hand cursor, smooth scale compression, active `"Retrying..."` working state with animated spinner, and click debouncing.
- **Live Reconnection Status Updates**: Real-time status messaging during reconnection attempts, displaying active connection phases (`"Connecting (attempt N)..."`, `"Attempting connection to stream..."`) and live second-by-second countdowns (`"Retrying in Xs (attempt N)..."`) during exponential backoff.
- **Detailed Socket & FFmpeg Error Diagnostics**: Captured low-level socket, protocol, and timeout errors (e.g. `"Connection refused"`, `"Connection timed out"`, `"Server returned 404 Not Found"`, `"No route to host"`), displayed directly on the stream error overlay.
- **New Blue Icon Branding**: Redesigned application icon and branding with a sleek blue color palette matching the StreamMatrix dark interface styling.

### Fixed
- **Reconnection State Preservation**: Fixed an issue where manual retry destroyed the reconnection overlay prematurely and left a blank screen; retry attempts now cleanly preserve reconnect state until live video frames arrive.

## [1.0.4] - 2026-10-02

> **Release Summary:** Adds universal Linux packaging support with a Flathub-ready Flatpak manifest, validated AppStream 1.0 metadata, and freedesktop.org desktop entries.

### Added
- **Flatpak & Flathub Packaging**: Added Flatpak manifest `org.streammatrix.StreamMatrix.yaml` targeting KDE Application Platform `5.15-25.08` with sandboxed network access, Wayland/X11 display sockets, PulseAudio/PipeWire audio, and DRI hardware acceleration.
- **AppStream 1.0 Metadata**: Added validated `org.streammatrix.StreamMatrix.metainfo.xml` with release history and feature descriptions for Linux software centers (GNOME Software, KDE Discover).
- **Freedesktop Desktop Entry & Icons**: Added `org.streammatrix.StreamMatrix.desktop` and scalable `hicolor` SVG icon installation rules in `CMakeLists.txt`.

### Fixed
- **Sidebar GitHub Link**: Updated the repository URL on the sidebar logo from upstream `cctv-viewer` to `ldl805/stream-matrix`.

## [1.0.3] - 2026-10-01

> **Release Summary:** Comprehensive RTSP streaming stability update resolving demuxer queue stalls, RTSP 404/453 session exhaustion, single-packet decode jitter, and FFmpeg 7 memory leaks, alongside automated multi-arch GitHub Releases.

### Added
- **Automated GitHub Releases & Multi-Arch Packaging**: Added CPack support generating Debian `.deb` and `.tar.gz` distribution packages for `x86_64` (`amd64`) and `aarch64` (`arm64`), plus `.github/workflows/release.yml` for automated GitHub Releases on version tags.
- **CMake Test Integration**: Enabled CTest at repository root so all unit tests run via `ctest --test-dir build`.

### Fixed
- **RTSP Demuxer Queue Stalls & Choppiness**: Added `dropOnOverflow` ring buffer mode to `QmlAVWaitingQueue` so the demuxer thread drops stale unrendered packets rather than blocking when video decoding experiences transient slowdowns.
- **RTSP 404/453 Reconnection Failures**: Added immediate `avformat_close_input` in `QmlAVDemuxer` destructor to promptly send RTSP `TEARDOWN` and release server sockets before creating a new connection, preventing cameras from rejecting reconnect attempts due to session exhaustion.
- **Single-Packet Lockstep Decode Jitter**: Restructured the real-time decoding loop in `QmlAVDecoder` to eagerly drain all available decoded frames after sending each packet (`avcodec_receive_frame` loop).
- **Multi-Threaded H.264 Software Decoding on Pi 5 / ARM**: Configured FFmpeg multi-threaded slice and frame decoding (`thread_count = 2`, `thread_type = FF_THREAD_SLICE | FF_THREAD_FRAME`) for software H.264 streams.
- **Frozen Stream Auto-Recovery**: Integrated a 7-second stalled-stream watchdog in `QmlAVPlayer::updateMetrics()` that triggers an automatic soft reconnect if no new video frames arrive from an active stream.
- **Unbounded Audio Queue Memory Growth**: Capped `m_frames` queue in `QmlAVAudioIODevice` to 50 frames and avoided enqueuing audio buffers when muted (`volume <= 0.0`), preventing memory leaks on video-only monitoring feeds.
- **FFmpeg 7.x Channel Layout Memory Leak**: Added explicit `av_channel_layout_uninit` in `QmlAVResampler` destructor and prior to layout copies.
- **Stale Context Pointer Segfaults**: Cached stream properties (`timeBase`, `startTime`, `sampleAspectRatio`) in `QmlAVDecoder` so PTS calculations in `QmlAVFrame` do not dereference freed `AVStream` pointers after demuxer teardown.
- **Default FFmpeg Network Options**: Updated default RTSP network parameters with 5-second socket timeouts and a 1 MB socket buffer, removing invalid hardware accel flags for CPU-decoded H.264.

## [1.0.2] - 2026-09-16

> **Release Summary:** Fixes keyboard shortcut interception and clean application shutdown across Wayland, X11, and terminal sessions.

### Fixed
- **Global Key Event Interception for Quit Shortcuts**: Implemented `QuitShortcutFilter` installed at the `QGuiApplication` level in C++ to intercept quit keystrokes (`Ctrl+Q`, `Ctrl+W`, `Ctrl+C`, `Alt+F4`, and `q`/`Q` outside text input controls) before child QML items can consume them.
- **QML Key Propagation**: Fixed `Keys.onPressed` handlers in `ViewportsLayout.qml` and `SideBar.qml` that were implicitly accepting all key events (`event.accepted = true` by default) and blocking global shortcuts when viewports or the sidebar held focus.
- **Application-Scoped QML Shortcuts**: Upgraded shortcuts in `RootWindow.qml` to `Qt.ApplicationShortcut` context and expanded quit sequences to include `StandardKey.Quit` and `StandardKey.Close`.
- **POSIX Signal Handling**: Added async-signal-safe Unix socketpair handling for `SIGINT` (terminal `Ctrl+C`) and `SIGTERM`, ensuring clean Qt event-loop shutdown and RTSP socket teardown.

## [1.0.1] - 2026-08-29

> **Release Summary:** Resolves worker thread deadlocks during stream teardown, fixes QML window close hooks, and hardens planar video buffer handling.

### Fixed
- **Shutdown and Quit Execution**: Connected the QML engine `quit` signal to `QGuiApplication::quit` and added a window `onClosing` hook so window-manager close events cleanly stop all active streams.
- **Worker Thread Deadlock Prevention**: Fixed `requestInterrupt` across decoder waiting queues to properly wake blocked producer threads during shutdown and feed cancellation.
- **Demuxer Loop Flood on Failure**: Corrected decode error propagation in the demuxer loop to prevent tight infinite loop spinning and Qt event queue saturation on broken streams.
- **Thread Concurrency in `wait()`**: Synchronized worker thread completion waiting on condition variables to prevent concurrent `join()` data races.
- **Video Buffer Plane Count & Context Safety**: Ensured planar video buffers return accurate active plane counts for Qt Quick rendering and guarded against double-free in the `Context` destructor.

## [1.0.0] - 2026-08-24

> **Release Summary:** Initial release of **StreamMatrix** as an independent, modernized fork of `cctv-viewer`, introducing the live diagnostics HUD, automated reconnect watchdog, dual-profile sub-stream switching, and Wayland/Pi 5 optimizations.

### Added
- **Live Stream Diagnostics Overlay (HUD)**: Press <kbd>D</kbd> to inspect real-time FPS, Resolution, Codec, Hardware Acceleration indicator `[HW]`, and Bitrate.
- **Automated Reconnect Watchdog**: Background watchdog with exponential backoff on dropped feeds and interactive on-screen **"Retry"** action.
- **Dual-Profile Sub-Stream Switching**: Support for defining high-resolution `URL` and low-bandwidth `Sub-Stream URL` per camera, automatically rendering sub-streams in grid layouts and switching to full resolution in full-screen mode.
- **Smart Wayland / X11 Auto-Detection**: Launcher script (`run.sh`) that dynamically detects `wayland-0` / `:0` and configures `QT_QPA_PLATFORM="wayland;xcb"`.
- **Quote-Aware Option Tokenizer**: Robust FFmpeg argument parser supporting quoted strings and complex option flags.
- **Custom Camera Naming**: Ability to assign custom display titles to each camera viewport.

### Changed
- **Cached `SwsContext` Scaling**: Replaced per-frame `SwsContext` allocation/free cycles with persistent context caching using `SWS_FAST_BILINEAR`.
- **Thread-Safe Continuous Audio Playback**: Implemented a mutex-protected audio frame queue with multi-frame loop feeding in `QmlAVAudioIODevice`, eliminating audio crackles and buffer starvation.
- **Producer-Consumer Deadlock Prevention**: Added interrupt signaling across worker threads and waiting queues.
- **User-Isolated Lockfile**: Upgraded `SingleApplication` lockfile path from static `/tmp` to `$XDG_RUNTIME_DIR` with UID hashing for multi-user safety.
- **Clean Default Configuration**: Removed legacy third-party demo streams and pre-configured low-latency RTSP defaults.

[2.3.1]: https://github.com/ldl805/stream-matrix/compare/v2.3.0...v2.3.1
[2.3.0]: https://github.com/ldl805/stream-matrix/compare/v2.2.3...v2.3.0
[2.2.3]: https://github.com/ldl805/stream-matrix/compare/v2.2.2...v2.2.3
[2.2.2]: https://github.com/ldl805/stream-matrix/compare/v2.2.1...v2.2.2
[2.2.1]: https://github.com/ldl805/stream-matrix/compare/v2.2.0...v2.2.1
[2.2.0]: https://github.com/ldl805/stream-matrix/compare/v2.1.4...v2.2.0
[2.1.4]: https://github.com/ldl805/stream-matrix/compare/v2.1.3...v2.1.4
[2.1.3]: https://github.com/ldl805/stream-matrix/compare/v2.1.2...v2.1.3
[2.1.2]: https://github.com/ldl805/stream-matrix/compare/v2.1.1...v2.1.2
[2.1.1]: https://github.com/ldl805/stream-matrix/compare/v2.1.0...v2.1.1
[2.1.0]: https://github.com/ldl805/stream-matrix/compare/v2.0.0...v2.1.0
[2.0.0]: https://github.com/ldl805/stream-matrix/compare/v1.2.2...v2.0.0
[1.2.2]: https://github.com/ldl805/stream-matrix/compare/v1.2.0...v1.2.2
[1.2.0]: https://github.com/ldl805/stream-matrix/compare/v1.1.1...v1.2.0
[1.1.1]: https://github.com/ldl805/stream-matrix/compare/v1.1...v1.1.1
[1.1]: https://github.com/ldl805/stream-matrix/compare/v1.0.4...v1.1
[1.0.4]: https://github.com/ldl805/stream-matrix/compare/v1.0.3...v1.0.4
[1.0.3]: https://github.com/ldl805/stream-matrix/compare/v1.0.2...v1.0.3
[1.0.2]: https://github.com/ldl805/stream-matrix/compare/v1.0.1...v1.0.2
[1.0.1]: https://github.com/ldl805/stream-matrix/compare/v1.0.0...v1.0.1
[1.0.0]: https://github.com/ldl805/stream-matrix/releases/tag/v1.0.0
