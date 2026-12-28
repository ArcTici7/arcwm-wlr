# arcwm

A dwindle-only Wayland compositor with animations, blur, shadows, rounded
corners, opacity and dimming. Forked from
[mangowm](https://github.com/mangowm/mango) 0.19.22, with wlroots 0.20 and
SceneFX 0.5 bundled.

## Install (Arch, x86-64-v3)

Add to `/etc/pacman.conf`:

```ini
[arcwm]
SigLevel = Optional TrustAll
Server = https://github.com/ArcTici7/arcwm-wlr/releases/download/repo
```

Then run `sudo pacman -Syu arcwm`.

## Configure

```sh
mkdir -p ~/.config/arcwm
cp /etc/arcwm/config.toml ~/.config/arcwm/
```

## Control

`arctl` talks to the running compositor; see `man arctl`.

```sh
arctl get scanout
arctl get tearing
arctl get gaming
```

A window rule's `max_fps` caps a window's frame rate while it is not focused.

## License

GPL-3.0-or-later, see [LICENSE](LICENSE). Copyright of the original code stays
with the mangowm authors and the projects it builds on (dwl, dwm, sway, tinywl).
