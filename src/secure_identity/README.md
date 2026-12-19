# Secure Identity

**Component** (C11, host and web). VMX Deck's names for what it builds on
Embr Link:

- `vmxDeckSecureIdentity`, the secure channel's identity
  ([Embr Link Channel](https://github.com/kohsh/embr/tree/main/src/link/channel)):
  hellos start with two zero bytes (never the start of a plain wire frame)
  and `VXSC01`, and the keys mix in `"VMX Deck secure channel v1"`.
- `VMXDECK_HOST_KEY_FILE_TAG` and `VMXDECK_PAIRING_FILE_TAG`, the tags the
  host key and pairing files start with
  ([Embr Link Pairing](https://github.com/kohsh/embr/tree/main/src/link/pairing)).

These are fixed for good: a change breaks every paired phone and browser
and every existing file. The channel, the pairing store and the secure
transports themselves are Embr's (`embr::link_channel`,
`embr::link_pairing`, `embr::link_secure`).

Used by [Web Client](../web_client/README.md) (the browser's end),
[Server](../server/README.md), [Host Service](../host_service/README.md),
[App Core](../app_core/README.md) and the
[server test client](../server_test_client/README.md).

API: [`vmxdeck_secure_identity`](https://kohsh.github.io/vmx-deck/group__vmxdeck__secure__identity.html).
