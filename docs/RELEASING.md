# Releasing Revolver

This page tells how a version goes from this folder to the [OpenMPC catalog](https://open-mpc.github.io/) and its
Plugin Manager. The rules come from [open-mpc/mpc-vst-plugins](https://github.com/open-mpc/mpc-vst-plugins)
(`docs/CATALOG.md`, `docs/CATALOG_SPEC.md`, `docs/RELEASING.md`, `docs/POLICY.md` and the pull-request template).
If this page does not agree with them, their rules apply.

| | |
|---|---|
| Catalog id | `revolver` (never changes) |
| Repo | [GreasyCratez/Revolver](https://github.com/GreasyCratez/Revolver) |
| Catalog entry | [catalog/revolver.json](../catalog/revolver.json), the file that goes into `catalog/plugins/` upstream |
| Tag | `v<version>`, for example `v0.6.0` |
| Licence | MIT ([LICENSE](../LICENSE)); `release.py` copies it into every zip |

## Never change

Never change the plugin `uid` (`Rvlv`), the `.so` name (`revolver`), the catalog id, or the order of the parameters.
Add new parameters at the end only (`tools/spec.py` says this too). Versions are `X.Y.Z`: Z for fixes, Y for new
parameters or pages, X only if parameter indices change.

## Steps

1. **Version.** Set `version` in `plugin.json`. Add a line to the changes in the README.
2. **Build and test.** Run `python tools/build_all.py`. It must end with host_sim `Result: PASS` and `0 errors`.
   On Linux or WSL, `tools/check_linux.sh` must end with `all Linux checks passed`.
3. **On the MPC (for Verified).** Install the built folder and try it. Then add a line to [tested.json](../tested.json):
   `{ "version": "0.6.0", "device": "MPC Key 61", "firmware": "3.10.1.12", "date": "YYYY-MM-DD" }`.
   `version` must be the release that you publish. A test on a 64-bit MPC needs `(Gen2)` in `device`.
   Without a device test, the plugin lists as Listed (no badge), not Verified. Never record a test that did not occur.
4. **Screenshot.** `docs/screenshots/revolver.png` is 1280 x 640: the OSC > ANALOG render from
   `docs/skin-preview/` (1280 x 628), centred, with its top and bottom edge rows extended by 6 px. Make it again after
   a skin change. No manufacturer names or logos. Pin the `screenshot` URL in `catalog/revolver.json` to the new tag.
5. **Release files.** Run `python tools/release.py`. It checks the catalog entry, then makes `release/revolver/`:
   `Revolver-<v>-mpc-armv7.zip` (32-bit MPCs), `Revolver-<v>-mpc-aarch64.zip` (64-bit MPCs),
   `Revolver-<v>-mpc-sdk.zip` (one folder to copy by hand), `SHA256SUMS.txt`, `catalog_check.txt` (must say `OK`
   two times) and `catalog-pr.md` (the pull-request text). It uses open-mpc's own tools at `OPENMPC_COMMIT`. Move
   that pin to open-mpc's current `main` before each release.
6. **Commit, tag, push.** Commit. Then run `git tag v<version>` and push the branch and the tag.
7. **GitHub release.** Make a release from the tag (not a draft; not a prerelease unless it is a beta). Attach the
   three zips **before** you open the catalog pull request. If you do not, the catalog's CI finds nothing.
8. **Catalog pull request.** In your fork of `open-mpc/mpc-vst-plugins`, make a topic branch (not `main`). Copy
   `catalog/revolver.json` to `catalog/plugins/revolver.json`. Open the pull request with `catalog-pr.md` as its
   text. One entry for each pull request, and nothing outside `catalog/plugins/`. Tick the template's boxes only
   where they are true.

## The user's own files (`EXTRA` in tools/release.py)

Revolver ships no ROM data. The VS-style waves 1-95 come from VS firmware EPROM images that the user owns. Program
dumps (`.syx`) of the original instrument give programs and user waves. Both are optional: without them, Revolver
plays its own waves. `tools/release.py` gives two options for `revolver` to open-mpc's `release.py` (through
`sdk_release.py`):

* `--user-data ROM`: Revolver looks for the user's files in `ROM/` inside the plugin folder (and on the drive). The
  Plugin Manager's installer keeps that folder when it upgrades or removes the plugin (manifest `user_data`).
* `--user-files tools/user_files.json`: this file tells what a good file looks like (a `.zip`, a 32 KB EPROM half,
  a 64 KB image, a `.syx` that starts with `F0 01`). The desktop Plugin Manager uses it to check the user's files and
  to upload them into `ROM/`. The folder's label says "(optional)", so the catalog card does not say that the plugin
  needs a ROM.

These options cannot tell that the import writes **outside the plugin folder**. The catalog summary and the README
must therefore say it. The import writes `ROMs/Revolver/` on the same drive (`waves.dat`, `programs.dat`, so a plugin
update keeps them). Revolver writes every program as an MPC preset in
`MPC Documents/Plugin Presets/Instruments/GreasyCratez - VST - Revolver/`.

Never put these into the repo or a release: a ROM, a `.syx` that someone else made, `waves.dat`, or a render made with
imported waves. `.gitignore` refuses the usual names.

## Catalog rules to remember

* `summary`: 350 characters or fewer, plain ASCII. It describes the plugin (no marketing, no credits). "X-style" is
  correct ("Poly Evolver-style", "VS-style wave"). A manufacturer's name in the plugin name, skin art or screenshot is
  not. The summary must say that Revolver writes outside its folder.
* Claim only the tests that occurred: "tested on" needs a `tested.json` record.
* No ROMs, firmware, samples without rights, Akai stock skin files or Steinberg SDK code in the repo or the zips. No IP
  addresses or serial numbers in the repo.
* Do not set the maintainer-only fields (`tier`, `featured`, `flags_reviewed`, `devices`, `retire`). Never put
  versions or checksums in the entry.
