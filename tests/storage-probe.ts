import { join } from "node:path";
import { drivePath, sparse } from "./vm-fixture";

export function storageArgs(work: string) {
  const args: string[] = [];
  // Leave ide.0 for the optical boot medium on Q35's AHCI controller.
  for (const [name, mib, device] of [["sata", 37, "ide-hd,bus=ide.1"], ["nvme", 53, "nvme"]] as const) {
    const path = join(work, name + ".raw");
    sparse(path, mib);
    args.push("-drive", `if=none,id=${name},file=${drivePath(path)},format=raw`,
      "-device", `${device},drive=${name},serial=hemlin-${name}`);
  }
  return args;
}

export function checkStorage(log: string) {
  const reports = new Set(log.split(/\r?\n/).filter(line => line.startsWith("disk ")));
  const missing = ["disk sda sectors=75776 ro=0", "disk nvme0n1 sectors=108544 ro=0"]
    .filter(line => !reports.has(line));
  if (missing.length) throw new Error("Missing Q35 storage reports: " + missing.join(", "));
  console.log([...reports].sort().join("\n"));
}
