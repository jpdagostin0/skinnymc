#!/bin/sh
# Build a static, size-trimmed Qt (Core, Network, Concurrent only) for linking SkinnyMC into one binary
# that needs no Qt at runtime.
#
#   scripts/build-static-qt.sh [prefix]          (default prefix: ~/.cache/skinnymc-qt/static)
#   cmake -S . -B build-static -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF \
#         -DCMAKE_PREFIX_PATH=<prefix>
#
# Needs: curl, tar, cmake, ninja, a C++ compiler, and OpenSSL headers. libssl is loaded at runtime for HTTPS,
# unless QT_OPENSSL=linked links it in (for a fully static binary, see scripts/build-musl.sh).
set -eu

QT_VERSION=6.11.2
QT_SHA256=5b2e00eccaf5a4d8c14134ffa0ea8dfd0a35ae1ffc7f8d87fa4305a1ed23cf22
QT_URL="https://download.qt.io/official_releases/qt/${QT_VERSION%.*}/${QT_VERSION}/submodules/qtbase-everywhere-src-${QT_VERSION}.tar.xz"

work="${SKINNYMC_QT_WORK:-$HOME/.cache/skinnymc-qt}"
prefix="${1:-$work/static}"
src="$work/qtbase-everywhere-src-${QT_VERSION}"
tarball="$work/qtbase-${QT_VERSION}.tar.xz"

mkdir -p "$work"
if [ ! -d "$src" ]; then
    [ -f "$tarball" ] || curl -fL --retry 3 -o "$tarball" "$QT_URL"
    echo "$QT_SHA256  $tarball" | sha256sum -c -
    tar -C "$work" -xf "$tarball"
fi

if [ "${QT_OPENSSL:-runtime}" = linked ]; then
    openssl="-openssl-linked"
    openssl_cmake="-DOPENSSL_USE_STATIC_LIBS=ON"
else
    openssl="-openssl-runtime"
    openssl_cmake=""
fi

build="$work/build-${QT_VERSION}"
rm -rf "$build"
mkdir -p "$build"
cd "$build"

# Everything SkinnyMC doesn't use is switched off; see README.md ("Static build").
"$src/configure" \
    -prefix "$prefix" \
    -static -release -optimize-size -gc-binaries \
    -nomake examples -nomake tests -nomake benchmarks -nomake manual-tests -nomake minimal-static-tests \
    -no-gui -no-widgets -no-dbus -no-icu -no-glib \
    -no-feature-sql -no-feature-testlib -no-feature-printsupport \
    -no-feature-mimetype -no-feature-sharedmemory -no-feature-systemsemaphore \
    -no-feature-sctp -no-feature-dtls -no-feature-ocsp -no-feature-gssapi -no-feature-libproxy \
    -no-feature-brotli -no-feature-zstd -no-feature-journald -no-feature-slog2 \
    -no-feature-backtrace -no-feature-permissions -no-feature-networklistmanager \
    -no-feature-timezone -no-feature-hijricalendar -no-feature-islamiccivilcalendar -no-feature-jalalicalendar \
    -no-feature-topleveldomain -no-feature-publicsuffix-qt -no-feature-publicsuffix-system -no-feature-networkdiskcache \
    -no-feature-animation -no-feature-easingcurve \
    -no-feature-identityproxymodel -no-feature-transposeproxymodel -no-feature-concatenatetablesproxymodel \
    -no-feature-system-doubleconversion -no-feature-system-libb2 \
    "$openssl" -qt-pcre -system-zlib \
    -- -G Ninja $openssl_cmake

cmake --build . --parallel
cmake --install .
echo "Static Qt installed to $prefix"
