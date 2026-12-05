#!/bin/sh
# SPDX-License-Identifier: MIT
# One-command staging installer for MAC-RDNA2 v1.5.0-dev on the target Mac:
#   - Installs MAC-RDNA2.app, macrdna2-daemon (Smart Auto-Boost + HDMI_MODE), and smupoll
#   - Installs RBAMDFramebuffer.kext (Stage 7A HDMI Pipe 1 + SCDC + live mirror + Stage 7D)
#   - Optionally stages RembrandtGPU.kext (Stage 7D ATOMBIOS topology) onto OpenCore EFI
#   - Optionally adds -rbgpufbhdmi to EFI/OC/config.plist when --enable-hdmi is passed
#
# Usage:
#   sudo sh tools/stage_v150.sh               # install app/daemon/smupoll + RBAMDFramebuffer.kext
#   sudo sh tools/stage_v150.sh --with-efi /dev/disk3s1 [--enable-hdmi]
set -eu

ROOT="$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)"
cd "$ROOT"

EFI_DEV=""
ENABLE_HDMI=0
while [ $# -gt 0 ]; do
    case "$1" in
        --with-efi)   EFI_DEV="${2:-}"; shift 2 ;;
        --enable-hdmi) ENABLE_HDMI=1; shift ;;
        *) echo "Unknown arg: $1" >&2; exit 2 ;;
    esac
done

echo "=== 1. Verify prebuilt binaries ==="
test -d build/out/MAC-RDNA2.app
test -x build/out/macrdna2-daemon
test -x build/out/smupoll
test -d build/out/RBAMDFramebuffer.kext

echo "=== 2. Install MAC-RDNA2.app, macrdna2-daemon & smupoll ==="
mkdir -p /usr/local/libexec /usr/local/bin
launchctl bootout system /Library/LaunchDaemons/com.macrdna2.gpuctl.plist 2>/dev/null || true
install -m 0755 -o root -g wheel build/out/macrdna2-daemon /usr/local/libexec/macrdna2-daemon
install -m 0755 -o root -g wheel build/out/smupoll /usr/local/bin/smupoll
install -m 0644 -o root -g wheel tools/MacRDNA2Control/com.macrdna2.gpuctl.plist /Library/LaunchDaemons/com.macrdna2.gpuctl.plist
launchctl bootstrap system /Library/LaunchDaemons/com.macrdna2.gpuctl.plist
launchctl kickstart -k system/com.macrdna2.gpuctl
pkill -x MAC-RDNA2 2>/dev/null || true
rm -rf /Applications/MAC-RDNA2.app
cp -R build/out/MAC-RDNA2.app /Applications/MAC-RDNA2.app
echo "  Installed MAC-RDNA2.app + macrdna2-daemon + /usr/local/bin/smupoll"

echo "=== 3. Install RBAMDFramebuffer.kext (AuxiliaryKernelExtensions.kc) ==="
dwarfdump --uuid build/out/RBAMDFramebuffer.kext/Contents/MacOS/RBAMDFramebuffer
sh tools/fbinstall.sh

if [ -n "$EFI_DEV" ]; then
    echo "=== 4. Stage RembrandtGPU.kext to $EFI_DEV ==="
    test -d build-release/out/RembrandtGPU.kext
    diskutil mount "$EFI_DEV"
    MNT="$(diskutil info "$EFI_DEV" | awk -F': *' '/Mount Point/{print $2}')"
    test -n "$MNT" && test -d "$MNT/EFI/OC/Kexts/RembrandtGPU.kext"

    mkdir -p backups/pre-v150
    rm -rf backups/pre-v150/RembrandtGPU.kext backups/pre-v150/config.plist
    cp -R "$MNT/EFI/OC/Kexts/RembrandtGPU.kext" backups/pre-v150/
    cp "$MNT/EFI/OC/config.plist" backups/pre-v150/

    python3 -c "
import plistlib
with open('$MNT/EFI/OC/Kexts/RembrandtGPU.kext/Contents/Info.plist', 'rb') as f:
    rom = plistlib.load(f)['IOKitPersonalities']['RembrandtGPUPeer']['ATY,bin_image']
assert len(rom) >= 0x49 and rom[:2] == b'\x55\xaa'
open('/tmp/vbios_stage.rom', 'wb').write(rom)
"
    rm -rf build-release/out/RembrandtGPU-staged.kext
    cp -R build-release/out/RembrandtGPU.kext build-release/out/RembrandtGPU-staged.kext
    python3 tools/vbios_plist.py build-release/out/RembrandtGPU-staged.kext /tmp/vbios_stage.rom
    python3 tools/vbios_plist.py build-release/out/RembrandtGPU-staged.kext --check
    rm -f /tmp/vbios_stage.rom

    rm -rf "$MNT/EFI/OC/Kexts/RembrandtGPU.kext"
    cp -R build-release/out/RembrandtGPU-staged.kext "$MNT/EFI/OC/Kexts/RembrandtGPU.kext"
    plutil -lint "$MNT/EFI/OC/Kexts/RembrandtGPU.kext/Contents/Info.plist"
    dwarfdump --uuid "$MNT/EFI/OC/Kexts/RembrandtGPU.kext/Contents/MacOS/RembrandtGPU"

    if [ "$ENABLE_HDMI" = "1" ]; then
        python3 -c "
import plistlib
path = '$MNT/EFI/OC/config.plist'
with open(path, 'rb') as f:
    cfg = plistlib.load(f)
guid = '7C436110-AB2A-4BBB-A880-FE41995C9F82'
ba = cfg['NVRAM']['Add'][guid].get('boot-args', '')
if '-rbgpufbhdmi' not in ba.split():
    ba = (ba + ' -rbgpufbhdmi').strip()
    cfg['NVRAM']['Add'][guid]['boot-args'] = ba
    with open(path, 'wb') as f:
        plistlib.dump(cfg, f)
print('  boot-args:', ba)
"
        plutil -lint "$MNT/EFI/OC/config.plist"
    fi
    sync
    diskutil unmount "$EFI_DEV"
fi

echo "=== DONE! Reboot, then test LG TV HDMI with: ==="
echo "  sudo smupoll hdmi test    # 1080p@60 hardware color bars"
echo "  sudo smupoll hdmi mirror  # 1080p@60 live desktop + cursor mirror"
echo "  sudo smupoll hdmi 4k30    # 4K@30 hardware color bars"
echo "  sudo smupoll hdmi off     # clean teardown"
