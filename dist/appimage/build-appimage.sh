#!/usr/bin/env bash
# Gera PurpleU-<versão>-x86_64.AppImage contendo:
#   - purpleu  (interface Qt6)
#   - Cemu     (núcleo, GTK3)  -> usr/bin/Cemu + dados em usr/share/Cemu
#
# Uso: dist/appimage/build-appimage.sh <purpleu-bin> <cemu-bin-dir> [saida]
#   <purpleu-bin>   binário da interface (ex.: build-ui/purpleu)
#   <cemu-bin-dir>  pasta bin/ do Cemu compilado (contém Cemu_release, resources, gameProfiles...)
#   [saida]         pasta de saída (padrão: ./artifacts)
set -euo pipefail

PURPLEU_BIN="$(realpath "${1:?informe o binário purpleu}")"
CEMU_BIN_DIR="$(realpath "${2:?informe a pasta bin/ do Cemu}")"
OUT_DIR="$(realpath -m "${3:-artifacts}")"
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ARCH="$(uname -m)"
VERSION="${VERSION:-$(git rev-parse --short HEAD 2>/dev/null || echo dev)}"

WORK="$(pwd)/appimage-work"
APPDIR="$WORK/AppDir"
rm -rf "$WORK"; mkdir -p "$WORK" "$OUT_DIR"

# AppImages das ferramentas rodam sem FUSE (containers/CI)
export APPIMAGE_EXTRACT_AND_RUN=1
export NO_STRIP=1

cd "$WORK"
echo ">> Baixando linuxdeploy e plugins"
BASE=https://github.com/linuxdeploy
curl -sSfLO "$BASE/linuxdeploy/releases/download/continuous/linuxdeploy-$ARCH.AppImage"
curl -sSfLO "$BASE/linuxdeploy-plugin-qt/releases/download/continuous/linuxdeploy-plugin-qt-$ARCH.AppImage"
curl -sSfLO "$BASE/linuxdeploy-plugin-appimage/releases/download/continuous/linuxdeploy-plugin-appimage-$ARCH.AppImage"
curl -sSfLO "https://raw.githubusercontent.com/linuxdeploy/linuxdeploy-plugin-gtk/master/linuxdeploy-plugin-gtk.sh"
chmod +x linuxdeploy*.AppImage linuxdeploy-plugin-gtk.sh

echo ">> Montando AppDir"
mkdir -p "$APPDIR/usr/bin" "$APPDIR/usr/share/Cemu" \
         "$APPDIR/usr/share/applications" \
         "$APPDIR/usr/share/icons/hicolor/256x256/apps"

install -m755 "$PURPLEU_BIN" "$APPDIR/usr/bin/purpleu"

# Cemu: binário em usr/bin, dados (resources, gameProfiles, ...) em usr/share/Cemu
CEMU_EXE="$CEMU_BIN_DIR/Cemu_release"
[[ -f "$CEMU_EXE" ]] || CEMU_EXE="$CEMU_BIN_DIR/Cemu"
[[ -f "$CEMU_EXE" ]] || { echo "ERRO: executável do Cemu não encontrado em $CEMU_BIN_DIR"; exit 1; }
install -m755 "$CEMU_EXE" "$APPDIR/usr/bin/Cemu"
for item in "$CEMU_BIN_DIR"/*; do
  case "$(basename "$item")" in Cemu|Cemu_release) continue ;; esac
  cp -r "$item" "$APPDIR/usr/share/Cemu/"
done

cp "$HERE/purpleu.desktop" "$APPDIR/usr/share/applications/purpleu.desktop"
cp "$HERE/purpleu.png"     "$APPDIR/usr/share/icons/hicolor/256x256/apps/purpleu.png"

# plugin Qt precisa achar o qmake do Qt6
export QMAKE="${QMAKE:-$(command -v qmake6 || command -v qmake-qt6 || command -v qmake)}"
export DEPLOY_GTK_VERSION=3
# suporte a Wayland nativo na interface (ignorado se o plugin não existir)
export EXTRA_PLATFORM_PLUGINS="libqwayland-egl.so;libqwayland-generic.so"
export LINUXDEPLOY_OUTPUT_VERSION="$VERSION"
export OUTPUT="PurpleU-$VERSION-$ARCH.AppImage"

echo ">> Rodando linuxdeploy"
# apprun-hooks do plugin GTK são criados aqui; o Cemu é copiado como executável extra
./linuxdeploy-$ARCH.AppImage \
  --appdir "$APPDIR" \
  -d "$APPDIR/usr/share/applications/purpleu.desktop" \
  -i "$APPDIR/usr/share/icons/hicolor/256x256/apps/purpleu.png" \
  -e "$APPDIR/usr/bin/purpleu" \
  -e "$APPDIR/usr/bin/Cemu" \
  --plugin qt \
  --plugin gtk

# o Cemu usa o libwayland do sistema (o empacotado costuma quebrar)
rm -f "$APPDIR"/usr/lib/libwayland-*.so*

# fontconfig do host (evita fontes quebradas no Cemu/GTK)
if [[ -d "$APPDIR/apprun-hooks" ]]; then
  echo 'export FONTCONFIG_PATH=/etc/fonts' >> "$APPDIR/apprun-hooks/linuxdeploy-plugin-gtk.sh"
fi

echo ">> Gerando AppImage"
./linuxdeploy-$ARCH.AppImage --appdir "$APPDIR" --output appimage

mv -f PurpleU-*.AppImage "$OUT_DIR/"
echo ">> Pronto:"; ls -lh "$OUT_DIR"/PurpleU-*.AppImage
