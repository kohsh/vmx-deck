# Mixer Host

**Component** (C++20, host). The one vmx mixer every observer shares (`MixerHost`), with
`PeakRateRequest` settling the mixer-wide level rate between the clients that
each want their own.

Used by [Host Service](../host_service/README.md), [Local Mixer](../local_mixer/README.md), [Volume Memory](../volume_memory/README.md) and [App Core](../app_core/README.md).

API: [`vmxdeck_mixer_host`](https://kohsh.github.io/vmx-deck/group__vmxdeck__mixer__host.html).
