# Overlay Ports (`rcssserver`, `librcsc`, `helios-base`)

These vcpkg overlay ports pin the RoboCup 2027 Soccer Simulation 2D software stack and track all local modifications as patch files under `ports/<port>/patches/`.

## Pinned Upstream Versions

| Port | Upstream Repo | Ref / Commit | Version |
| :--- | :--- | :--- | :--- |
| `rcssserver` | `rcsoccersim/rcssserver` | `rcssserver-19.0.0` (`ce870013f2`) | `19.0.0` |
| `librcsc` | `helios-base/librcsc` | `a29e97a4c6cc18f231deed0d3465eab9421113e8` | `20261229.01` |
| `helios-base` | `helios-base/helios-base` | `6fcfbf5b296d3af8bec2b5bcfe1b8d72f484cf37` | `2026-12-29` |

## Maintaining Changes as Port Patches

1. Check out or extract the pinned upstream source in a temporary directory and initialize a Git repo:
   ```bash
   git init && git add -A && git commit -m "upstream"
   ```
2. Apply existing patches in order:
   ```bash
   for p in /workspaces/LisanAlGaib/ports/<port>/patches/*.patch; do
     git apply "$p"
   done
   git add -A && git commit -m "existing patches"
   ```
3. Make your changes and export them as a new numbered patch:
   ```bash
   git add -N <any-new-files>
   git diff > /workspaces/LisanAlGaib/ports/<port>/patches/0002-describe-change.patch
   ```
4. Add the patch to the `PATCHES` list in `ports/<port>/portfile.cmake` and bump `"port-version"` in `ports/<port>/vcpkg.json` so vcpkg invalidates its binary cache and rebuilds the port.
5. Re-configure and rebuild:
   ```bash
   cmake --preset default && cmake --build --preset default
   ```
