#!/usr/bin/env bash
set -euo pipefail

if [[ $(uname -m) != x86_64 ]]; then
    echo 'Для этого скрипта нужен Linux x86_64.' >&2
    exit 1
fi

if [[ ! -f CMakeLists.txt || ! -f src/core/wav.cpp ]] || ! grep -Fq 'src/core/wav.cpp' CMakeLists.txt; then
    echo 'Запусти скрипт из папки SteganoCrypto с CMakeLists.txt и src/core/wav.cpp.' >&2
    exit 1
fi
for dependency in docker curl; do
    if ! command -v "$dependency" >/dev/null; then
        printf 'На компьютере сборки нужен %s.\n' "$dependency" >&2
        exit 1
    fi
done
if ! docker info --format '{{.ServerVersion}}'; then
    echo 'Проверь, что Docker запущен и доступен твоему пользователю.' >&2
    exit 1
fi
docker buildx version
cert=/etc/ssl/certs/ca-certificates.crt
if [[ ! -r "$cert" ]]; then
    echo 'Установи пакет ca-certificates и проверь путь к сертификатам.' >&2
    exit 1
fi

output="$PWD/SteganoCrypto-2.3.1-WAV-Linux-x86_64.AppImage"
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
context="$work/context"
mkdir -p "$context/SteganoCrypto"
cp -R CMakeLists.txt src "$context/SteganoCrypto/"

cat > "$context/Dockerfile" <<'DOCKER'
# syntax=docker/dockerfile:1
FROM ubuntu:22.04@sha256:b000e69a50ff940390233025e7a337fb8469b509e2334fa4d018ac30f3e18cdb AS build
SHELL ["/bin/bash", "-o", "pipefail", "-c"]
RUN --mount=type=secret,id=host_ca,mode=0444 \
    sed -i -E 's#http://(archive|security).ubuntu.com#https://\1.ubuntu.com#g' /etc/apt/sources.list && \
    apt-get -o Acquire::https::CaInfo=/run/secrets/host_ca update && \
    DEBIAN_FRONTEND=noninteractive apt-get -o Acquire::https::CaInfo=/run/secrets/host_ca install -y --no-install-recommends \
        ca-certificates cmake g++ make libssl-dev qt6-base-dev qt6-qpa-plugins qt6-wayland libqt6test6 \
        python3 binutils
RUN --mount=type=secret,id=host_ca,mode=0444 \
    DEBIAN_FRONTEND=noninteractive apt-get -o Acquire::https::CaInfo=/run/secrets/host_ca install -y --no-install-recommends libgl-dev libegl-dev libxkbcommon-dev
COPY SteganoCrypto /src
RUN cmake -S /src -B /build -DCMAKE_BUILD_TYPE=Release && cmake --build /build --parallel 3
COPY pack.py AppRun steganocrypto.desktop steganocrypto.svg /pack/
RUN python3 /pack/pack.py && strip --strip-unneeded /out/usr/bin/steganocrypto
FROM scratch AS bundle
COPY --from=build /out/ /
DOCKER

cat > "$context/pack.py" <<'PY'
from pathlib import Path
from shutil import copy2
import re
import subprocess

root = Path('/out')
binary = root / 'usr/bin/steganocrypto'
library_dir = root / 'usr/lib'
plugin_dir = Path('/usr/lib/x86_64-linux-gnu/qt6/plugins')

binary.parent.mkdir(parents=True)
library_dir.mkdir(parents=True)
copy2('/build/steganocrypto', binary)
for name in ('AppRun', 'steganocrypto.desktop', 'steganocrypto.svg'):
    copy2(Path('/pack') / name, root / name)
(root / '.DirIcon').symlink_to('steganocrypto.svg')

files = [binary]
for folder in ('platforms', 'imageformats', 'xcbglintegrations',
               'wayland-decoration-client', 'wayland-graphics-integration-client',
               'wayland-shell-integration'):
    for path in (plugin_dir / folder).glob('*.so'):
        if folder == 'platforms' and not re.fullmatch(r'libq(xcb|wayland[^.]*|offscreen)\.so', path.name):
            continue
        target = root / 'usr/plugins' / folder / path.name
        target.parent.mkdir(parents=True, exist_ok=True)
        copy2(path, target)
        files.append(target)

system_libs = {
    'libc.so.6', 'libm.so.6', 'libdl.so.2', 'libpthread.so.0', 'librt.so.1',
    'libutil.so.1', 'libresolv.so.2', 'ld-linux-x86-64.so.2', 'libanl.so.1',
}
packages = set()
for file in files:
    dependencies = subprocess.check_output(['ldd', str(file)], text=True)
    if 'not found' in dependencies:
        raise RuntimeError(dependencies)
    for name, path in re.findall(r'^\s*(\S+) => (/\S+) \(', dependencies, re.M):
        if name in system_libs or (library_dir / name).exists():
            continue
        copy2(path, library_dir / name)
        query = subprocess.run(['dpkg-query', '-S', str(Path(path).resolve())],
                               capture_output=True, text=True)
        if query.returncode == 0:
            packages.add(query.stdout.splitlines()[0].split(':', 1)[0])
for package in sorted(packages):
    notice = Path('/usr/share/doc') / package / 'copyright'
    if notice.is_file():
        target = root / 'usr/share/doc' / package / 'copyright'
        target.parent.mkdir(parents=True, exist_ok=True)
        copy2(notice, target)

docs = root / 'usr/share/doc/steganocrypto'
docs.mkdir(parents=True, exist_ok=True)
(docs / 'README.txt').write_text(
    'SteganoCrypto 2.3.1 WAV. Linux x86_64. Built on Ubuntu 22.04 LTS.\n'
    'Use --appimage-extract to access and replace bundled shared libraries.\n'
    'License notices for dependencies are in the adjacent directories.\n'
    'Ubuntu sources: https://launchpad.net/ubuntu/jammy/+sources\n'
    'AppImage runtime: https://github.com/AppImage/type2-runtime\n'
)
assert (library_dir / 'libQt6Widgets.so.6').is_file()
assert (library_dir / 'libcrypto.so.3').is_file()
assert (root / 'usr/plugins/platforms/libqxcb.so').is_file()
assert (root / 'usr/plugins/platforms/libqwayland-generic.so').is_file()
PY

cat > "$context/AppRun" <<'APP'
#!/bin/sh
set -eu
dir=${APPDIR:-$(dirname -- "$(readlink -f -- "$0")")}
export LD_LIBRARY_PATH="$dir/usr/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export QT_PLUGIN_PATH="$dir/usr/plugins"
export QT_QPA_PLATFORM_PLUGIN_PATH="$dir/usr/plugins/platforms"
exec "$dir/usr/bin/steganocrypto" "$@"
APP
chmod 755 "$context/AppRun"

cat > "$context/steganocrypto.desktop" <<'DESKTOP'
[Desktop Entry]
Type=Application
Name=SteganoCrypto
Exec=steganocrypto
Icon=steganocrypto
Categories=Utility;
Terminal=false
DESKTOP

cat > "$context/steganocrypto.svg" <<'ICON'
<svg xmlns="http://www.w3.org/2000/svg" width="64" height="64">
  <rect width="64" height="64" rx="10" fill="#14233a"/>
  <text x="32" y="41" text-anchor="middle" fill="#fff" font-family="sans-serif" font-size="26" font-weight="bold">SC</text>
</svg>
ICON

docker buildx build --platform linux/amd64 --target bundle \
    --secret id=host_ca,src="$cert" \
    --output "type=local,dest=$work/AppDir" "$context"
chmod -R a+rX "$work/AppDir"

curl -fsSL --retry 2 -o "$work/appimagetool" \
    https://github.com/AppImage/appimagetool/releases/download/continuous/appimagetool-x86_64.AppImage
curl -fsSL --retry 2 -o "$work/runtime" \
    https://github.com/AppImage/type2-runtime/releases/download/continuous/runtime-x86_64
chmod 755 "$work/appimagetool"
ARCH=x86_64 "$work/appimagetool" --appimage-extract-and-run -n \
    --runtime-file "$work/runtime" "$work/AppDir" "$work/SteganoCrypto.AppImage"
install -m 755 "$work/SteganoCrypto.AppImage" "$output"
printf 'Готовый файл для флешки — %s\n' "$output"
