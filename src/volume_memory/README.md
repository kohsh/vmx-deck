# Volume Memory

**Component** (C++20, host). Remembers each app's volume and puts it back when
the app plays again (`AppVolumeMemory`). On macOS an app's volume otherwise
starts at 100% every time it launches.

- An app is known by `appVolumeKey()`: its bundle or executable path where the
  OS gives one, else its name; the OS system sounds are `system-sounds`.
- When a session appears with full control, its app's remembered volume is set
  on it. Every later change, from the deck, a web mixer, the app panel or the
  OS, is remembered.
- Volumes are kept in a text file (`AppVolumeStore`), written a second after a
  change and on stop: the apps keep it as `app-volumes.txt` beside the paired
  clients file, and the `server` takes `--app-volumes-file`.
- Mute is not remembered.

It runs its own `vmxdeck::local_mixer::LocalMixerObserver` on its own thread,
so it works whatever else is watching the mixer.

Used by [App Core](../app_core/README.md) and the [server](../server/README.md).

API: [`vmxdeck_volume_memory`](https://kohsh.github.io/vmx-deck/group__vmxdeck__volume__memory.html).
