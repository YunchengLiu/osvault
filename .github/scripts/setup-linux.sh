#!/usr/bin/env bash
set -euo pipefail

preset=${1:?Pass the Linux preset name}
gcc_version=15
llvm_version=22
tools_dir=$(realpath -m "build/$preset/tools")
mkdir -p "$tools_dir/bin"

packages=(libsecret-1-dev libglib2.0-dev gnome-keyring)
case "$preset" in
    linux-gcc-*)
        # Ubuntu 24.04 needs a newer libstdc++ for C++23 range constructors.
        if ! command -v "g++-$gcc_version" >/dev/null; then
            sudo add-apt-repository --yes --no-update ppa:ubuntu-toolchain-r/test
            packages+=("g++-$gcc_version")
        fi
        ;;
    linux-clang-libcxx-*|linux-clang-libstdcxx-*)
        packages+=("clang-$llvm_version" "llvm-$llvm_version")
        if [[ $preset == linux-clang-libcxx-* ]]; then
            packages+=("lld-$llvm_version" "libc++-$llvm_version-dev"
                       "libunwind-$llvm_version-dev" "libclang-rt-$llvm_version-dev")
        fi
        ;;
    *)
        echo "Unsupported Linux preset: $preset" >&2
        exit 1
        ;;
esac

sudo apt-get update
sudo apt-get install --no-install-recommends -y "${packages[@]}"

if [[ $preset == linux-gcc-* ]]; then
    compiler=$(command -v "g++-$gcc_version")
    ln -s "$compiler" "$tools_dir/bin/g++"
    echo "CXX=$compiler" >> "$GITHUB_ENV"
else
    "llvm-config-$llvm_version" --bindir >> "$GITHUB_PATH"
fi
printf '%s\n' "$tools_dir/bin" >> "$GITHUB_PATH"

# Scoped fixture cleanup needs --env in both tools.
if [[ $(pgrep --help 2>/dev/null) == *--env* && $(pkill --help 2>/dev/null) == *--env* ]]; then
    exit 0
fi

# Build only pgrep/pkill and keep them local to this CI job.
archive="$tools_dir/procps-ng-4.0.6.tar.xz"
curl --fail --location --retry 3 \
    https://sourceforge.net/projects/procps-ng/files/Production/procps-ng-4.0.6.tar.xz/download \
    --output "$archive"
printf '%s  %s\n' \
    67bea6fbc3a42a535a0230c9e891e5ddfb4d9d39422d46565a2990d1ace15216 \
    "$archive" | sha256sum --check
tar -xf "$archive" -C "$tools_dir"
pushd "$tools_dir/procps-ng-4.0.6"
./configure --disable-shared --enable-static --without-ncurses --disable-nls --disable-numa
make -j2 src/pgrep src/pkill
install -m 755 src/pgrep src/pkill "$tools_dir/bin/"
popd
