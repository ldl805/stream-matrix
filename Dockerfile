# syntax=docker/dockerfile:1

FROM debian:bookworm-slim AS builder

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential \
    cmake \
    git \
    pkg-config \
    libgl1-mesa-dev \
    libx11-dev \
    qtbase5-dev \
    qtdeclarative5-dev \
    qtmultimedia5-dev \
    qttools5-dev \
    qttools5-dev-tools \
    libavformat-dev \
    libavcodec-dev \
    libavutil-dev \
    libswscale-dev \
    libswresample-dev \
    libavdevice-dev \
    libva-dev \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /src
COPY . .

RUN cmake -B /build -S /src \
      -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_INSTALL_PREFIX=/usr \
      -DBUILD_TESTING=OFF \
    && cmake --build /build -j"$(nproc)" \
    && DESTDIR=/install cmake --install /build

FROM debian:bookworm-slim AS runtime

ARG VERSION=2.3.0

LABEL org.opencontainers.image.title="StreamMatrix" \
      org.opencontainers.image.description="High-performance, low-latency video matrix application for monitoring multiple live RTSP, RTMP, HTTP, and local video feeds." \
      org.opencontainers.image.url="https://github.com/ldl805/stream-matrix" \
      org.opencontainers.image.source="https://github.com/ldl805/stream-matrix" \
      org.opencontainers.image.version="${VERSION}" \
      org.opencontainers.image.licenses="GPL-3.0-or-later"

ENV DEBIAN_FRONTEND=noninteractive \
    XDG_CONFIG_HOME=/config \
    XDG_CACHE_HOME=/cache \
    DISPLAY_MODE=auto \
    SCREEN_WIDTH=1920 \
    SCREEN_HEIGHT=1080 \
    SCREEN_DEPTH=24 \
    NOVNC_PORT=6080 \
    VNC_PORT=5900

RUN apt-get update && apt-get install -y --no-install-recommends \
    ca-certificates \
    fonts-dejavu-core \
    libqt5core5a \
    libqt5gui5 \
    libqt5network5 \
    libqt5qml5 \
    libqt5quick5 \
    libqt5multimedia5 \
    libqt5multimedia5-plugins \
    libqt5multimediaquick5 \
    libqt5svg5 \
    libqt5widgets5 \
    qtwayland5 \
    qml-module-qtquick2 \
    qml-module-qtquick-layouts \
    qml-module-qtquick-controls \
    qml-module-qtquick-controls2 \
    qml-module-qtquick-dialogs \
    qml-module-qtquick-window2 \
    qml-module-qt-labs-settings \
    qml-module-qtmultimedia \
    qml-module-qtgraphicaleffects \
    libavformat59 \
    libavcodec59 \
    libavutil57 \
    libswscale6 \
    libswresample4 \
    libavdevice59 \
    libva2 \
    libva-drm2 \
    libva-x11-2 \
    libgl1 \
    libgl1-mesa-dri \
    libegl1 \
    libgles2 \
    mesa-va-drivers \
    libpulse0 \
    libasound2 \
    xvfb \
    x11vnc \
    novnc \
    websockify \
    openbox \
    && rm -rf /var/lib/apt/lists/* \
    && printf '<!DOCTYPE html><html><head><meta http-equiv="refresh" content="0; url=vnc.html?autoconnect=true&resize=scale"></head><body></body></html>\n' > /usr/share/novnc/index.html

COPY --from=builder /install/usr /usr
COPY docker/entrypoint.sh /usr/local/bin/entrypoint.sh
RUN groupadd --system streammatrix \
    && useradd --system --gid streammatrix --home-dir /config --shell /usr/sbin/nologin streammatrix \
    && chmod +x /usr/local/bin/entrypoint.sh \
    && mkdir -p /config /cache /tmp/runtime-streammatrix /tmp/.X11-unix \
    && chown -R streammatrix:streammatrix /config /cache /tmp/runtime-streammatrix \
    && chmod 700 /tmp/runtime-streammatrix \
    && chmod 1777 /tmp/.X11-unix

USER streammatrix

VOLUME ["/config"]

EXPOSE 6080 5900

HEALTHCHECK --interval=30s --timeout=5s --start-period=15s --retries=3 \
    CMD ["sh", "-c", "grep -qx stream-matrix /proc/[0-9]*/comm 2>/dev/null || exit 1"]

ENTRYPOINT ["/usr/local/bin/entrypoint.sh"]
