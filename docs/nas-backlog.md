# Hemlin NAS delivery tracker

The user requested the privileged backend first, followed by the critical
and high-priority work in order. Check off a row only when the complete
workflow is verified. Record partial support and deployment gaps separately.

## Foundation

- [ ] Separate privileged management from the HTTP daemon. Enforce authorization, policy, validated operations, persistent state and recovery.

## Critical

1. [ ] Physical disks — stable identifiers, hotplug, initialization, wiping and partitioning.
2. [ ] Filesystems — creation, repair, resize, persistent mounts and importing existing volumes.
3. [ ] ZFS pools — creation, mirrors, RAIDZ, replacement, expansion, import and export.
4. [ ] Recovery — snapshot browsing, rollback, cloning, retention and replication.
5. [ ] SMB — global configuration, workgroup, protocols, recycle bin, guest access and Time Machine.
6. [ ] Shared folders — existing directories, ownership, recursion and POSIX ACL editing.
7. [ ] Accounts — edit, disable, reset passwords, manage SSH keys and quotas.
8. [ ] Portal authentication — sign-in, sessions, multiple administrators, roles and MFA.
9. [ ] Configuration — backup, restore and boot reconciliation.

## High priority

1. [ ] SMART — scheduled tests, test history, attributes and failure warnings.
2. [ ] Network — VLANs, bonding, bridges, MTU, IPv6 and rollback after connectivity loss.
3. [ ] NFS — export editor, allowed clients, root squash and other export options.
4. [ ] System — reboot, shutdown, hostname, timezone, NTP and power policy.
5. [ ] Updates — OS releases, channels, history and rollback.
6. [ ] Notifications — email, webhooks, persistent alerts and thresholds.
7. [ ] Scheduling — tasks, scrubs, snapshots and maintenance.
8. [ ] Monitoring — persistent CPU, RAM, network, disk I/O, temperature and ZFS ARC statistics.
9. [ ] Logs — search system, service, authentication and storage events.
10. [ ] Backups — rsync, remote destinations, incremental backups and restore.
11. [ ] UPS — NUT, battery status and automatic shutdown.
12. [ ] Certificates — HTTPS, certificate management and renewal.

## Later

- Encryption and unlocking, SSD caching and tiering, spindown, acoustics, fan and thermal policy.
- iSCSI, AD and LDAP, antivirus, file manager, applications, containers, HemVM lifecycle, extensions, remote access and VPNs.

## Dashboard

- Draggable widgets, live network rates, disk throughput and IOPS, drive temperatures and health, ZFS topology, allocation breakdown.
- SMB sessions and transfers, service resource use, events, hardware, fans and selectable history windows.

See [NAS bring-up](nas.md) for the existing feature set, dependencies and hardware gates.
