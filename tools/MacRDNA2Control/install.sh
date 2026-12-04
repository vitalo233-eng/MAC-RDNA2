#!/bin/sh
# SPDX-License-Identifier: MIT
# Install or uninstall MAC-RDNA2.app and its privileged LaunchDaemon.
set -eu

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
DAEMON_BIN="/usr/local/libexec/macrdna2-daemon"
DAEMON_PLIST="/Library/LaunchDaemons/com.macrdna2.gpuctl.plist"
APP_DST="/Applications/MAC-RDNA2.app"

# Clean up any previous RadeonizedControl installation seamlessly
cleanup_legacy() {
    pkill -x RadeonizedControl 2>/dev/null || true
    sudo launchctl bootout system /Library/LaunchDaemons/com.radeonized.gpuctl.plist 2>/dev/null || true
    sudo rm -f /Library/LaunchDaemons/com.radeonized.gpuctl.plist /usr/local/libexec/radeon680m-daemon /var/run/radeon680m.sock
    rm -rf /Applications/RadeonizedControl.app
    rm -f "$HOME/Library/LaunchAgents/com.radeonized.control.plist"
}

if [ "${1:-install}" = "uninstall" ]; then
    echo "Stopping and removing MAC-RDNA2..."
    pkill -x MAC-RDNA2 2>/dev/null || true
    sudo launchctl bootout system "$DAEMON_PLIST" 2>/dev/null || true
    sudo rm -f "$DAEMON_PLIST" "$DAEMON_BIN" /var/run/macrdna2.sock
    rm -rf "$APP_DST"
    rm -f "$HOME/Library/LaunchAgents/com.macrdna2.control.plist"
    cleanup_legacy
    echo "Uninstalled."
    exit 0
fi

cd "$ROOT"
make control-daemon control-app
cleanup_legacy

echo "Installing privileged helper daemon (macrdna2-daemon)..."
sudo mkdir -p /usr/local/libexec
sudo launchctl bootout system "$DAEMON_PLIST" 2>/dev/null || true
sudo install -m 0755 -o root -g wheel build/out/macrdna2-daemon "$DAEMON_BIN"
sudo install -m 0644 -o root -g wheel tools/MacRDNA2Control/com.macrdna2.gpuctl.plist "$DAEMON_PLIST"
sudo launchctl bootstrap system "$DAEMON_PLIST"
sudo launchctl kickstart -k system/com.macrdna2.gpuctl

echo "Installing /Applications/MAC-RDNA2.app..."
pkill -x MAC-RDNA2 2>/dev/null || true
rm -rf "$APP_DST"
cp -R build/out/MAC-RDNA2.app "$APP_DST"

echo "Done! Launch with: open /Applications/MAC-RDNA2.app"
