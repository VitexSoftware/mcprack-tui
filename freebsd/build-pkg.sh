#!/bin/sh
# Builds dist/mcprack-tui-<version>-FreeBSD-<release>-<arch>.pkg. Run on FreeBSD.
#
# FreeBSD has no tvterm or tvision-widgets package, so tvterm-core and
# tvision-widgets are compiled from source and linked statically. Set
# TVTERM_SOURCE or TVWIDGETS_SOURCE to use a local tree instead of downloading.
set -eu

TVTERM_COMMIT=1e6e7b42f3cdb45f8ec322e701f64591f79346a9
TVTERM_SHA256=9c7c29ff8ff792d6016533e20b061d515159a78ea6c3d769e3638b3e1dc7a5ea
TVWIDGETS_COMMIT=43c102300839fd00babcf0cae2cd09e6c6b11ee2
TVWIDGETS_SHA256=b30ae1c6254c516d4b490758af181ccd8a029b2d87276a1351687b13588b93ec

RUNTIME_PACKAGES="curl gettext-runtime libvterm md4c tvision"
BUILD_PACKAGES="cmake-core gettext-tools nlohmann-json pkgconf python3"

src=$(cd "$(dirname "$0")/.." && pwd)
work=$src/build/freebsd
stage=$work/stage

for p in $RUNTIME_PACKAGES $BUILD_PACKAGES; do
    if ! pkg info -e "$p"; then
        echo "Missing packages. Install them with:" >&2
        echo "  pkg install $RUNTIME_PACKAGES $BUILD_PACKAGES" >&2
        exit 1
    fi
done

rm -rf "$work"
mkdir -p "$work" "$src/dist"

if [ -z "${TVTERM_SOURCE:-}" ]; then
    fetch -qo "$work/tvterm.tar.gz" "https://github.com/VitexSoftware/tvterm/archive/$TVTERM_COMMIT.tar.gz"
    if [ "$(sha256 -q "$work/tvterm.tar.gz")" != "$TVTERM_SHA256" ]; then
        echo "tvterm.tar.gz: checksum mismatch" >&2
        exit 1
    fi
    tar -xzf "$work/tvterm.tar.gz" -C "$work"
    TVTERM_SOURCE=$work/tvterm-$TVTERM_COMMIT
fi

if [ -z "${TVWIDGETS_SOURCE:-}" ]; then
    fetch -qo "$work/tvision-widgets.tar.gz" \
        "https://github.com/VitexSoftware/tvision-widgets/archive/$TVWIDGETS_COMMIT.tar.gz"
    if [ "$(sha256 -q "$work/tvision-widgets.tar.gz")" != "$TVWIDGETS_SHA256" ]; then
        echo "tvision-widgets.tar.gz: checksum mismatch" >&2
        exit 1
    fi
    tar -xzf "$work/tvision-widgets.tar.gz" -C "$work"
    TVWIDGETS_SOURCE=$work/tvision-widgets-$TVWIDGETS_COMMIT
fi

cmake -S "$src" -B "$work/cmake" -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr/local \
    -DMCPRACK_TUI_TVTERM_SOURCE="$TVTERM_SOURCE" \
    -DMCPRACK_TUI_TVWIDGETS_SOURCE="$TVWIDGETS_SOURCE"
cmake --build "$work/cmake" -j "$(sysctl -n hw.ncpu)"
ctest --test-dir "$work/cmake" --output-on-failure

DESTDIR=$stage cmake --install "$work/cmake" --strip
version=$(sed -n 's/^CMAKE_PROJECT_VERSION:STATIC=//p' "$work/cmake/CMakeCache.txt")
share=$stage/usr/local/share
licenses=$share/licenses/mcprack-tui-$version

install -d "$share/man/man1" "$share/icons/hicolor/scalable/apps" "$share/metainfo" "$share/doc/mcprack-tui" \
    "$licenses"
gzip -9nc "$src/man/mcprack-tui.1" > "$share/man/man1/mcprack-tui.1.gz"
install -m 0644 "$src/mcprack-tui.svg" "$share/icons/hicolor/scalable/apps/"
install -m 0644 "$src/debian/cz.vitexsoftware.mcprack_tui.metainfo.xml" "$share/metainfo/"
install -m 0644 "$src/README.md" "$src/docs/ARCHITECTURE.md" "$share/doc/mcprack-tui/"
install -m 0644 "$src/LICENSE" "$licenses/LICENSE"
install -m 0644 "$TVTERM_SOURCE/COPYRIGHT" "$licenses/LICENSE.tvterm"
install -m 0644 "$TVWIDGETS_SOURCE/LICENSE" "$licenses/LICENSE.tvision-widgets"

(cd "$stage/usr/local" && find . -type f | sed 's|^\./||' | sort) > "$work/plist"
# shellcheck disable=SC2086
pkg query '    "%n": {origin: "%o", version: "%v"}' $RUNTIME_PACKAGES > "$work/deps"
sed -e "s/@VERSION@/$version/" -e "/@DEPS@/{
r $work/deps
d
}" "$src/freebsd/manifest.in" > "$work/manifest"

pkg create -M "$work/manifest" -p "$work/plist" -r "$stage" -o "$work"
name=mcprack-tui-$version-FreeBSD-$(uname -r | cut -d. -f1)-$(uname -p).pkg
mv "$work/mcprack-tui-$version.pkg" "$src/dist/$name"
(cd "$src/dist" && sha256 "$name" > "$name.sha256")
echo "$src/dist/$name"
