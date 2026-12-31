# Pinned upstream dependencies

The [vcpkg configuration](../vcpkg-configuration.json) selects the ports in this directory for the embedded build and the [Docker reference](../../reference/Dockerfile). The [reference manifest](../../reference/scenarios/e1_d_reference.json) records resolved commits and patch hashes.

| Port | Source pin | Usage |
| --- | --- | --- |
| [rcssserver](rcssserver/portfile.cmake) | [rcssserver-19.0.0](https://github.com/rcsoccersim/rcssserver/tree/ce870013f2c6b31b9e93774abb2822c2f346c287) | Standalone reference server and optional library link test |
| [librcsc](librcsc/portfile.cmake) | [a29e97a4](https://github.com/helios-base/librcsc/tree/a29e97a4c6cc18f231deed0d3465eab9421113e8) | Client library, geometry, formations and `rcgvalidator` |
| [helios-base](helios-base/portfile.cmake) | [6fcfbf5b](https://github.com/helios-base/helios-base/tree/6fcfbf5b296d3af8bec2b5bcfe1b8d72f484cf37) | Reference player and coach executables and the shared formation files |

## Change a port

1. Check out the pinned source in a disposable working tree. For an upgrade, select the new revision, record the resolved commit and verify the release archive. Update the package version, `REF` and archive `SHA512` as applicable. The server tag is derived from its version.
2. Apply the existing patches in `portfile.cmake` order with `git apply`. Check that each change still makes sense against the selected source. Commit this patched state locally as a baseline.
3. Make the intended upstream edits. Include new files with `git add -N` and export `git diff --binary` to the next unused numbered file under `<port>/patches/`. Preserve the patches used by frozen profiles.
4. Register the patch in `PATCHES` and bump `port-version` in the port’s `vcpkg.json` for a change to the same upstream version. Update the [patch ledger](../../docs/PATCH_LEDGER.md) with the source revision, behavior impact and review status. Check that the Docker metadata classifies the patch correctly.
5. Build the affected targets and run the [engine tests](../README.md#testing). Use the [reference update procedure](../../reference/README.md#update-upstream-versions) to record changed inputs and verify a new profile.

To check the standalone upstream libraries from `battlefield/`, run the optional link test.

```sh
cmake --preset legacy-ports-check
cmake --build --preset legacy-ports-check --target verify_ports_link
./build-legacy-ports/verify_ports_link
```

The embedded copies in [src/agent/](../src/agent/) have a separate history. Updating a port leaves those copies unchanged. Review upstream differences against their existing isolation and typed protocol adaptations.
