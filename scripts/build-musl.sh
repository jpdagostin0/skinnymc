#!/bin/sh
# Build SkinnyMC as one fully static executable (musl libc; curl, wolfSSL and every other library linked in): it
# runs on any x86_64 Linux without installing anything but Java.
#
#   scripts/build-musl.sh        -> prints the path of the finished skinnymc
#
# Outside Alpine Linux it sets up an Alpine root in $SKINNYMC_MUSL_DIR (default ~/.cache/skinnymc-musl) and runs
# itself there with bubblewrap (bwrap); no root rights needed. Inside Alpine (a container, CI) it builds directly.
# Extra CMake arguments can be passed in $SKINNYMC_CMAKE_ARGS (e.g. FETCHCONTENT_SOURCE_DIR_* for offline builds).
set -eu

ALPINE_VERSION=3.23.8
ALPINE_SHA256=56e2810205c17a5dff78cdd7b2c2af4ccdef16f18d765d5bb0f527438b136676

source_dir=$(cd "$(dirname "$0")/.." && pwd)

if [ ! -f /etc/alpine-release ]; then
    work="${SKINNYMC_MUSL_DIR:-$HOME/.cache/skinnymc-musl}"
    root="$work/root"
    if [ ! -f "$root/etc/alpine-release" ]; then
        mkdir -p "$root"
        tarball="$work/alpine-minirootfs-$ALPINE_VERSION-x86_64.tar.gz"
        curl -fL --retry 3 -o "$tarball" \
            "https://dl-cdn.alpinelinux.org/alpine/v${ALPINE_VERSION%.*}/releases/x86_64/alpine-minirootfs-$ALPINE_VERSION-x86_64.tar.gz"
        echo "$ALPINE_SHA256  $tarball" | sha256sum -c -
        tar -xzf "$tarball" -C "$root"
    fi
    mkdir -p "$work/home"
    bwrap --unshare-user --uid 0 --gid 0 --share-net \
        --bind "$root" / --dev /dev --proc /proc --tmpfs /tmp \
        --ro-bind /etc/resolv.conf /etc/resolv.conf \
        --bind "$source_dir" /src --bind "$work/home" /work \
        --setenv HOME /work --setenv PATH /usr/sbin:/usr/bin:/sbin:/bin \
        --setenv SKINNYMC_CMAKE_ARGS "${SKINNYMC_CMAKE_ARGS:-}" \
        /bin/sh /src/scripts/build-musl.sh
    echo "Static SkinnyMC: $work/home/build/skinnymc"
    exit 0
fi

apk add --no-cache build-base linux-headers cmake samurai perl git openjdk17-jdk

jdk=/usr/lib/jvm/java-17-openjdk/bin
# shellcheck disable=SC2086 # SKINNYMC_CMAKE_ARGS is a list of arguments
cmake -S "$source_dir" -B "$HOME/build" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF -DLauncher_STATIC_BUILD=ON \
    -DJava_JAVAC_EXECUTABLE="$jdk/javac" -DJava_JAVA_EXECUTABLE="$jdk/java" -DJava_JAR_EXECUTABLE="$jdk/jar" \
    ${SKINNYMC_CMAKE_ARGS:-}
cmake --build "$HOME/build"
strip "$HOME/build/skinnymc"
ls -l "$HOME/build/skinnymc"
