#!/bin/bash
# Builds the Linux release of Fixly - Ticket Management:
#   dist/Fixly-Ticket-Management-<version>-x86_64.AppImage
#   dist/Fixly-Ticket-Management-<version>-linux-x86_64.tar.gz   (same files, no AppImage runtime)
# It bundles the system Qt 6 libraries and plugins the app needs, so build it
# on the oldest Linux you want to support (the result needs that glibc or newer).
# Needs: cmake, a C++17 compiler, Qt 6 (Widgets, Sql, PrintSupport), and
# appimagetool (downloaded into packaging/ if it isn't on PATH).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
VERSION="$(sed -n 's/^project(FixlyTicketManagement VERSION \([0-9.]*\).*/\1/p' "$ROOT/CMakeLists.txt")"
BUILD="$ROOT/build-release"
DIST="$ROOT/dist"
APPDIR="$BUILD/Fixly-Ticket-Management.AppDir"

QTLIB="$(qtpaths6 --query QT_INSTALL_LIBS 2>/dev/null || echo /usr/lib/x86_64-linux-gnu)"
QTPLUG="$(qtpaths6 --query QT_INSTALL_PLUGINS 2>/dev/null || echo "$QTLIB/qt6/plugins")"

cmake -S "$ROOT" -B "$BUILD" -DCMAKE_BUILD_TYPE=Release -DFIXLY_BUILD_TESTS=ON
cmake --build "$BUILD" -j"$(nproc)"
rm -rf "$BUILD/test-data"
(cd "$BUILD" && ctest --output-on-failure)

rm -rf "$APPDIR"
mkdir -p "$APPDIR/usr/bin" "$APPDIR/usr/lib" "$APPDIR/usr/plugins"
cp "$BUILD/bin/fixly" "$APPDIR/usr/bin/"
strip "$APPDIR/usr/bin/fixly" || true

copyplug() {   # copyplug <folder> <pattern>...
    local dir="$1"; shift
    for pat in "$@"; do
        for f in "$QTPLUG/$dir"/$pat; do
            [ -e "$f" ] || continue
            mkdir -p "$APPDIR/usr/plugins/$dir"
            cp "$f" "$APPDIR/usr/plugins/$dir/"
        done
    done
}
copyplug platforms libqxcb.so 'libqwayland*.so' libqoffscreen.so
copyplug xcbglintegrations 'libqxcb-*.so'
copyplug wayland-shell-integration libxdg-shell.so libwl-shell-plugin.so libivi-shell.so libfullscreen-shell-v1.so libqt-shell.so
copyplug wayland-decoration-client libbradient.so
copyplug wayland-graphics-integration-client libqt-plugin-wayland-egl.so libshm-emulation-server.so
copyplug imageformats libqgif.so libqico.so libqjpeg.so libqsvg.so libqwebp.so
copyplug iconengines libqsvgicon.so
copyplug printsupport libcupsprintersupport.so
copyplug sqldrivers libqsqlite.so
copyplug platforminputcontexts libcomposeplatforminputcontextplugin.so libibusplatforminputcontextplugin.so
copyplug platformthemes libqxdgdesktopportal.so

# Qt, ICU and the smaller libraries Qt needs that many distributions don't
# install by default. glibc, libstdc++, X11, Wayland, fonts and the graphics
# drivers stay on the host.
BUNDLE='/libQt6|/libicu|/libb2\.|/libdouble-conversion|/libmd4c|/libpcre2-16|/libxcb-(cursor|icccm|image|keysyms|render-util|util)\.|/libxkbcommon-x11|/libwebp|/libsharpyuv'
collect() { ldd "$1" 2>/dev/null | awk '/=> \//{print $3}' | grep -E "$BUNDLE" || true; }
LIBS=$( (collect "$APPDIR/usr/bin/fixly"; find "$APPDIR/usr/plugins" -name '*.so' | while read -r f; do collect "$f"; done) | sort -u)
for _ in 1 2; do
    LIBS=$( (echo "$LIBS"; for l in $LIBS; do collect "$l"; done) | sort -u)
done
for l in $LIBS; do cp -L "$l" "$APPDIR/usr/lib/"; done

cat > "$APPDIR/usr/bin/qt.conf" <<'QT'
[Paths]
Prefix = ..
Plugins = plugins
Libraries = lib
QT
cat > "$APPDIR/AppRun" <<'RUN'
#!/bin/sh
HERE="$(dirname "$(readlink -f "$0")")"
export LD_LIBRARY_PATH="$HERE/usr/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export QT_PLUGIN_PATH="$HERE/usr/plugins"
exec "$HERE/usr/bin/fixly" "$@"
RUN
chmod +x "$APPDIR/AppRun"
cp "$ROOT/resources/icons/icon_colored.png" "$APPDIR/fixly-ticket-management.png"
cp "$APPDIR/fixly-ticket-management.png" "$APPDIR/.DirIcon"
sed "\$aX-AppImage-Version=$VERSION" "$ROOT/packaging/fixly-ticket-management.desktop" > "$APPDIR/fixly-ticket-management.desktop"

mkdir -p "$DIST"
TOOL="$(command -v appimagetool || true)"
if [ -z "$TOOL" ]; then
    TOOL="$ROOT/packaging/appimagetool"
    [ -x "$TOOL" ] || { curl -fsSL -o "$TOOL" https://github.com/AppImage/appimagetool/releases/download/continuous/appimagetool-x86_64.AppImage; chmod +x "$TOOL"; }
fi
ARCH=x86_64 "$TOOL" --appimage-extract-and-run --no-appstream "$APPDIR" "$DIST/Fixly-Ticket-Management-$VERSION-x86_64.AppImage" >/dev/null

TARDIR="Fixly-Ticket-Management-$VERSION"
rm -rf "$BUILD/$TARDIR" && cp -a "$APPDIR" "$BUILD/$TARDIR"
mv "$BUILD/$TARDIR/AppRun" "$BUILD/$TARDIR/fixly"
cp "$ROOT/LICENSE" "$ROOT/README.md" "$BUILD/$TARDIR/" 2>/dev/null || true
tar -C "$BUILD" -czf "$DIST/Fixly-Ticket-Management-$VERSION-linux-x86_64.tar.gz" "$TARDIR"
(cd "$DIST" && sha256sum "Fixly-Ticket-Management-$VERSION"-* > "SHA256SUMS-$VERSION-linux.txt")
echo "Done:"; ls -lh "$DIST"
