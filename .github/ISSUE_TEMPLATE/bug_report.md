---
name: Bug report
about: Something in arcwm isn't working correctly
title: ""
labels: "A: bug"
assignees: ""
---

## Checklist

- [ ] I have tested this on the latest arcwm version (main branch) and the required wlroots / 我已使用最新版本测试过此问题

## Info

arcwm version(arcwm -v):
wlroots version:

## Crash track
1. you need to build arcwm by enabling the asan flag.
```bash
meson build -Dprefix=/usr -Dasan=true