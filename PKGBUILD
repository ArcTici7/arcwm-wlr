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
  'xcb-util-wm'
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
  cd "$srcdir/$pkgname-wlr-$pkgver"
  # Build pinned wlroots 0.20.2 and scenefx 0.5 statically into arcwm
  arch-meson build \
    --default-library=static \
    -Dwrap_mode=nodownload \
    -Dxwayland=enabled
  meson compile -C build
}

package() {
  cd "$srcdir/$pkgname-wlr-$pkgver"
  meson install -C build --destdir "$pkgdir"
  install -Dm644 LICENSE "$pkgdir/usr/share/licenses/$pkgname/LICENSE"
}
