import { expect, test } from "bun:test";
import { readFileSync } from "node:fs";
import { runInNewContext } from "node:vm";

test("generated Blood portal loads the referenced WASM and runs its island self-test", async () => {
  const page = readFileSync(new URL("../web/portal/index.html", import.meta.url), "utf8");
  const path = page.match(/src="(\/portal\/assets\/live\.[a-f0-9]+\.wasm)"/)[1];
  const wasm = readFileSync(new URL("../web" + path, import.meta.url));
  const { instance } = await WebAssembly.instantiate(wasm, {});
  expect(instance.exports.bw_root(0)).toBe(0x42574f50);
});

// Exercise the actual Blood island ABI with synthetic HTTP replies.
async function bloodScreen(screen, responses) {
  const page = readFileSync(new URL("../web/portal/index.html", import.meta.url), "utf8");
  const path = page.match(/src="(\/portal\/assets\/live\.[a-f0-9]+\.wasm)"/)[1];
  const { instance: { exports: x } } = await WebAssembly.instantiate(
    readFileSync(new URL("../web" + path, import.meta.url)), {});
  const cap = 262144;
  const input = x.blood_alloc(4096, 16);
  const out = x.blood_alloc(cap, 16);
  function put(value) {
    const bytes = new TextEncoder().encode(value);
    new Uint8Array(x.memory.buffer, input, 4096).set(bytes);
    return bytes.length;
  }
  const handle = x.bw_open(input, put(screen));
  x.bw_mount(handle, out, cap);
  for (const [id, body] of responses)
    x.bw_notify(handle, 3, id, input, put("200\n" + JSON.stringify(body)), out, cap);
  const size = x.bw_mount(handle, out, cap);
  const frame = new TextDecoder().decode(new Uint8Array(x.memory.buffer, out, size));
  x.bw_close(handle);
  return frame;
}

test("Blood NAS enrollment and share controls follow host policy", async () => {
  const system = [1, { role: "nas-full", writes_allowed: true, local_setup: true }];
  const users = await bloodScreen("users", [system, [3, {users: []}]]);
  expect(users).toContain("Enroll admin");
  expect(users).not.toContain("Create local user");
  expect(await bloodScreen("disks", [system, [2, {disks: []}]])).toContain("Enroll state volume");
  const disks = [2, {disks: [{name:"state", mounted:true, used_percent:92, available_bytes:1024, share_count:1}]}];
  const volume = await bloodScreen("disks", [system, disks]);
  expect(volume).toContain("92% used");
  expect(volume).not.toContain("remove");
  const shares = await bloodScreen("shares", [system, disks, [4, {shares:[
    {name:"data", disk:"state", smb_read_only:true, ready:true, smb_status:"local only"}
  ]}]]);
  expect(shares).toContain("SMB: read only");
  expect(shares).toContain("local only");
  expect(shares).toContain("Create share");
  expect(shares).toContain("SMB access");
  const dashboard = await bloodScreen("overview", [
    [1, {...system[1], cpu_percent:37, cores:4, arch:"aarch64"}], disks,
    [3, {users:[]}], [4, {shares:[]}], [5, {name:"hemlin"}]
  ]);
  expect(dashboard).toContain("37%");
  expect(dashboard).toContain("4 logical CPUs");
  expect(dashboard).toContain("92% used");
  const restricted = await bloodScreen("disks", [
    [1, {role:"sbc-minimal", writes_allowed:false}],
    [2, {disks:[{name:"data", mounted:true}]}]
  ]);
  expect(restricted).not.toContain("remove");
  expect(restricted).not.toContain("Create file-backed disk");
  const failed = await bloodScreen("users", [system, [3, {users:[]}], [10, {state:"error"}]]);
  expect(failed).toContain("Change could not be confirmed");
});

const html = readFileSync(new URL("../web/index.html", import.meta.url), "utf8");
const script = html.match(/<script>([\s\S]*?)<\/script>/)[1];

// Run the served script with a small DOM and controllable API responses.
async function portal() {
  const elements = {};
  for (const [, id] of html.matchAll(/\bid="([^"]+)"/g)) {
    elements[id] = {
      value: "", options: [],
      addEventListener(event, handler) { this[event] = handler; },
      set textContent(text) { this.innerHTML = text; },
      get textContent() { return this.innerHTML; },
    };
  }
  const data = {
    health: { name: "nas", version: "1" },
    inventory: { devices: [{ name: "sda" }] },
    system: { host: "nas", load: [1] },
    jobs: { jobs: [{ id: 1, verb: "uptime" }] },
    users: { users: [{ name: "alice", exists: false }] },
    disks: { disks: [{ name: "data", mounted: false }],
      candidates: [{ name: "sda" }], candidates_error: "partial" },
    shares: { shares: [{ name: "photos" }] },
    onboarding: { complete: true, steps: [] },
  };
  const writes = [], prompts = [];
  const window = {
    addEventListener() {},
    confirm(message) { prompts.push(message); return window.accept; },
  };
  const context = {
    window, location: { hash: "#/overview" }, setInterval() {}, AbortSignal,
    document: { getElementById: id => elements[id], querySelectorAll: () => [] },
    async fetch(url, options) {
      if (options.method) {
        writes.push([options.method, url]);
        return Response.json({ id: 1 });
      }
      const body = await data[url.slice(5)];
      if (!body) throw new Error("offline");
      return Response.json(body);
    },
  };
  const api = runInNewContext(script + "\n({ tick, userRemove, diskRemove, shareRemove })", context);
  await api.tick();
  return { ...api, data, elements, writes, prompts, window };
}

for (const [kind, consequence] of [["user", "home directory"], ["disk", "all data"], ["share", "NFS export"]]) {
  test(kind + " removal requires confirmation of target and consequence", async () => {
    const p = await portal();
    const remove = p[kind + "Remove"];
    await remove("a b");
    expect(p.prompts[0]).toContain("a b");
    expect(p.prompts[0]).toContain(consequence);
    expect(p.writes).toEqual([]);
    p.window.accept = true;
    await remove("a b");
    expect(p.writes).toEqual([["DELETE", "/api/" + kind + "s/a%20b"]]);
  });
}

test("lost responses clear rows, dependent controls and health until recovery", async () => {
  const { data, elements: el, tick, writes } = await portal();
  const saved = { ...data };
  expect(el.sharedisk.innerHTML).toContain("data");
  expect(el.health.textContent).toContain("ok");
  for (const key of Object.keys(data)) data[key] = null;
  await tick();
  expect(el.health.textContent).toBe("unreachable");
  for (const id of ["system", "disks", "manageddisks", "candidates", "jobs", "userlist", "sharelist", "onboard"])
    expect(el[id].innerHTML).toContain("unavailable");
  expect(el.candnote.textContent).toBe("");
  expect(el.canderr.hidden).toBe(true);
  expect(el.sharedisk.innerHTML).toBe("");
  for (const id of ["useradd", "diskadd", "shareadd"]) expect(el[id].disabled).toBe(true);
  el.username.value = "mallory";
  el.username.keydown({ key: "Enter" });
  expect(writes).toEqual([]);
  Object.assign(data, saved);
  await tick();
  expect(el.health.textContent).toContain("ok");
  expect(el.shareadd.disabled).toBe(false);
  expect(el.sharedisk.innerHTML).toContain("data");
});

test("onboarding counts configuration only and requires complete fallback inputs", async () => {
  const { data, elements: el, tick } = await portal();
  expect(el.onboard.innerHTML).toContain("only count saved records");
  data.onboarding.publication = "disabled";
  await tick();
  expect(el.onboard.innerHTML).toContain("Network publication is disabled");
  data.onboarding.publication = "ready";
  await tick();
  expect(el.onboard.innerHTML).toContain("Verify access from a client");
  data.onboarding = null;
  await tick();
  expect(el.onboard.innerHTML).toContain("only count saved records");
  data.disks = null;
  await tick();
  expect(el.onboard.innerHTML).toContain("unavailable");
  expect(el.userlist.innerHTML).toContain("alice");
  expect(el.shareadd.disabled).toBe(true);
  data.disks = { disks: [] };
  await tick();
  expect(el.onboard.innerHTML).toContain("Next step: disk");
});

test("an older success cannot overwrite a newer failure", async () => {
  const { data, elements: el, tick } = await portal();
  const pending = Promise.withResolvers();
  data.health = pending.promise;
  const earlier = tick();
  data.health = null;
  await tick();
  pending.resolve({ name: "old", version: "1" });
  await earlier;
  expect(el.health.textContent).toBe("unreachable");
});
