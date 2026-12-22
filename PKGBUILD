# Maintainer: Robert Kuszinger <kuszinger@gmail.com>
pkgname=pacalwm
pkgver=0.01beta
pkgrel=1
pkgdesc="Retro Turbo Pascal / Turbo Vision X11 Window Manager"
arch=('x86_64')
url="https://github.com/kuszinger/pacalwm"
license=('MIT')
depends=('libx11')
optdepends=(
    'alacritty: Recommended default terminal emulator'
    'maim: Recommended screenshot capture tool for pacalshot'
    'xclip: Clipboard interface for pacalshot and X11 copy/paste'
    'dunst: Lightweight desktop notification daemon'
    'network-manager-applet: System tray network applet (nm-applet)'
    'polkit-kde-agent: KDE Polkit authentication agent'
    'polkit-gnome: GNOME Polkit authentication agent'
    'xfce4-power-manager: Display and battery power management'
)
makedepends=('fpc')
source=()

build() {
    cd "$startdir"
    make all
}

package() {
    cd "$startdir"
    make install DESTDIR="$pkgdir" PREFIX=/usr
    install -Dm644 "$startdir/LICENSE" "$pkgdir/usr/share/licenses/$pkgname/LICENSE"
}
