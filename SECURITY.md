# Security

## Reporting a vulnerability

Please don't open a public issue. Use
[Report a vulnerability](https://github.com/kohsh/vmx-deck/security/advisories/new)
on this repository's Security tab: only the maintainer sees it.

Say which version and system it affects, what an attacker could do, and how to
reproduce it.

This is a small project without a fixed response time. You will be credited in
the advisory unless you'd rather not be.

## Supported versions

Fixes go into the latest release. Older ones aren't patched.

## What matters most here

[The security page](docs/topics/security.md) says who may connect and how that
is enforced. Reports about any of these are especially welcome:

- **The network:** anything a device can do before it has paired, and any way
  around pairing, approval or revoking.
- **The web mixer:** a web site reaching it through the user's browser.
- **Updates:** a deck or an app accepting firmware it shouldn't.

A flaw in the bootloader or the encrypted link belongs to
[Embr](https://github.com/kohsh/embr/security/advisories/new). If you aren't
sure, report it here.

## Checking a download

Each release has checksums, an SBOM (`vmxdeck-<version>.spdx.json`) and signed
build provenance: `gh attestation verify <file> -R kohsh/vmx-deck`.
