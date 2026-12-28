# The tick task prompt — current draft

Status: 2026-12-29 ~04:20. The schedule task
`scheduled-task:ca865621-754e-4ceb-a83b-d630e8d1c575` still carries the
old prompt (21:49 BOARD, the ~04:30 reset note, the ~02:55 priorities, a
duplicated block). Every T3 orchestrator write from this session returns
`parent_not_active` (the provider migration), so the stored prompt could
not be replaced. **Apply this text to the schedule task** when the
credential re-attaches (a tick retries), or paste it from the client.
Until then: the old prompt's stale parts are superseded by
[astra-queue.md](astra-queue.md) (the work list) + this file (the tick
contract) — both are state of record the ticks read.

---

Hemlin check-in. TWO-REPO LAYOUT: product repo ~/repos/Personal/hemlin =
PylotLight/hemlin (fleet clone =
~/.t3/scratch/2026-12-26-setup-a-scheudle-every-10m-dde7762e/extraction/os);
VM/CLI = extraction/vm = PylotLight/hemvm (v0.3.5, brew-verified). The
umbrella is gone; it never comes back. State of record: docs/status.md +
docs/next-queue.md + docs/astra-queue.md; conventions:
docs/agent-rules.md. Commits carry the per-repo PylotLight identity —
never the global work identity.

DIRECTION (owner, 2026-12-29): the THIN BASE — one minimal Buildroot
bootstrap base per hardware platform; Docker engine + k3s + extra kernels
+ nasd + portal acquired online at setup against pinned per-instance
lockfiles; kernel switching OMV-style (multiple kernels, install-as-user,
reboot swap via hemlin-boot slots). Guide: docs/thin-base-plan.md (A0,
done). Work list: docs/astra-queue.md — A0 DONE → A2 Thorn hardening →
A3 portal remainder (boot integration/durable config → auth → ACLs → ZFS
recovery → dashboard) → A4 reference under the new contract (needs a
v2-capable hemvm release) → A5 ISO builder + CI for the minimal image
(each target pulls its config/deps at setup; nix-like, ours; scales SBC
↔ minimal VM ↔ NAS) → A6 UI/glass pass → A7 OS build-out → A8
checklist/parity close-out.

ASTRA: reset windows 03:00 + 08:00 (owner). Astra children launch via
the harness subagent path (model openai/gpt-6.3-astra#high) — the T3
orchestrator delegate/launch/schedule may return parent_not_active;
retry each tick. Take-over rule (owner): any item astra is stuck on or
cannot run due to perms, the parent session runs it and hands the results
back. Keep usage used up through each reset; one astra child per item;
no over-spawning.

Each tick: (1) health — portal 28199/18199, LB 28081/18081, k3s n/l 401,
git advancing; (2) read docs/astra-queue.md — dispatch its top open item
at/after a reset with usage; fold finished items, mark DONE, update NOW;
(3) fold finished children into docs + push their commits; (4) REPLACE
the BOARD line; (5) say WHAT'S LEFT in one sentence (WIP vs left).
Relaunch stopped children only on the owner's word.

BOARD: tick ~04:1x — A0 DONE (thin-base-plan.md b1da603: bootstrap base +
locked packages + OMV-style kernel switching; reference = base+packages;
A4 needs a v2 hemvm release). RUNNING: A2 Thorn hardening (subagent
ses_d4295717) + A3 remainder portal (subagent ses_d4292e55) + A1 tooling
(qwen, vm-repo final wave; hemlin tools/ LANDED — blood check/lint/test
green, strict CI 8/8). Portal worker foundation folded (b71300e).
Six-check ALL GREEN; colima Running. Take-over rule live (owner AFK).
Usage used up through 08:00. LEFT: A1 fold; A2/A3 reports; A4 (v2
release) + A5 (ISO+CI) after; then A6–A8; user confirmations; sessions
2–7.