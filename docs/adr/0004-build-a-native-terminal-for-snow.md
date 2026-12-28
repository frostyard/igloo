# 0004 — Build a native terminal for Snow

- **Status:** Accepted
- **Date:** 2026-12-28

## Context

Snow needs a terminal that is present at first login, works offline, and
can be used to repair the system. The existing Igloo Flatpak is available
separately through the Frostyard remote.

## Decision

Build the same Igloo sources against Debian's libraries as the
`frostyard-igloo-terminal` package. The native app appears as Terminal and
installs `igloo-terminal`, leaving `/usr/bin/ptyxis` alone. On first native
use, copy compatible Ptyxis preferences and regular custom palettes without
replacing existing Igloo choices or removing Ptyxis data. Keep the Flatpak
build and its release workflow unchanged.

## Consequences

The Debian build has its own test job because the GNOME SDK does not ship
dconf. This repository builds the package but does not publish it or select
it in Snow's image. The native and Flatpak builds share an application ID;
installing both is not a supported Snow configuration.

## Alternatives considered

- **Include the Flatpak in Snow:** Snow would rely on the Flatpak and its
  runtime for the first-login and recovery terminal.
- **Continue shipping Ptyxis:** Snow would not get Igloo's nsl integration.

## References

- Shapes: [Build and release](../design/build-and-release.md)
- Builds on: [ADR-0001](0001-follow-ptyxis-upstream.md),
  [ADR-0002](0002-adopt-the-repository-baseline.md),
  [ADR-0003](0003-rename-the-application-id.md)
- Amended in part by: [ADR-0005](0005-publish-the-debian-forky-package.md) (Debian publication)
