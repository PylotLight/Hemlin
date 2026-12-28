# Onboarding a Hemlin host

1. Read `GET /api/onboarding` and inventory. Identify the target host,
   disks by stable ID, users, shares and any existing data.
2. Present one short plan with exact changes, downtime and recovery
   steps. Approval covers only those changes. Stop for a revised plan
   if device identity, data loss risk or scope changes.
3. Supply secrets through private files. Keep credentials out of chat,
   command arguments, logs and the resume record.
4. After each operation record the host ID, approved step, job ID and
   verified outcome in a private local log. On resume compare live state
   with that record. Skip satisfied steps and investigate unknown job
   outcomes before retrying any write.
5. Recheck onboarding and run `bash scripts/vm.sh doctor` from the
   repository root with `jq` installed on the host. Review any unmounted
   disks and unavailable services. Missing exportfs or k3s is optional
   to the command, so check both against the approved plan. Verify shares
   from a client and report any untested access or recovery checks.
