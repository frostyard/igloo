# Build and release

Living document. Rationale: [ADR-0002](../adr/0002-adopt-the-repository-baseline.md)
(the make gate and CI), [ADR-0001](../adr/0001-follow-ptyxis-upstream.md)
(the upstream build that Igloo keeps),
[ADR-0004](../adr/0004-build-a-native-terminal-for-snow.md) (the native Snow build), and
[ADR-0005](../adr/0005-publish-the-debian-forky-package.md) (the Debian release).
External contracts: the [Frostyard Flatpak remote](https://github.com/frostyard/flatpak-index)
and the [APT producer interface](https://github.com/frostyard/apt-publisher/blob/main/docs/specs/producer-interface.md).

## Overview

Igloo builds as a Flatpak from `org.frostyard.Igloo.json` on the GNOME
51 runtime. The manifest builds fast_float, simdutf and VTE 0.84.1, then this
checkout with meson (`-Dgeneric=igloo -Dlibc-compat=true`). A `v*` tag
publishes the Flatpak as an attested OCI image that the Frostyard remote
serves.

```
checkout ──► flatpak-builder (GNOME 51 SDK) ──► bundle (every run)
                                            └─► OCI image ──► ghcr.io ──► Frostyard remote (v* tags)
```

Debian Forky also builds `frostyard-igloo-terminal` from this checkout using
`debian/rules` and `-Dsnow-terminal=true`. The package uses Debian's GTK and
VTE, installs `/usr/bin/igloo-terminal` and a private `ptyxis-agent`, and
registers an `x-terminal-emulator` alternative. Its desktop name is Terminal.
Its application ID, settings ID and icon remain `org.frostyard.Igloo`.

Before reading settings or palettes, the native build copies validated
per-user Ptyxis settings from dconf even if the old schema is absent. It
preserves existing Igloo choices and commits preferences and the completion
marker together. Palette copies are best effort: non-regular files are skipped,
existing files are not overwritten, and a copy failure cannot prevent settings
import. The old program's settings and files are untouched; saved sessions
are not imported. The Files extension launches a window for a local folder
with an explicit working directory, independent of the profile's setting for
inheriting a previous directory. The Flatpak still runs its old Igloo ID
migration and has no native import or Files extension.

## Design

### The make gate

| Target | What it runs | Needs |
| --- | --- | --- |
| `make verify` | `scripts/check-template.mjs` and the Node tests in `test/` | Node 22 or later (`mise install`) |
| `make test` | flatpak-builder builds the dependencies into `build-dir` (`--stop-at=ptyxis`); then, inside that build environment, `meson setup _build` and `meson test` build Igloo and run `testsuite/` | flatpak, flatpak-builder and the GNOME 51 SDK |
| `make test-native` | Builds the unsigned Debian binary package and runs Meson tests with `-Dsnow-terminal=true`, including the dconf import, CLI help and Files provider tests | Debian Forky without Ptyxis installed, and `debian/control` build dependencies |
| `make check` | `verify` | as `verify` |
| `make ci` | `verify`, `corrections-base` (with `BASE`), `test` and `test-native` | all of the above |

`make test` is a debug build, so assertions and cast checks are on in the
tests. On a developer host, `FLATPAK_BUILDER` is the `org.flatpak.Builder`
Flatpak; CI's container has `flatpak-builder` itself. Install the tools once:

```bash
flatpak remote-add --user --if-not-exists flathub https://dl.flathub.org/repo/flathub.flatpakrepo
flatpak install --user flathub org.gnome.Sdk//51 org.flatpak.Builder
```

### CI

- `.github/workflows/ci.yml` runs the parts of `make ci` as 3 jobs (core
  ADR-0073): `verify` runs `make verify` and `make corrections-base` on
  Ubuntu with Node from `mise.lock`; `test` runs `make test` in the
  `ghcr.io/flathub-infra/flatpak-github-actions:gnome-51` container, which
  has the GNOME 51 SDK and flatpak-builder; `test-native` runs
  `make test-native` in Debian Forky. The SDK does not include dconf, so
  only the Debian job runs the native tests.
- `.github/workflows/flatpak.yml` builds the manifest with its tests on every
  push and pull request, as the release builds it, and keeps the bundle
  `igloo-flatpak` as an artifact. To try a pull request, unzip that artifact
  and run `flatpak install --user igloo.flatpak`. On a computer that still
  has `io.github.frostyard.Igloo`, the bundle's first run creates
  `~/.var/app/org.frostyard.Igloo`, and the later rebase then leaves the old
  settings in `~/.var/app/io.github.frostyard.Igloo`: back up both folders
  first, and test on a computer without the old ID where you can. The build
  job mounts a named volume at `/var/lib/flatpak`, so that flatpak-builder's
  update of the image's runtime and SDK renames directories on the host's file
  system and not on the image's overlayfs, where the rename can fail with
  "Invalid cross-device link".

### Release

#### Debian Forky

The maintainer runs **Release Debian Forky package** (`deb.yml`) on `main`.
Before the first run, register `frostyard/igloo` in apt-publisher and share
`APT_PUBLISH_TOKEN` with Igloo as described in the [producer runbook](https://github.com/frostyard/apt-publisher/blob/main/docs/runbooks/producers.md#add-a-producer).
For each release, give `debian/changelog` a new version ending in `~deb14`.

The workflow runs `make test-native` in Debian Forky and attests the amd64
`.deb` from that build. It attaches only `frostyard-igloo-terminal` (not debug
symbols) to a GitHub release tagged `deb-<version without ~deb14>`, then
requests `publish-deb` for `forky`. apt-publisher verifies the asset provenance
from `deb.yml` at `refs/heads/main` and routes it to `forky/main`; it does not
notify any downstream repository for this producer. If the dispatch fails
after the release was created, the publisher can take the same release tag
as manual input. A Debian release does not trigger a Flatpak release or
change the Snow image.

#### Flatpak

On a `v*` tag, `flatpak.yml` also exports an OCI image with
`flatpak build-bundle --oci`, pushes it to `ghcr.io/frostyard/igloo` (the
version tag and `sha-<commit>`), attests its digest, and then moves `latest`.
The Frostyard remote lists only digests that this workflow attested on a `v*`
tag, so a push to `main` does not reach users until the next tag. With the
secret `FLATPAK_INDEX_DISPATCH_TOKEN`, the workflow also asks
frostyard/flatpak-index to refresh at once instead of at its next hourly run.

The same tag run also publishes the previous application ID,
`io.github.frostyard.Igloo`, as the image tag `io.github.frostyard.Igloo`:
`flatpak build-commit-from --end-of-life-rebase` copies the new build to the
old ref and marks it end-of-life with a rebase to `org.frostyard.Igloo`, and
`flatpak build-bundle --oci` carries that mark as the image label
`org.flatpak.commit-metadata.ostree.endoflife-rebase`. It is pushed and
attested after `latest` moves to the new ID. An index run that reads
`latest` before the release job and the end-of-life tag after it can still
list the rebase without its target, so frostyard/flatpak-index must refuse
an image whose end-of-life rebase target is not in the same index. The index
must also list that tag for the mark to reach users. `flatpak update` (and GNOME Software) then
replaces an installed `io.github.frostyard.Igloo` with
`org.frostyard.Igloo` and moves `~/.var/app/io.github.frostyard.Igloo` to
the new ID on its first run; Igloo itself then moves the settings and files
that still carry the old ID ([ADR-0003](../adr/0003-rename-the-application-id.md)).

To check a published image:

```bash
gh attestation verify oci://ghcr.io/frostyard/igloo:latest --repo frostyard/igloo \
  --signer-workflow github.com/frostyard/igloo/.github/workflows/flatpak.yml
```

## Build by hand

Build and install for your user (on hosts where home is under `/var/home`,
flatpak-builder needs `--filesystem=home` to see the checkout):

```bash
flatpak run --filesystem=home org.flatpak.Builder --user --install --force-clean build-dir org.frostyard.Igloo.json
flatpak run org.frostyard.Igloo
```

A single-file bundle for another computer:

```bash
flatpak run --filesystem=home org.flatpak.Builder --repo=repo --force-clean build-dir org.frostyard.Igloo.json
flatpak build-bundle repo igloo.flatpak org.frostyard.Igloo
```

Develop inside the build environment (what `make test` does):

```bash
flatpak run --filesystem=home org.flatpak.Builder --user --force-clean --stop-at=ptyxis build-dir org.frostyard.Igloo.json
flatpak build --filesystem=home build-dir sh -c 'meson setup _build --prefix=/app && ninja -C _build && meson test -C _build'
```

The meson option `generic` names the application. It defaults to `igloo`,
which also sets the application and GSettings IDs to
`org.frostyard.Igloo`; `ptyxis`, `terminal` and `builder` build
upstream's names.

Build and test the native package in a Debian Forky environment with the
repository's build dependencies and without Ptyxis installed. The migration
test checks that importing works without the old GSettings schema:

```bash
apt-get update
apt-get install -y --no-install-recommends build-essential
apt-get build-dep -y --no-install-recommends .
make test-native
```

Run the APT commands as root. The resulting `.deb` and related files are
written to the checkout's parent directory. If the Flatpak tools and Debian
build dependencies are not on one machine, run the `make ci` prerequisites
in their respective environments as CI does.

## Operational notes

- flatpak-builder keeps built dependencies in `.flatpak-builder/`; they
  rebuild only when the manifest changes. `build-dir/`, `_build/`, `repo/`
  and bundles are in `.gitignore`.
- `org.gnome.Ptyxis.Devel.json` and `.gitlab-ci.yml` are upstream's nightly
  build for GNOME's GitLab; nothing here runs them.

## References

- Rationale: [ADR-0002](../adr/0002-adopt-the-repository-baseline.md),
  [ADR-0001](../adr/0001-follow-ptyxis-upstream.md),
  [ADR-0003](../adr/0003-rename-the-application-id.md)
- Related: [nsl integration](nsl-integration.md)
