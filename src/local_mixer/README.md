# Local Mixer

**Component** (C++20, host). The desktop apps' own view of the mixer (`LocalMixerObserver`): full names,
icons and float volumes, read through a pull API and announced through one
wake callback, so the UI thread decides when to redraw.

Used by [App Core](../app_core/README.md).

API: [`vmxdeck_local_mixer`](https://kohsh.github.io/vmx-deck/group__vmxdeck__local__mixer.html).
