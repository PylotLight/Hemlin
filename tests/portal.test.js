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
