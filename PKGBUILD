# Maintainer: arcwire <https://github.com/ArcTici7/arcwm-wlr>
pkgname=arcwm
pkgver=0.1.0
pkgrel=1
pkgdesc='Lean dwindle-only Wayland compositor forked from MangoWM 0.19.22'
arch=('x86_64')
url='https://github.com/ArcTici7/arcwm-wlr'
license=('GPL-3.0-or-later')
depends=(
  'wayland'
  'libinput'
  'libxkbcommon'
  'mesa'
  'pixman'
  'libdrm'
  'pango'
  'cairo'
  'cjson'
  'pcre2'
  'libliftoff'
  'libdisplay-info'
  'seatd'
  'xcb-util-wm'
  'xcb-util-renderutil'
  'lcms2'
  'xorg-xwayland'
)
makedepends=(
  'meson'
  'ninja'
  'wayland-protocols'
  'pkgconf'
  'git'
)
provides=('arcwm')
conflicts=('arcwm-git')
source=(
  "$pkgname-$pkgver.tar.gz::https://github.com/ArcTici7/arcwm-wlr/archive/refs/tags/v$pkgver.tar.gz"
  "wlroots-0.20.2.tar.gz::https://gitlab.freedesktop.org/wlroots/wlroots/-/archive/0.20.2/wlroots-0.20.2.tar.gz"
  "scenefx-0.5.tar.gz::https://github.com/wlrfx/scenefx/archive/refs/tags/0.5.tar.gz"
)
sha256sums=('SKIP' 'SKIP' 'SKIP')

build() {
export CFLAGS="${CFLAGS/-march=x86-64/} -march=x86-64-v3 -mtune=generic"
export CXXFLAGS="${CXXFLAGS/-march=x86-64/} -march=x86-64-v3 -mtune=generic"

  local deps_prefix="$srcdir/deps"

  # 1. Static pinned wlroots 0.20.2
  meson setup "$srcdir/build-wlroots" "$srcdir/wlroots-0.20.2" \
    --prefix="$deps_prefix" --libdir=lib \
    --buildtype=release \
    --default-library=static -Dwerror=false \
    -Dexamples=false -Dbackends=drm,libinput,x11 \
    -Drenderers=gles2 -Dxwayland=enabled
  meson compile -C "$srcdir/build-wlroots"
  meson install -C "$srcdir/build-wlroots"

  # 2. Static pinned scenefx 0.5
  PKG_CONFIG_PATH="$deps_prefix/lib/pkgconfig" \
  meson setup "$srcdir/build-scenefx" "$srcdir/scenefx-0.5" \
    --prefix="$deps_prefix" --libdir=lib \
    --buildtype=release \
    --default-library=static -Dwerror=false \
    -Dexamples=false
  meson compile -C "$srcdir/build-scenefx"
  meson install -C "$srcdir/build-scenefx"

  # 3. arcwm linked against the private static prefix
  cd "$srcdir/$pkgname-wlr-$pkgver"
  PKG_CONFIG_PATH="$deps_prefix/lib/pkgconfig" \
  arch-meson build -Dxwayland=enabled
  meson compile -C build
}

package() {
  cd "$srcdir/$pkgname-wlr-$pkgver"
  meson install -C build --destdir "$pkgdir"
  install -Dm644 LICENSE "$pkgdir/usr/share/licenses/$pkgname/LICENSE"
}
