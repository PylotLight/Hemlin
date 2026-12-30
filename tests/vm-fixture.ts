import assert from "node:assert/strict";
import { closeSync, ftruncateSync, mkdtempSync, openSync, readFileSync, realpathSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";

export const sha256 = (input: string | Buffer) => new Bun.CryptoHasher("sha256").update(input).digest("hex");

export async function temporary(action: (dir: string) => Promise<void>) {
  const dir = realpathSync(mkdtempSync(join(tmpdir(), "hemlin-test-")));
  try {
    await action(dir);
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
}

export function sparse(path: string, mib: number) {
  const fd = openSync(path, "wx");
  try { ftruncateSync(fd, mib * 1024 * 1024); } finally { closeSync(fd); }
}

// QEMU escapes commas inside a -drive option by doubling them.
export const drivePath = (path: string) => path.replaceAll(",", ",,");

// Fixed USTAR metadata keeps the Thorn fixture's archive and project pins
// independent of host uid, file timestamps and tar implementation.
export function archive(dest: string, files: Record<string, string>, executables: string[] = []) {
  const chunks: Buffer[] = [];
  let size = 0;
  for (const name of Object.keys(files).sort()) {
    assert(Buffer.byteLength(name) <= 100 && !name.startsWith("/") && !name.split("/").includes(".."), name);
    const data = readFileSync(files[name]);
    const header = Buffer.alloc(512);
    const octal = (value: number, width: number) => value.toString(8).padStart(width, "0");
    header.write(name);
    header.write(octal(executables.includes(name) ? 0o755 : 0o644, 7), 100);
    for (const offset of [108, 116]) header.write("0000000", offset);
    header.write(octal(data.length, 11), 124);
    header.write("00000000000", 136);
    header.fill(0x20, 148, 156); // Checksum field is spaces while summing.
    header.write("0", 156); // Regular file.
    header.write("ustar", 257);
    header.write("00", 263);
    header.write(octal(header.reduce((sum, byte) => sum + byte, 0), 6) + "\0 ", 148);
    const pad = (512 - data.length % 512) % 512;
    chunks.push(header, data, Buffer.alloc(pad));
    size += 512 + data.length + pad;
  }
  chunks.push(Buffer.alloc(Math.ceil((size + 1024) / 10240) * 10240 - size));
  writeFileSync(dest, Buffer.concat(chunks), { flag: "wx" });
}

async function within<T>(promise: Promise<T>, ms: number, label: string): Promise<T> {
  let timer: ReturnType<typeof setTimeout>;
  try {
    return await Promise.race([promise, new Promise<never>((_, reject) => {
      timer = setTimeout(() => reject(new Error("Timed out waiting for " + label)), Math.max(0, ms));
    })]);
  } finally {
    clearTimeout(timer!);
  }
}

export type Console = {
  readonly log: string;
  send(line: string): Promise<void>;
  expect(pattern: RegExp, seconds?: number, from?: number): Promise<RegExpExecArray>;
  finish(seconds: number): Promise<void>;
};

// One combined stream preserves guest/launcher ordering. Consume matches
// without discarding the next marker when both arrive in one read.
export async function session(args: string[], action: (vm: Console) => Promise<void>) {
  const proc = Bun.spawn(["sh", "-c", 'exec "$@" 2>&1', "guest", ...args],
    { stdin: "pipe", stdout: "pipe", stderr: "inherit" });
  const reader = proc.stdout.getReader();
  const decoder = new TextDecoder();
  let log = "", cursor = 0;
  async function read(deadline: number, label: string) {
    if (performance.now() >= deadline) throw new Error("Timed out waiting for " + label);
    const { done, value } = await within(reader.read(), deadline - performance.now(), label);
    if (!done) log += decoder.decode(value, { stream: true }).replaceAll("\r", "");
    return !done;
  }
  try {
    await action({
      get log() { return log; },
      async send(line) {
        proc.stdin.write(line + "\n");
        await proc.stdin.flush();
      },
      async expect(pattern, seconds = 120, from = cursor) {
        const deadline = performance.now() + seconds * 1000;
        do {
          const match = pattern.exec(log.slice(from));
          if (match) {
            cursor = from + match.index + match[0].length;
            return match;
          }
        } while (await read(deadline, String(pattern)));
        throw new Error("EOF waiting for " + pattern);
      },
      async finish(seconds) {
        const deadline = performance.now() + seconds * 1000;
        while (await read(deadline, "console EOF")) {}
        assert.equal(await within(proc.exited, deadline - performance.now(), "shutdown"), 0);
      },
    });
  } catch (error) {
    console.error(log.slice(-3000));
    throw error;
  } finally {
    if (proc.exitCode === null) proc.kill("SIGKILL");
    await proc.exited;
  }
}
