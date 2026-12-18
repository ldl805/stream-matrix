#!/usr/bin/env bash
set -euo pipefail

export XDG_CONFIG_HOME="${XDG_CONFIG_HOME:-/config}"
export XDG_CACHE_HOME="${XDG_CACHE_HOME:-/cache}"
export XDG_RUNTIME_DIR="${XDG_RUNTIME_DIR:-/tmp/runtime-streammatrix}"

mkdir -p "$XDG_CONFIG_HOME" "$XDG_CACHE_HOME" "$XDG_RUNTIME_DIR"
chmod 700 "$XDG_RUNTIME_DIR" 2>/dev/null || true

DISPLAY_MODE="${DISPLAY_MODE:-auto}"
SCREEN_WIDTH="${SCREEN_WIDTH:-1920}"
SCREEN_HEIGHT="${SCREEN_HEIGHT:-1080}"
SCREEN_DEPTH="${SCREEN_DEPTH:-24}"
VNC_PORT="${VNC_PORT:-5900}"
NOVNC_PORT="${NOVNC_PORT:-6080}"
VNC_PASSWORD="${VNC_PASSWORD:-}"

detect_native_display() {
    # Check Wayland socket
    if [ -n "${WAYLAND_DISPLAY:-}" ] && [ -S "${XDG_RUNTIME_DIR}/${WAYLAND_DISPLAY}" ]; then
        return 0
    fi
    # Check X11 socket corresponding to DISPLAY (e.g. :0 -> /tmp/.X11-unix/X0)
    if [ -n "${DISPLAY:-}" ]; then
        local disp_num="${DISPLAY#:}"
        disp_num="${disp_num%%.*}"
        if [ -S "/tmp/.X11-unix/X${disp_num}" ]; then
            return 0
        fi
    fi
    return 1
}

if [ "$DISPLAY_MODE" = "auto" ]; then
    if detect_native_display; then
        DISPLAY_MODE="native"
    else
        DISPLAY_MODE="novnc"
    fi
fi

# Enable software OpenGL fallback when no GPU render node is available
if [ ! -e /dev/dri/renderD128 ] && [ ! -e /dev/dri/card0 ]; then
    export LIBGL_ALWAYS_SOFTWARE="${LIBGL_ALWAYS_SOFTWARE:-1}"
fi

if [ "$DISPLAY_MODE" = "native" ]; then
    echo "[StreamMatrix] Starting in native host display mode (DISPLAY=${DISPLAY:-unset}, WAYLAND_DISPLAY=${WAYLAND_DISPLAY:-unset})"
    if [ -z "${QT_QPA_PLATFORM:-}" ]; then
        if [ -n "${WAYLAND_DISPLAY:-}" ] && [ -S "${XDG_RUNTIME_DIR}/${WAYLAND_DISPLAY}" ]; then
            export QT_QPA_PLATFORM="wayland;xcb"
        else
            export QT_QPA_PLATFORM="xcb"
        fi
    fi
    exec /usr/bin/stream-matrix "$@"
fi

echo "[StreamMatrix] Starting in Web UI (noVNC) mode (${SCREEN_WIDTH}x${SCREEN_HEIGHT}x${SCREEN_DEPTH})"

export DISPLAY=":99"
export QT_QPA_PLATFORM="${QT_QPA_PLATFORM:-xcb}"

PIDS=()
cleanup() {
    echo "[StreamMatrix] Shutting down..."
    for pid in "${PIDS[@]}"; do
        if kill -0 "$pid" 2>/dev/null; then
            kill -TERM "$pid" 2>/dev/null || true
        fi
    done
    wait 2>/dev/null || true
}
trap cleanup SIGTERM SIGINT EXIT

# 1. Start virtual framebuffer
Xvfb "$DISPLAY" -screen 0 "${SCREEN_WIDTH}x${SCREEN_HEIGHT}x${SCREEN_DEPTH}" -ac +extension GLX +render -noreset &
PIDS+=($!)

for _ in $(seq 1 50); do
    if [ -S "/tmp/.X11-unix/X99" ]; then
        break
    fi
    sleep 0.1
done

# 2. Start lightweight window manager
openbox &
PIDS+=($!)

# 3. Start x11vnc
VNC_ARGS=(-display "$DISPLAY" -rfbport "$VNC_PORT" -shared -forever -noxdamage -quiet)
if [ -n "$VNC_PASSWORD" ]; then
    mkdir -p /tmp/vnc
    x11vnc -storepasswd "$VNC_PASSWORD" /tmp/vnc/passwd >/dev/null
    VNC_ARGS+=(-rfbauth /tmp/vnc/passwd)
else
    VNC_ARGS+=(-nopw)
fi
x11vnc "${VNC_ARGS[@]}" &
PIDS+=($!)

# 4. Start noVNC / websockify
websockify --web=/usr/share/novnc/ "$NOVNC_PORT" "localhost:${VNC_PORT}" &
PIDS+=($!)

echo "[StreamMatrix] Web UI available at http://localhost:${NOVNC_PORT}/"

# 5. Launch StreamMatrix in foreground so its exit code & signals propagate cleanly
/usr/bin/stream-matrix "$@" &
APP_PID=$!
PIDS+=($APP_PID)

wait "$APP_PID"
EXIT_CODE=$?
exit "$EXIT_CODE"
