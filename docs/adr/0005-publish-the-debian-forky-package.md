# 0005 — Publish the Debian Forky package

- **Status:** Accepted
- **Date:** 2026-12-28

## Context

Igloo already builds `frostyard-igloo-terminal` against Forky's GTK and VTE
([ADR-0004](0004-build-a-native-terminal-for-snow.md)). The package needs a
release path to Frostyard's APT repository before Snow can select it.

## Decision

A maintainer runs `deb.yml` on `main` to build and test the Forky package,
attest the `.deb`, attach it to a `deb-*` GitHub release and ask
`frostyard/apt-publisher` to publish it. The package carries a `~deb14`
version marker. Publication requires an apt-publisher registration limited to
`forky/main` that requires provenance from `deb.yml` at `refs/heads/main`.

## Consequences

This adds publication to the native build in ADR-0004 without changing the
package's selection in Snow. The Flatpak still releases on `v*` tags. Igloo
needs the APT dispatch secret, not the APT signing key or storage credentials.

## Alternatives considered

- **Release with the Flatpak:** Coupling release triggers would require a
  Flatpak release for a Debian packaging-only update.

## References

- Shapes: [Build and release](../design/build-and-release.md)
- Builds on: [ADR-0004](0004-build-a-native-terminal-for-snow.md),
  core [ADR-0055](https://github.com/frostyard/core/blob/main/docs/adr/0055-publish-debian-packages-through-the-apt-publisher.md)
