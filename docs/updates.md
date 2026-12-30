# Hemlin OS boot environments

Downgrade is a Hemlin feature. Following the [TrueNAS boot environment
review](nas-os-research.md), keep the confirmed kernel and root filesystem
together until a candidate passes its health check. Staging another
release overwrites the inactive environment, including any previous
rollback target. Show that consequence before asking for approval.

## ARM64 QEMU drill

Use a private directory on a local filesystem and trusted build inputs.
Run from the repository root with Blood 0.0.28 installed.

```sh
blood run tools -- build boot
bin/hemlin-boot slots bin/slots stage --images bin/nas-full
bin/hemlin-boot slots bin/slots boot
bin/hemlin-boot slots bin/slots status
```

Repeat stage and boot with the next build. To return to the previous
environment, run `rollback` then `boot` against the same directory.
Each boot invocation runs one disposable QEMU qualification. The host
records the attempt before launch. After two unsuccessful attempts the
next invocation discards the candidate and boots the confirmed slot.
First installation has no fallback and requires restaging after exhaustion.
SHA-256 readback detects corruption. Source authentication remains the
responsibility of the build pipeline.

`(cd boot && BLOOD_NO_VERDICT_CACHE=1 blood test hemlin.boot --tag slots)`
uses the same build in both slots.
Production gates still include firmware boot counting, watchdog reset,
signed release verification and a downgrade across distinct versions
with persistent data. Block irreversible schema migrations while the
previous release remains a rollback target.

## Release notice

Publish the maintenance train, current and proposed versions, affected
hardware, expected downtime, rollback target and state compatibility.
General releases require the boot matrix and cross-version downgrade
drill. Mission Critical releases additionally require board soak and
power interruption evidence. Show failed and untested checks explicitly.
Ask for approval before staging and show the confirmed version after boot.
