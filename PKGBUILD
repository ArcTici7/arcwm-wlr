# Maintainer: arcwire <https://github.com/ArcTici7/arcwm-wlr>
pkgname=arcwm
pkgver=0.1.3
pkgrel=1
pkgdesc='Lean dwindle-only Wayland compositor (x86-64-v3) forked from MangoWM 0.19.22'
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
sha256sums=(
  'SKIP'
  'd4d7c5f4ff5729d5eff33859b58ab7ced812aca54367b75ecbdaf9aae448fff6'
  '0fa8ecca0e310f813efd052624c5ed7d9153d6a0fdead5cc957d34c07f9a86c6'
)

build() {
  export CFLAGS="${CFLAGS/-march=x86-64/} -march=x86-64-v3"
  export CXXFLAGS="${CXXFLAGS/-march=x86-64/} -march=x86-64-v3"

  local deps_prefix="$srcdir/deps"
  local priv_libdir="/usr/lib/arcwm"

  # 1. Pinned wlroots 0.20.2 (private shared lib bundled into /usr/lib/arcwm)
  meson setup "$srcdir/build-wlroots" "$srcdir/wlroots-d783533489e1f75d6886c2ab5c5960090ef268f8" \
    --prefix="$deps_prefix" --libdir=lib \
    --buildtype=release \
    --default-library=shared \
    -Dwerror=false \
    -Dexamples=false -Dbackends=drm,libinput,x11 \
    -Drenderers=gles2 -Dxwayland=enabled
  meson compile -C "$srcdir/build-wlroots"
  meson install -C "$srcdir/build-wlroots"

  # 2. Pinned scenefx 0.5 (private shared lib linked against pinned wlroots)
  PKG_CONFIG_PATH="$deps_prefix/lib/pkgconfig" \
  LDFLAGS="$LDFLAGS -Wl,-rpath,$priv_libdir" \
  meson setup "$srcdir/build-scenefx" "$srcdir/scenefx-0.5" \
    --prefix="$deps_prefix" --libdir=lib \
    --buildtype=release \
    --default-library=shared \
    -Dwerror=false \
    -Dexamples=false
  meson compile -C "$srcdir/build-scenefx"
  meson install -C "$srcdir/build-scenefx"

  # 3. arcwm + arctl + arcwmnag using private rpath to /usr/lib/arcwm
  cd "$srcdir/$pkgname-wlr-$pkgver"
  PKG_CONFIG_PATH="$deps_prefix/lib/pkgconfig" \
  LDFLAGS="$LDFLAGS -Wl,-rpath,$priv_libdir -Wl,-rpath-link,$deps_prefix/lib" \
  arch-meson build -Dxwayland=enabled
  meson compile -C build
}

package() {
  cd "$srcdir/$pkgname-wlr-$pkgver"
  meson install -C build --destdir "$pkgdir"

  install -d "$pkgdir/usr/lib/arcwm"
  cp -P "$srcdir/deps/lib"/libwlroots-0.20.so* "$pkgdir/usr/lib/arcwm/"
  cp -P "$srcdir/deps/lib"/libscenefx-0.5.so* "$pkgdir/usr/lib/arcwm/"

  install -Dm644 LICENSE "$pkgdir/usr/share/licenses/$pkgname/LICENSE"
}
