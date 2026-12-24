# Stage 0: Linux build -> boot -> test loop

Implemented on blobfish/geoduck-tools on 2026-12-23. RAM boots only; no
`saveenv`, flash writes, GPIO changes or PTZ commands.

## Board facts added or changed

Retrospective index into the authoritative
[board-facts ledger](tv-ip862ic-board-wiring.md):
sensor address/ID reachability; Ethernet/TFTP operation; MCP200 probe and
`/dev/video0`; SD recovery checks. These do not establish encoding or live
audio operation. Sensor reachability alone did not identify its clock source;
that conclusion was corrected by the later Stage 2 discriminator.

## Command

From the laptop clone:

```sh
python3 tv-ip862ic/tools/bbt.py
# If this login predates adding ryan to dialout:
sg dialout -c 'python3 tv-ip862ic/tools/bbt.py'
```

`--no-build` reuses current-HEAD artifacts after checking SHA256.
`--test script.sh` runs a replacement test; it must obey the same hardware
safety rules. Default `bbt-smoke.sh` checks `uname -a`, loads `gm-mcp200`,
requires `/dev/video0`, and (since Stage 2) requires the TV-IP862IC board
model and the bound OV9710 driver's verified ID `0x97 0x11` at bus 0,
address `0x30`. It does not force I2C access against a bound/suspended
sensor. Builds use W=1 and a scratch TMPDIR for compiler helpers.
Default per-test timeout is 120 seconds. See [Stage 2](stage-2-sensor.md)
for the corrected independent 24 MHz clock and mode/GPIO validation.

See `bbt.py --help` and PLAN "Lab host" for CLI/env overrides. No stock web
credentials are needed; stock recovery is confirmed by serial, ping and
unauthenticated HTTP 200 on `/`.

## Implementation

- Both clones must have the same committed HEAD. `bbt-build.sh` runs only on
  geoduck-tools, from its existing kernel config, and uses `flock` to serialize
  builds. It leaves the pre-existing untracked kernel artifacts alone.
- New build/module staging directories live under
  `/mnt/scratch/geoduck-tmp/bbt-build.*`, not the container's RAM-backed `/tmp`.
  Their paths appear in the build manifest; retain them for diagnosis or
  explicitly clean up individual completed builds later.
- Images/modules have HEAD-qualified filenames in `/srv/tftp`, with
  `bbt-manifest.json` and `bbt-SHA256SUMS`. Kernel legacy-image CRC verification
  occurs during `boot_net`; module and test downloads are also SHA256-checked
  on the camera. The existing initramfs is recorded in the checksum manifest.
- Initial stock (38400), OpenIPC shell/login (115200), or OpenIPC U-Boot
  (115200) is detected. Reboots catch `Hit Ctrl-C`; only RAM environment
  overrides are made before `run boot_net`.
- First-login password is generated into the private configurable password
  file, mode 0600. Authentication exchanges are excluded from console logs.
  Serial and SSH shell helpers share that path.
- Module version suffixes are retained. The host-generated indexes and modules
  are unpacked under `/lib/modules/$(uname -r)`, not the rootfs's old 7.3.9 path.
- A test failure/timeout still attempts dmesg collection and stock recovery.
  Before a shell reboot, check `openipc/BOOT` and unmount the SD partition.
  An unmounted card is inspected read-only. Recovery after an SD check error
  uses explicit `boot_vendor` and still reports failure; it never deletes the
  flag or hides the error.
- Logs/manifests/results go into private `~/camlogs/bbt-*/` directories.
  Raw boot logs include board identifiers and must not be committed.
  Only a successful test plus confirmed stock recovery writes a PASS result.

## Hardware results and surprises

First successful complete cycle: kernel `7.3.9-g7cde38a8e2a9`, MCP200 created
`/dev/video0`, OV9710 returned `0x97 0x11`, stock returned without intervention,
and ping + HTTP 200 passed. Total including incremental build: **237.4 s**
(about four minutes). Raw evidence stays in the private lab logs.

The final repeatability check is two consecutive invocations of the command
above after committing/pulling the tools and this note; each invocation must
finish with PASS and a healthy stock camera.

Corrections/additions to the original plan:

- Stock has no `stty`; don't rely on disabling its echo.
- Eight-byte serial bursts can overrun the stock UART. Pace every byte at
  3 ms, as the working Linux TFTP smoke test did, and use short SD commands.
- OpenIPC has no `depmod`. Use the host's `modules_install` dependency indexes;
  I2C chardev is built in, so no `modprobe i2c-dev` is required.
- Adding a user to `dialout` does not update an already-running VS Code
  process's groups. A fresh login or `sg dialout` fixes access.

Host-only regression checks:

```sh
PYTHONDONTWRITEBYTECODE=1 python3 -m unittest discover \
    -s tv-ip862ic/tools -p test_bbt.py -v
sh -n tv-ip862ic/tools/bbt-build.sh tv-ip862ic/tools/bbt-smoke.sh
```

QEMU/ISP modeling evaluation and general conversion of the historical Windows
loader tools were not part of the original build/boot/test task.

## QEMU decision corrected by Stage 2 (2026-12-23)

Stage 1's `d59fea7` clone was outdated. A separate clean clone at qemu-bench
`b50d2a638d01` builds successfully and includes `gm-isp210` and
`sensor=ov9710`. **measured**, emulation only: our current branch kernel
boots and reads sensor ID `0x97 0x11`; a private stock flash copy runs with
`-global gm-sys8126.chip-id=0x81262200` and an advancing ISP frame counter.
Upstream's GM8126 regression script finishes with zero failures.

Use current QEMU for probe, I2C, interrupts, statistics, exposure and
capture-flow testing. **vendor code**, open-source model inspection: it
does not enforce the CAP `+0x3c` path source selector or implement the
ISP's image-processing-register effects. Routing and real image/DMA/sync
acceptance still use the RAM-only hardware loop. See
[Stage 1 architecture, section 5](stage-1-architecture.md#5-qemu-result-and-stage-0-decision)
for exact versions, reproduction, measurements and historical trace scope.
