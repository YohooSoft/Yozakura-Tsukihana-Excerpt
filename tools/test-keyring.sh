#!/usr/bin/env bash
# This check never uses the desktop's session bus, credentials or configuration.
set -euo pipefail
check=$(realpath "$1")
test -x "$check"
profile=$(mktemp -d /tmp/excerpt-keyring.XXXXXXXXXX)
trap 'rm -rf -- "$profile"' EXIT
export HOME="$profile" XDG_CURRENT_DESKTOP=GNOME XDG_RUNTIME_DIR="$profile/run"
export XDG_DATA_HOME="$profile/data" XDG_CONFIG_HOME="$profile/config"
export XDG_CACHE_HOME="$profile/cache" TMPDIR="$profile/tmp"
mkdir -m 700 "$XDG_RUNTIME_DIR" "$XDG_DATA_HOME" "$XDG_CONFIG_HOME" "$XDG_CACHE_HOME" "$TMPDIR"
touch "$HOME/.excerpt-test-profile"
unset DBUS_SESSION_BUS_ADDRESS DBUS_STARTER_ADDRESS DBUS_STARTER_BUS_TYPE
unset GNOME_KEYRING_CONTROL SSH_AUTH_SOCK GPG_AGENT_INFO DISPLAY WAYLAND_DISPLAY
export EXCERPT_TEST_SCOPE="$(basename "$profile")" QT_QPA_PLATFORM=offscreen TSUKIHANA_REDUCE_MOTION=1
dbus-run-session -- bash -euo pipefail -c '
    export EXCERPT_TEST_BUS=isolated
    head -c 40 /dev/urandom | base64 -w 0 | gnome-keyring-daemon --unlock \
        --components=secrets --control-directory="$XDG_RUNTIME_DIR/keyring" >/dev/null
    test -S "$XDG_RUNTIME_DIR/keyring/control"
    for step in set read race set-second switch-back remove missing remove-second presets; do
        timeout 15 "$1" "$step"
    done
' _ "$check"
export EXCERPT_TEST_BUS=isolated DBUS_SESSION_BUS_ADDRESS="unix:path=$profile/missing-bus"
timeout 15 "$check" unavailable
timeout 15 "$check" missing
