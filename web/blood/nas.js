// Native browser features for the Blood-rendered NAS panels. Keep all device
// names, command output and error messages in text nodes.
const root = document.querySelector("[data-nas]");
const screen = root.dataset.nas;
const el = (tag, text, cls) => {
  const node = document.createElement(tag);
  if (text != null) node.textContent = text;
  if (cls) node.className = cls;
  return node;
};
const svgEl = (tag, attrs = {}) => {
  const node = document.createElementNS
    ? document.createElementNS("http://www.w3.org/2000/svg", tag)
    : document.createElement(tag);
  for (const [k, v] of Object.entries(attrs)) node.setAttribute(k, String(v));
  return node;
};
const note = text => el("p", text, "policy");
const button = (text, run, cls = "pill sm") => {
  const b = el("button", text, cls);
  b.type = "button";
  b.onclick = run;
  return b;
};
async function api(path, options) {
  const response = await fetch("/api/" + path, {cache:"no-store", ...options});
  const result = await response.json().catch(()=>{throw Error("Invalid host response. Check the connection.");});
  if (!response.ok) throw Object.assign(Error(result.error || "Host request failed"),{status:response.status});
  return result;
}
const report = async name => (await api("nas/" + name)).output;
const bytes = n => {
  if (n == null || !Number.isFinite(+n)) return "—";
  let i = 0;
  while (n >= 1024 && i < 5) { n /= 1024; i++; }
  return Number(n).toFixed(i ? 1 : 0) + " " + ["B","KiB","MiB","GiB","TiB","PiB"][i];
};
function table(labels, rows, limit = 8, badge = null) {
  if (!rows.length) return note("No entries reported.");
  const wrap = el("div", null, "nas-table");
  const t = el("table"), thead = el("thead"), tbody = el("tbody"), tr = el("tr");
  for (const label of labels) {
    const th=el("th",label);
    th.scope="col";
    tr.append(th);
  }
  thead.append(tr);
  t.append(thead, tbody);
  let shown = limit;
  const drawRows = () => {
    tbody.replaceChildren();
    for (const row of rows.slice(0, shown)) {
      const line = el("tr");
      for (const [index,cell] of row.entries()) {
        const td=el("td");
        if (badge && index===row.length-1) td.append(el("span",cell,"chip "+badge(cell)));
        else td.textContent=cell ?? "—";
        line.append(td);
      }
      tbody.append(line);
    }
  };
  drawRows();
  wrap.append(t);
  if (rows.length > limit) {
    const more = button("Show more (" + (rows.length - shown) + ")", () => {
      shown = rows.length;
      drawRows();
      more.remove();
    }, "pill sm ghost show-more");
    wrap.append(more);
  }
  return wrap;
}
async function load(section, render) {
  const slot = el("div", "Loading…", "nas-loading");
  section.append(slot);
  try { slot.replaceChildren(await render()); }
  catch (e) { slot.replaceChildren(note(e.message), button("Retry", () => {slot.remove(); load(section, render);})); }
}
function field(label, values, type = "text") {
  const wrap = el("label", label);
  const input = el(Array.isArray(values) ? "select" : "input", null, "field");
  if (Array.isArray(values)) {
    for (const v of values) input.add(new Option(v || "Any authenticated user", v));
  } else {
    input.type = type;
    input.required = true;
    input.placeholder = values;
    input.autocomplete = type === "password" ? "new-password" : "off";
  }
  wrap.append(input);
  return {wrap,input};
}
let caps, session;
const sessionPost = (path,data={}) => api(path,{method:"POST",mode:"same-origin",redirect:"error",
  headers:{"Content-Type":"application/json","X-Hemlin":"1"},body:JSON.stringify(data)});

function iconSvg(kind, size = 16) {
  const s = svgEl("svg", {width:size,height:size,viewBox:"0 0 24 24",fill:"none",stroke:"currentColor",
    "stroke-width":"1.75","stroke-linecap":"round","stroke-linejoin":"round","aria-hidden":"true"});
  const p = d => svgEl("path", {d});
  if (kind === "user") {
    s.append(svgEl("circle",{cx:"12",cy:"8.2",r:"3.5"}), p("M5 19.4c1.4-3 3.9-4.4 7-4.4s5.6 1.4 7 4.4"));
  } else if (kind === "lock") {
    s.append(svgEl("rect",{x:"5",y:"11",width:"14",height:"9.5",rx:"2"}), p("M8 11V7.8a4 4 0 0 1 8 0V11"));
  } else if (kind === "key") {
    s.append(svgEl("circle",{cx:"8.5",cy:"12",r:"3.5"}), p("M12 12h8M17 12v3M20 12v2"));
  } else if (kind === "eye") {
    s.append(p("M2.5 12s3.5-6 9.5-6 9.5 6 9.5 6-3.5 6-9.5 6-9.5-6-9.5-6z"), svgEl("circle",{cx:"12",cy:"12",r:"2.6"}));
  } else if (kind === "eye-off") {
    s.append(p("M3 3l18 18M10.6 10.6a2.6 2.6 0 0 0 3.7 3.7M9.5 5.2A10 10 0 0 1 12 5c6 0 9.5 7 9.5 7a16 16 0 0 1-3.2 4M6.4 6.4A16 16 0 0 0 2.5 12s3.5 7 9.5 7a9.7 9.7 0 0 0 3.5-.6"));
  } else if (kind === "logo") {
    s.setAttribute("viewBox","0 0 32 34"); s.setAttribute("stroke","none");
    s.append(
      svgEl("path",{d:"M1 24l15-8 15 8-15 8z",fill:"#4c96ba"}),
      svgEl("path",{d:"M1 17l15-8 15 8-15 8z",fill:"#55bebd"}),
      svgEl("path",{d:"M1 10l15-8 15 8-15 8z",fill:"#7ee8da"}),
      svgEl("path",{d:"M10 10l6-3.3 6 3.3-6 3.3z",fill:"#0d1117"})
    );
  }
  return s;
}

// Understated monochrome platter geometry inspired by OMV's hardware backdrop.
function buildLoginBackdrop() {
  const bg = el("div", null, "login-bg");
  bg.setAttribute("aria-hidden", "true");
  const svg = svgEl("svg", {viewBox:"0 0 1600 1000",preserveAspectRatio:"xMidYMid slice",class:"login-platter-svg"});
  svg.append(svgEl("circle",{cx:"1040",cy:"420",r:"500",fill:"rgba(255,255,255,0.02)",stroke:"rgba(255,255,255,0.07)","stroke-width":"1.5"}));
  for (const r of [450,390,330,270,210]) {
    svg.append(svgEl("circle",{cx:"1040",cy:"420",r,fill:"none",stroke:"rgba(255,255,255,0.04)","stroke-width":"1"}));
  }
  svg.append(svgEl("circle",{cx:"1040",cy:"420",r:"138",fill:"rgba(255,255,255,0.025)",stroke:"rgba(255,255,255,0.09)","stroke-width":"1.5"}));
  svg.append(svgEl("circle",{cx:"1040",cy:"420",r:"44",fill:"rgba(0,0,0,0.28)",stroke:"rgba(255,255,255,0.1)","stroke-width":"1.5"}));
  for (let i = 0; i < 6; i++) {
    const a = (i * Math.PI) / 3;
    svg.append(svgEl("circle",{
      cx:(1040 + Math.cos(a) * 86).toFixed(1),
      cy:(420 + Math.sin(a) * 86).toFixed(1),
      r:"10",fill:"rgba(0,0,0,0.24)",stroke:"rgba(255,255,255,0.09)","stroke-width":"1.2"
    }));
  }
  svg.append(svgEl("circle",{cx:"330",cy:"465",r:"122",fill:"rgba(255,255,255,0.02)",stroke:"rgba(255,255,255,0.08)","stroke-width":"1.5"}));
  svg.append(svgEl("circle",{cx:"330",cy:"465",r:"58",fill:"rgba(255,255,255,0.03)",stroke:"rgba(255,255,255,0.1)","stroke-width":"1.5"}));
  svg.append(svgEl("path",{
    d:"M315 408 L915 438 L948 452 L915 466 L315 524 Q276 466 315 408 Z",
    fill:"rgba(255,255,255,0.03)",stroke:"rgba(255,255,255,0.1)","stroke-width":"1.5"
  }));
  for (const [cx, r] of [[530,20],[620,16],[700,12],[772,8]]) {
    svg.append(svgEl("circle",{cx,cy:"458",r,fill:"rgba(0,0,0,0.22)",stroke:"rgba(255,255,255,0.08)","stroke-width":"1.2"}));
  }
  bg.append(svg);
  return bg;
}

function loginField(label, placeholder, iconKind, type = "text") {
  const wrap = el("label", null, "login-field");
  const caption = el("span", label, "login-field-label");
  const box = el("div", null, "login-input-wrap");
  const ico = el("span", null, "login-input-ico");
  ico.append(iconSvg(iconKind, 16));
  const input = el("input", null, "field login-input");
  input.type = type;
  input.required = true;
  input.placeholder = placeholder;
  input.autocomplete = type === "password" ? "current-password" : "off";
  box.append(ico, input);
  if (type === "password") {
    const toggle = el("button", null, "login-eye");
    toggle.type = "button";
    const what=label.toLowerCase();
    toggle.setAttribute("aria-label", "Show "+what);
    toggle.setAttribute("aria-pressed","false");
    toggle.append(iconSvg("eye", 16));
    toggle.onclick = () => {
      const reveal = input.type === "password";
      input.type = reveal ? "text" : "password";
      toggle.setAttribute("aria-label", (reveal ? "Hide " : "Show ")+what);
      toggle.setAttribute("aria-pressed",String(reveal));
      toggle.replaceChildren(iconSvg(reveal ? "eye-off" : "eye", 16));
    };
    box.append(toggle);
  }
  const err = el("span", "", "login-field-err");
  err.id="error-"+label.toLowerCase().replace(/\W+/g,"-");
  input.setAttribute("aria-describedby",err.id);
  input.setAttribute("aria-label",label);
  input.onblur = () => {
    const missing = !input.value.trim();
    wrap.classList?.toggle("invalid", missing);
    input.setAttribute("aria-invalid",String(missing));
    err.textContent = missing ? "This field is required." : "";
  };
  input.oninput = () => {
    if (input.value.trim()) {
      wrap.classList?.remove("invalid");
      input.setAttribute("aria-invalid","false");
      err.textContent = "";
    }
  };
  wrap.append(caption, box, err);
  return {wrap, input, err};
}

function signIn(optional = false) {
  const shell = el("div", null, "login-shell");
  const topbar = el("header", null, "login-topbar");
  const brand = el("div", null, "login-brand");
  brand.append(iconSvg("logo", 24), el("strong", "Hemlin"));
  topbar.append(brand);

  const stage = el("div", null, "login-stage");
  const panel = el("main", null, "card nas-panel nas-login");
  panel.append(el("h2", "Sign in to Hemlin"));

  if (!window.isSecureContext) {
    panel.append(note("Open through HTTPS or localhost to sign in."));
    if (optional && !session?.required) {
      const back = el("a", "Open dashboard", "pill primary login-submit");
      back.href = "/portal/";
      panel.append(back);
    }
    stage.append(panel);
    shell.append(buildLoginBackdrop(), topbar, stage);
    document.body.replaceChildren(shell);
    return;
  }

  const form = el("form", null, "rowform login-form");
  const name = loginField("Account", "Operator name", "user", "text");
  const secret = loginField(session.password?"Password":"Access key", session.password?"Admin password":"Private access key", "lock", "password");
  const code = loginField("Authenticator code", "6-digit code", "key", "text");
  name.input.autocomplete = "username";
  secret.input.autocomplete = "current-password";
  code.input.autocomplete = "one-time-code";
  code.input.inputMode = "numeric";
  code.input.pattern = "[0-9]{6}";
  const submit = el("button", "Sign in", "pill primary login-submit");
  const status = note("");
  status.className = "policy login-status";
  status.setAttribute("role", "status");
  form.append(name.wrap, secret.wrap);
  if (!session.password) form.append(code.wrap);
  form.append(submit);
  panel.append(form, status);

  if (optional && !session?.required) {
    const actions = el("div", null, "login-alt");
    const back = el("a", "Continue without sign-in", "pill ghost");
    back.href = "/portal/";
    actions.append(back);
    panel.append(actions);
  }

  form.onsubmit = async e => {
    e.preventDefault();
    if (submit.disabled) return;
    if (!session?.required && optional) {
      status.textContent = "Sign-in is not required on this host.";
      return;
    }
    submit.disabled = true;
    try {
      await sessionPost("login", {name:name.input.value, secret:secret.input.value, code:code.input.value || ""});
      if (!(await api("session")).name) throw Error("Session cookie unavailable. Check HTTPS and browser settings.");
      if (screen==="login") location.href = "/portal/";
      else location.reload();
    } catch (err) { status.textContent = err.message; }
    finally { secret.input.value = code.input.value = ""; submit.disabled = false; }
  };

  stage.append(panel);
  shell.append(buildLoginBackdrop(), topbar, stage);
  document.body.replaceChildren(shell);
  name.input.focus?.();
}

function renderSessionChrome() {
  const railAccount = document.querySelector("[data-rail-account]");
  const fallbackBar = document.querySelector(".topbar");
  if (session?.required && session.name) {
    const outBtn = button("Sign out", async () => {
      try { await sessionPost("logout"); location.reload(); }
      catch { (railAccount || fallbackBar)?.append(note("Sign-out failed. Retry.")); }
    }, "pill sm ghost");
    if (railAccount && railAccount !== root) {
      const row = el("div", null, "account-row");
      const meta = el("div", null, "account-meta");
      meta.append(el("span", session.name, "account-name"));
      if (session.role && session.role !== session.name) {
        meta.append(el("span", session.role, "account-role"));
      }
      row.append(meta, outBtn);
      railAccount.replaceChildren(el("div","Account","rail-group-label"),row);
    } else if (fallbackBar && fallbackBar !== root) {
      fallbackBar.append(el("span", session.name, "session-name"), outBtn);
    }
  } else if (railAccount && railAccount!==root) {
    railAccount.replaceChildren(el("div","Account","rail-group-label"),note("Sign-in not configured"));
  }
}

function signedIn() {
  const send = window.fetch.bind(window);
  window.fetch = async (url, opts = {}) => {
    if (typeof url !== "string" || !url.startsWith("/api/")) return send(url, opts);
    const headers = new Headers(opts.headers);
    if (opts.method && opts.method !== "GET") headers.set("X-Hemlin", "1");
    const response = await send(url, {...opts, headers, mode:"same-origin", redirect:"error"});
    if (response.status === 401) location.reload();
    return response;
  };
  renderSessionChrome();
}

// Blood's browser runtime sends relative API requests through window.fetch.
// Prompt only for a write the host explicitly rejected before dispatch.
function protectIslandWrites() {
  const send = window.fetch.bind(window);
  window.fetch = async (path, options = {}) => {
    const response = await send(path, options);
    if (response.status !== 403 || !["POST","DELETE"].includes(options.method) ||
        typeof path !== "string" || !/^\/api\/(jobs|users|shares|disks|smb)(\/|$)/.test(path) ||
        !window.isSecureContext || response.redirected) return response;
    const reason = await response.clone().json().catch(()=>null);
    if (reason?.error !== "NAS administrator authorization required") return response;
    const dialog = el("dialog",null,"nas-dialog");
    const form = el("form",null,"rowform");
    const token = field("Administrator token","Host token","password");
    dialog.append(el("h3","Authorize change"),note(options.method+" "+path),form);
    form.append(token.wrap,button("Cancel",()=>dialog.close()),el("button","Authorize","pill primary"));
    document.body.append(dialog);
    const approved = await new Promise(resolve=>{
      dialog.onclose=()=>resolve(dialog.returnValue==="approve");
      form.onsubmit=e=>{e.preventDefault();dialog.close("approve");};
      dialog.showModal();
    });
    const headers = new Headers(options.headers);
    if (approved) headers.set("Authorization","Bearer "+token.input.value);
    token.input.value="";
    dialog.remove();
    return approved ? send(path,{...options,headers,redirect:"error",mode:"same-origin"}) : response;
  };
}
// Each stage owns its render functions, including pending async responses.
async function mountPanel(root) {
const screen=root.dataset.nas;
function card(title, cls = "") {
  const section = el("section", null, "card nas-panel" + (cls ? " " + cls : ""));
  section.append(el("h3", title));
  root.append(section);
  return section;
}
function action(panel, label, op, target, value, explanation) {
  if (!caps.admin || !window.isSecureContext) return;
  if (!["permission","import","config-backup","config-restore"].includes(op) && (caps.worker==="disconnected" ||
      (caps.worker==="connected" && !caps.actions.split(",").includes(op)))) return;
  const form = el("form", null, "rowform");
  const controls = [target,value].filter(v => typeof v !== "string");
  for (const c of controls) form.append(...(c.fields || [c]).map(x=>x.wrap));
  const submit = el("button",label,"pill");
  const status = el("div",null,"policy");
  status.setAttribute("role","status");
  form.append(submit);
  panel.append(form,status);
  form.onsubmit = event => {
    event.preventDefault();
    const read = x => typeof x === "string" ? x : x.fields ? x.encode(...x.fields.map(read)) : x.input.value;
    const name = read(target), argument=read(value);
    const dialog = el("dialog",null,"nas-dialog");
    const token = field("Administrator token","Host token","password");
    const confirm = el("button","Confirm","pill primary");
    const review = el("form",null,"rowform");
    const details = op === "password" ? "" : argument ? " " + argument :
      op === "permission" ? " Any authenticated user" : "";
    dialog.append(el("h3",label),note(name + details),note(explanation));
    if (op==="rollback") {
      const check=field("Type the full snapshot name to confirm",name);
      confirm.disabled=true;
      check.input.oninput=()=>{confirm.disabled=check.input.value!==name;};
      review.append(check.wrap);
    }
    if (!session.required) review.append(token.wrap);
    review.append(button("Cancel",()=>dialog.close()),confirm);
    dialog.append(review);
    document.body.append(dialog);
    dialog.onclose = () => {token.input.value=""; dialog.remove();};
    dialog.showModal();
    review.onsubmit = async e => {
      e.preventDefault();
      if (confirm.disabled) return;
      const headers = {"Content-Type":"application/json"};
      if (!session.required) headers.Authorization="Bearer "+token.input.value;
      const body = JSON.stringify({action:op,target:name,value:argument});
      if (op === "password") value.input.value = "";
      dialog.close();
      submit.disabled=true;
      status.textContent="Waiting for host…";
      try {
        const result = await api("nas/action",{method:"POST",headers,body,redirect:"error",mode:"same-origin"});
        status.textContent = result.state === "done" ? "Host accepted the change." :
          "Action failed. Check Jobs and host permissions before retrying.";
        if (result.state === "done") status.append(" ",button("Refresh status",()=>location.reload()));
      } catch (err) { status.textContent=err.message; }
      finally {submit.disabled=false;}
    };
  };
}
const lines = s => s.trim().split("\n").filter(Boolean).map(x=>x.split("\t"));
async function smart() {
  const disks = (await api("inventory")).devices.filter(d=>d.type==="disk");
  const rows = [];
  for (const d of disks) {
    const s = await api("nas/smart/"+encodeURIComponent(d.name)).catch(()=>({health:"unavailable"}));
    rows.push([d.name,d.model,bytes(d.size),s.health,s.temperature == null ? "—" : s.temperature+" °C"]);
  }
  return rows;
}
function storage() {
  const p = card("Physical disks and file systems");
  if (caps.tools.lsblk) load(p,async()=>{
    const data = JSON.parse(await report("storage"));
    const rows=[];
    function walk(items) {
      for (const d of items) {
        rows.push([d.name,d.type,bytes(d.size),d.model,d.wwn || d.serial || d.partuuid,d.fstype,d.label,d.uuid,d.mountpoint,d.ro?"RO":"RW"]);
        walk(d.children || []);
      }
    }
    walk(data.blockdevices);
    return table(["Device","Type","Size","Model","WWN / serial / partition ID","Format","Label","UUID","Mount","Mode"],rows);
  });
  else p.append(note("lsblk unavailable."));
  p.append(button("Rescan devices",()=>location.reload()));
  if (caps.disk) {
    p.append(note("Approved device: "+caps.disk));
    for (const [tool,key] of [["wipefs","signatures"],["sfdisk","partitions"]])
      if (caps.tools[tool]) load(p,async()=>el("pre",(await report(key)) || "No signatures detected."));
  }
  if (caps.mount_unit && caps.tools.systemctl)
    action(p,"Set startup mount","automount",caps.mount_unit,field("Boot behavior",["enable","disable"]),
      "Change the approved mount unit at next boot. This does not mount or detach the live volume.");
  if (caps.volume && caps.tools.e2fsck)
    action(p,"Check ext filesystem","checkfs",caps.volume,"","Run a read-only check. Mounted volumes can produce inconsistent results.");
  if (caps.tools.findmnt) load(p,async()=>table(["Mount","Source","Format","Size","Available","Used"],
    JSON.parse(await report("filesystems")).filesystems.map(f=>[f.target,f.source,f.fstype,f.size,f.avail,f["use%"]])));
  if (caps.volume && caps.tools.udisksctl) {
    p.append(note("Approved filesystem: "+caps.volume));
    action(p,"Mount read-only","mount",caps.volume,"","Mount with execution and device files disabled.");
    action(p,"Unmount","unmount",caps.volume,"","Clients may lose access. Busy mounts will be refused.");
  }
  const h=card("SMART health and temperature");
  if (caps.tools.smartctl) load(h,async()=>table(["Disk","Model","Size","SMART","Temperature"],await smart()));
  else h.append(note("smartctl unavailable."));
}
function browseSnapshots(panel,snaps) {
  if (!caps.browse || !caps.admin || !window.isSecureContext) return;
  const choice=field("Recovery snapshot",snaps);
  const path=field("Directory","Snapshot root"),output=el("div");
  path.input.required=false;
  const token=field("Administrator token","Host token","password");
  const form=el("form",null,"rowform");
  form.append(choice.wrap,path.wrap);
  if (!session.required) form.append(token.wrap);
  form.append(el("button","Browse snapshot","pill"));
  panel.append(form,output);
  form.onsubmit=async e=>{
    e.preventDefault();
    const parts=path.input.value?path.input.value.split("/"):[];
    if (parts.some(x=>!/^[a-z0-9][a-z0-9_.-]{0,79}$/i.test(x))) {
      output.replaceChildren(note("Use simple relative directory names."));return;
    }
    const headers=session.required?{}:{Authorization:"Bearer "+token.input.value};
    token.input.value="";
    const snap=choice.input.value.split("@")[1];
    output.replaceChildren(note("Reading snapshot…"));
    try {
      const data=await api("nas/browse/"+[snap,...parts].map(encodeURIComponent).join("/"),
        {headers,mode:"same-origin",redirect:"error"});
      output.replaceChildren(table(["Entry","Size"],data.entries.map(x=>[x.name,x.directory?"Directory":bytes(x.size)])));
      if (data.partial) output.append(note("Showing first 256 entries."));
      const go=next=>{path.input.value=next.join("/");if (session.required) form.requestSubmit();};
      if (parts.length) output.append(button("Up",()=>go(parts.slice(0,-1))));
      for (const x of data.entries) if (x.directory) output.append(button(x.name+"/",()=>go([...parts,x.name])));
    } catch (err) {output.replaceChildren(note(err.message));}
  };
}
function zfs() {
  const p=card("ZFS pools");
  if (!caps.tools.zpool) {p.append(note("ZFS pool tools are unavailable.")); return;}
  load(p,async()=>table(["Pool","Size","Allocated","Free","Health"],
    lines(await report("pools")).map(([n,s,a,f,h])=>[n,bytes(s),bytes(a),bytes(f),h])));
  load(p,async()=>el("pre",await report("scrubs")));
  if (caps.pool) {
    action(p,"Import read-only","pool-import",caps.pool,"","Import without mounting datasets or updating the pool cache.");
    action(p,"Export pool","pool-export",caps.pool,"","Disconnect this pool and its filesystems. Stop clients first. Busy exports will not be forced.");
  }
  if (caps.pool) action(p,"Start scrub","scrub",caps.pool,"","Verify pool checksums. This can increase disk load.");
  if (!caps.tools.zfs) return;
  const d=card("Datasets and snapshots");
  if (caps.recovery) {
    const recovery=card("Recovery: "+caps.recovery);
    load(recovery,async()=>{
      const row=lines(await report("retention")).find(x=>x[0]===caps.recovery);
      if (!row) return note("Recovery dataset unavailable.");
      action(recovery,"Save retention policy","retention",caps.recovery,field("Keep newest","2–365","number"),
        "Save the number of managed snapshots to retain. Run rotation separately.");
      if (/^\d+$/.test(row[1])) action(recovery,"Rotate snapshots","rotate",caps.recovery,row[1],
        "Take a managed snapshot, then permanently delete older Hemlin snapshots beyond the saved count. Held snapshots can block rotation.");
      return note("Mounted: "+row[2]+", keep "+row[1]+", manual rotation");
    });
  }
  load(d,async()=>{
    const rows=lines(await report("datasets"));
    const allowed=rows.map(r=>r[0]).filter(n=>caps.pool && (n===caps.pool || n.startsWith(caps.pool+"/")));
    if (allowed.length) {
      action(d,"Create dataset","dataset",field("Parent",allowed),field("Dataset","archive"),"The dataset starts unmounted.");
      action(d,"Take snapshot","snapshot",field("Dataset",allowed),field("Snapshot","before-update"),"Snapshots retain changed blocks until removed.");
      const children=allowed.filter(n=>n!==caps.pool);
      if (children.length) action(d,"Set quota","quota",field("Dataset",children),field("Limit in GiB","100","number"),"Limit total space consumed by the dataset and its children.");
      if (caps.tools.syncoid && caps.replica && allowed.includes(caps.replica_source))
        action(d,"Replicate snapshots","replicate",caps.replica_source,caps.replica,"Send existing snapshots to the approved local dataset without rollback.");
    }
    return table(["Dataset","Used","Available","Mount"],rows.map(([n,u,a,m])=>[n,bytes(u),bytes(a),m]));
  });
  load(d,async()=>{
    const rows=lines(await report("snapshots"));
    const snaps=rows.map(r=>r[0]).filter(n=>caps.pool && (n.startsWith(caps.pool+"@") || n.startsWith(caps.pool+"/")));
    if (snaps.length) {
      action(d,"Clone snapshot","clone",field("Source",snaps),field("New dataset","recovery"),"Create an unmounted recovery clone under the pool root.");
      action(d,"Protect snapshot","hold",field("Snapshot",snaps),"","Prevent removal using the hemlin-retain hold.");
      action(d,"Release hold","release",field("Snapshot",snaps),"","Remove the Hemlin retention hold without deleting the snapshot.");
      const candidates=rows.filter(([name,,,guid])=>name.startsWith(caps.recovery+"@") && /^\d+$/.test(guid));
      if (caps.recovery && candidates.length) {
        const source=field("Snapshot to restore",candidates.map(r=>r[0]));
        browseSnapshots(d,candidates.map(r=>r[0]));
        action(d,"Roll back dataset","rollback",source,{fields:[],encode:()=>candidates.find(r=>r[0]===source.input.value)[3]},
          "Permanently discard changes since this snapshot. Requires an unmounted dataset and its latest snapshot. Clone first to recover files without replacing current data.");
      }
    }
    const view=el("div"),filter=field("Filter snapshots","Dataset or snapshot"),results=el("div");
    filter.input.required=false;
    filter.input.oninput=()=>results.replaceChildren(table(["Snapshot","Used","Created","Holds","Clones"],
      rows.filter(([n])=>n.includes(filter.input.value||"")).map(([n,u,t,,h,c])=>[n,bytes(u),new Date(t*1000).toLocaleString(),h,c])));
    filter.input.oninput();
    view.append(filter.wrap,results);
    return view;
  });
}
function network() {
  const p=card("Network");
  if (caps.tools.ip) {
    load(p,async()=>table(["Interface","State","Address","MTU"],JSON.parse(await report("network"))
      .map(x=>[x.ifname,x.operstate,x.addr_info.map(a=>a.local+"/"+a.prefixlen).join(", "),x.mtu])));
    load(p,async()=>table(["Route","Gateway","Device"],JSON.parse(await report("routes")).map(x=>[x.dst,x.gateway,x.dev])));
  } else p.append(note("ip unavailable."));
  if (caps.tools.nmcli) {
    load(p,async()=>table(["Connection UUID","Type","Device"],(await report("connections")).trim().split("\n").filter(Boolean).map(x=>x.split(":"))));
    if (caps.connection) action(p,"Save DNS","dns",caps.connection,field("IPv4 DNS server","192.168.1.1"),
      "Replace the profile’s static DNS list on next activation. The current connection stays up.");
    if (caps.connection) {
      p.append(note("Approved profile: "+caps.connection));
      action(p,"Save static IPv4","ipv4",caps.connection,field("Address/prefix,gateway","192.168.1.5/24,192.168.1.1"),
        "Replace IPv4 addressing and gateway. Verify console access before changing the management address.");
      action(p,"Use DHCP","dhcp",caps.connection,"","Clear static IPv4 addresses and gateway. The management address may change.");
    }
  }
}
function services() {
  const s=card("System services");
  if (!caps.tools.systemctl) {s.append(note("systemd service management is unavailable."));return;}
  load(s,async()=>{
    const units=(await report("services")).trim().split(/\n\s*\n/).map(block=>Object.fromEntries(block.split("\n").map(line=>line.split("="))));
    const available=units.filter(x=>x.LoadState==="loaded").map(x=>x.Id);
    if (available.length) action(s,"Apply service action","service",field("Service",available),field("Action",["start","restart","stop"]),
      "Stopping or restarting a file service can interrupt connected clients.");
    return table(["Unit","Loaded","State","Detail"],units.map(x=>[x.Id,x.LoadState,x.ActiveState,x.SubState]));
  });
}
async function access() {
  const p=card("Samba accounts and groups");
  const {groups}=await api("nas/groups");
  const names=groups.map(g=>g.name);
  p.append(table(["NAS group","Members"],groups.map(g=>[g.name,g.members || "None"])));
  const users=(await api("users")).users.filter(u=>u.exists && u.uid>=1000 && u.uid!==65534).map(u=>u.name);
  if (caps.accounts) {
    if (users.length && caps.tools.usermod)
      action(p,"Edit display name","comment",field("Account",users),field("Name","Full name"),"Replace the account description.");
    if (users.length && caps.tools.smbpasswd) {
      action(p,"Disable SMB","lock",field("Account",users),"","Deny new Samba logins. Local login remains unchanged.");
      action(p,"Enable SMB","unlock",field("Account",users),"","Allow Samba login with an existing credential.");
    }
    if (caps.tools.groupadd) action(p,"Create group","group",field("Local group","nas_family"),"","Only groups prefixed nas_ are supported.");
    if (users.length && caps.tools.gpasswd && names.length) {
      for (const [op,label] of [["join","Add member"],["leave","Remove member"]])
        action(p,label,op,field("Account",users),field("Group",names),"Change local group membership. Existing sessions may need to reconnect.");
    }
    if (users.length && caps.tools.smbpasswd) action(p,"Set SMB password","password",field("Account",users),
      field("New password","12–200 bytes","password"),"Create or update the Samba credential. This leaves the local login password unchanged.");
  } else p.append(note("Boot-managed accounts cannot be changed on this image."));
  const shares=(await api("shares")).shares;
  const s=card("SMB share access");
  s.append(table(["Share","SMB access","Mode","Publication"],shares.map(x=>[x.name,x.smb_group || "Authenticated users",x.smb_read_only?"Read only":"Writable",x.smb_status])));
  const ready=shares.filter(x=>x.ready).map(x=>x.name);
  if (ready.length && (names.length || shares.some(x=>x.smb_group)))
    action(s,"Set access","permission",field("Share",ready),field("Allowed group",[...names,""]),"Replace this share’s SMB group restriction. An unrestricted share permits all authenticated users subject to filesystem permissions.");
  const folders=card("Folder ownership and POSIX ACLs");
  const disks=(await api("disks")).disks.filter(x=>x.mounted).map(x=>x.name);
  if (disks.length) action(folders,"Import existing directory","import",field("Top-level directory","photos"),
    field("Volume",disks),"Publish this directory under its existing name. SMB starts read only. Enabled NFS exports are writable. Removing the share keeps the directory.");
  if (!ready.length) {folders.append(note("A mounted share is required to edit permissions."));return;}
  if (caps.tools.getfacl) {
    const share=field("Share",ready),output=el("pre");
    folders.append(share.wrap,button("Read ACL",async()=>{
      try {output.textContent=await report("acl/"+encodeURIComponent(share.input.value));}
      catch (err) {output.textContent=err.message;}
    }),output);
  }
  const principals=[...users.map(x=>"u:"+x),...names.map(x=>"g:"+x)];
  for (const tree of [false,true]) {
    const suffix=tree?"-tree":"",scope=tree?" recursively":"";
    const warning=tree?" Includes files and subdirectories. Default ACLs affect directories only. Links, special files or traversal limits stop the job; earlier changes may already apply.":" Applies to the selected directory.";
    if (users.length && names.length)
      action(folders,"Change owner"+scope,"owner"+suffix,field("Share",ready),{
        fields:[field("Owner",users),field("Group",names)],encode:(u,g)=>u+":"+g
      },"Replace owner and group."+warning);
    if (caps.tools.setfacl && principals.length)
      action(folders,"Edit ACL"+scope,"acl"+suffix,field("Share",ready),{
        fields:[field("Type",["access","default"]),field("User / group",principals),
          field("Permissions",["r--","rw-","r-x","rwx","--x","-w-","-wx","---","remove"])],
        encode:(type,who,mode)=>(type==="default"?"d:":"")+who+":"+mode
      },"Set or remove a named POSIX ACL entry. The ACL mask can change for other entries."+warning);
  }
}

async function logs() {
  const panel=card("Host logs");
  const form=el("form",null,"rowform");
  const labels={system:"System",auth:"Authentication",service:"Service",storage:"Storage"};
  const source=field("Source",[]);
  source.input.add(new Option("All sources","all"));
  for (const [key,label] of Object.entries(labels)) source.input.add(new Option(label,key));
  const query=field("Search","Text to match","search");
  query.input.required=false;
  query.input.maxLength=128;
  const limit=field("Lines",["50","100","200"]);
  const submit=el("button","Search logs","pill sm");
  submit.type="submit";
  form.append(source.wrap,query.wrap,limit.wrap,submit);
  const results=el("div");
  results.setAttribute("aria-live","polite");
  panel.append(form,note("Search the last 64 KiB of each selected file. Matches ignore case."),results);
  let request=0;
  async function search() {
    const id=++request;
    const key=source.input.value;
    const text=query.input.value || "";
    if (new TextEncoder().encode(text).length>128) {
      results.replaceChildren(note("Shorten the search to 128 bytes or fewer."));
      return;
    }
    results.replaceChildren(note("Searching logs…"));
    try {
      const data=await api("logs?source="+key+"&limit="+limit.input.value+"&q="+encodeURIComponent(text));
      if (id!==request) return;
      if (!data.sources || !Array.isArray(data.entries)) throw Error("Unexpected log response");
      const keys=key==="all" ? Object.keys(labels) : [key];
      const missing=keys.filter(k=>!data.sources[k]);
      results.replaceChildren();
      if (missing.length) results.append(note("Unavailable logs — "+missing.map(k=>labels[k]).join(", ")));
      if (missing.length===keys.length) return;
      if (!data.entries.length) { results.append(note("No matching lines.")); return; }
      results.append(table(["Source","Message"],data.entries.map(row=>[labels[row.source],row.line]),25));
    } catch (error) {
      if (id===request) results.replaceChildren(note("Could not read logs. "+error.message));
    }
  }
  form.onsubmit=event=>{event.preventDefault();return search();};
  await search();
}

async function generations() {
  const panel=card("System generations","generations");
  panel.append(el("p","Reading generation inventory…","nas-loading"));
  const data=await api("generations").catch(()=>null);
  panel.replaceChildren(el("h3","System generations"));
  if (!data) {
    panel.append(note("Generation inventory unavailable."));
    return;
  }
  const {active,role,trial,previous,available}=data;
  const boot=trial===true?"Trial":trial===false?"Confirmed":"Unavailable";
  panel.append(table(["Role","Boot"],[[role ?? "Unavailable",boot]]),
    table(["Selection","Generation ID"],[
      ["Active",active ?? "Unavailable"],
      ["Previous",previous ?? (active?"None recorded":"Unavailable")]
    ]));
  panel.append(el("h3","Available generations"));
  if (!Array.isArray(available)) panel.append(note("Generation list unavailable."));
  else if (!available.length) panel.append(note("No generations on disk."));
  else panel.append(table(["Selection","Generation ID"],available.map(id=>[
    id===active?"Active":id===previous?"Previous":"—",id
  ])));
}

function configuration() {
  const p=card("Portal configuration");
  p.append(note("The host keeps one local backup of managed users, volumes and share settings."));
  action(p,"Save backup","config-backup","portal","","Replace the previous local configuration backup.");
  action(p,"Restore backup","config-restore","portal","","Replace share settings and republish exports. Users, volumes and existing directories must match the backup.");
}

// These widgets are siblings of the WASM island. Its positional node IDs
// stay untouched when the layout is changed or when live data arrives.
function widgets() {
  const panels=new Map(),key="hemlin:overview:order";
  let order=[],dragged;
  try {order=JSON.parse(localStorage.getItem(key)||"[]");} catch {}
  if (!Array.isArray(order)) order=[];
  function arrange() {
    order=[...new Set([...order,...panels.keys()])].filter(id=>panels.has(id));
    root.replaceChildren(...order.map(id=>panels.get(id)));
  }
  function move(id,index) {
    if (!panels.has(id) || index<0 || index>=order.length) return;
    order.splice(order.indexOf(id),1);
    order.splice(index,0,id);
    arrange();
    try {localStorage.setItem(key,JSON.stringify(order));} catch {}
  }
  function add(id,title,cls="") {
    const panel=card(title,cls),controls=el("div",null,"nas-move");
    const grip=el("span","⠿","nas-grip");
    grip.title="Drag "+title;
    grip.draggable=true;
    grip.ondragstart=e=>{dragged=id;e.dataTransfer.setData("text/plain",id);};
    grip.ondragend=()=>{dragged=null;};
    panel.ondragover=e=>{if (dragged) e.preventDefault();};
    panel.ondrop=e=>{e.preventDefault();move(dragged,order.indexOf(id));dragged=null;};
    controls.append(grip);
    for (const [symbol,direction,delta] of [["↑","up",-1],["↓","down",1]]) {
      const b=button(symbol,()=>{move(id,order.indexOf(id)+delta);b.focus?.();},"pill sm ghost");
      b.setAttribute("aria-label","Move "+title+" "+direction);
      controls.append(b);
    }
    panel.append(controls);
    panels.set(id,panel);
    return panel;
  }
  return {add,arrange};
}

const CHART_STROKES = {
  cpu:   "#7ee8da",
  ram:   "#a78bfa",
  rx:    "#38bdf8",
  tx:    "#818cf8",
  read:  "#34d399",
  write: "#fbbf24",
  iops:  "#fb923c",
  arc:   "#e879f9",
  temp:  "#fb7185",
  fan:   "#a3e635",
};

function monitor() {
  const {add,arrange}=widgets();
  const p=add("history","Performance history","nas-span-2 nas-history-card");
  const chart=el("div",null,"nas-charts"), legend=note("");
  legend.className="policy nas-legend";
  const ranges=el("div",null,"nas-nav nas-seg");
  const choices=new Map();
  let minutes=15, persistent=false, activeTab="summary";
  const search = typeof location !== "undefined" && typeof location.search === "string" ? location.search : "";
  const rMatch = search.match(/[?&]range=(5|15|60)\b/);
  if (rMatch) minutes = Number(rMatch[1]);
  const tMatch = search.match(/[?&]tab=(summary|health|activity)\b/);
  if (tMatch) activeTab = tMatch[1];

  function syncUrl() {
    if (typeof history === "undefined" || !history.replaceState ||
        typeof location === "undefined" || typeof location.pathname !== "string") return;
    const params = [];
    if (activeTab !== "summary") params.push("tab=" + activeTab);
    if (minutes !== 15) params.push("range=" + minutes);
    history.replaceState(null, "", location.pathname + (params.length ? "?" + params.join("&") : ""));
  }

  for (const m of [5,15,60]) {
    const b=button(m===60?"1 hour":m+" min",()=>{
      minutes=m;
      syncUrl();
      render();
    },"pill sm ghost");
    choices.set(m,b);ranges.append(b);
  }
  p.append(ranges,chart,legend);
  const alerts=add("alerts","Notifications");
  const list=el("div");
  list.setAttribute("role","status");
  alerts.append(list);
  const panelById = new Map([["history", p], ["alerts", alerts]]);
  function slot(id,title,cls="") {
    const output=el("div","Loading…","nas-loading");
    const panel=add(id,title,cls);
    panel.append(output);
    panelById.set(id, panel);
    return output;
  }
  const drives=slot("drives","Drive health"),hardware=slot("hardware","Hardware");
  const pools=caps.tools.zpool && slot("pools","ZFS topology and allocation");
  const clients=caps.tools.smbstatus && slot("clients","SMB sessions");
  const services=caps.tools.systemctl && slot("services","Service resources");
  const events=slot("events","Recent jobs");
  arrange();

  // Overview tabs — keeps Summary above the fold on 14" laptops while keeping
  // Health and Activity one click away and shareable via ?tab=...
  const tabHost = document.querySelector("[data-overview-tabs]");
  const tabButtons = new Map();
  let healthBadge = null;
  let lastAlertCount = 0;

  function applyTab() {
    if (!tabHost || tabHost === root) return;
    for (const [id, btn] of tabButtons) {
      btn.setAttribute("aria-selected", String(id === activeTab));
      btn.tabIndex=id===activeTab?0:-1;
      btn.classList?.toggle("on", id === activeTab);
    }
    const dashGrid = document.querySelector(".dashboard");
    if (dashGrid && dashGrid !== root) dashGrid.hidden = activeTab !== "summary";
    const visibleIds = activeTab === "summary"
      ? new Set(["history"])
      : activeTab === "health"
        ? new Set(["alerts", "drives", "hardware", "pools"])
        : new Set(["clients", "services", "events"]);
    for (const [id, panel] of panelById) {
      panel.hidden = !visibleIds.has(id);
    }
  }

  if (tabHost && tabHost !== root) {
    const nav = el("div", null, "nas-nav nas-seg ov-tab-bar");
    nav.setAttribute("role", "tablist");
    nav.setAttribute("aria-label","Dashboard views");
    nav.onkeydown=e=>{
      const tabs=[...tabButtons.values()], i=tabs.indexOf(e.target);
      if (i<0 || !["ArrowRight","ArrowLeft","Home","End"].includes(e.key)) return;
      e.preventDefault();
      const next=e.key==="Home"?0:e.key==="End"?tabs.length-1:(i+(e.key==="ArrowRight"?1:tabs.length-1))%tabs.length;
      tabs[next].click();
      tabs[next].focus();
    };
    for (const [id, label] of [["summary", "Summary"], ["health", "Health"], ["activity", "Activity"]]) {
      const b = button(label, () => { activeTab = id; syncUrl(); applyTab(); }, "pill sm ghost");
      b.setAttribute("role", "tab");
      if (id === "health") {
        healthBadge = el("span", "", "tab-badge warn");
        healthBadge.hidden = true;
        b.append(healthBadge);
      }
      tabButtons.set(id, b);
      nav.append(b);
    }
    tabHost.replaceChildren(nav);
    applyTab();
  }
  let enabled=false, previous=new Set(), samples=[], health=[], healthTime=0;
  const overviewStage=root.closest?.("main.stage");
  if (overviewStage) overviewStage.refreshRoute=()=>{
    const params=new URLSearchParams(location.search);
    minutes=[5,15,60].includes(+params.get("range"))?+params.get("range"):15;
    activeTab=tabButtons.has(params.get("tab"))?params.get("tab"):"summary";
    applyTab();
    if (samples.length) render();
  };
  if ("Notification" in window && window.isSecureContext) {
    const b=button("Enable desktop alerts",async()=>{
      enabled=!enabled && await Notification.requestPermission()==="granted";
      b.textContent=enabled?"Disable desktop alerts":"Enable desktop alerts";
      if (enabled) previous.clear();
    },"pill sm ghost");
    alerts.append(b);
  }

  // Straight-line charts with square marks; always show isolated points.
  function graph(rows,label,key,format,ceiling) {
    const box=el("div",null,"nas-graph");
    const stroke=CHART_STROKES[key] || "#7ee8da";
    const valid=rows.filter(s=>s[key]!=null);
    const last=valid.at(-1)?.[key];
    const peak=valid.length ? Math.max(...valid.map(s=>s[key])) : null;
    const scale=ceiling || Math.max(1, peak ?? 1);

    const head=el("div",null,"nas-graph-head");
    head.append(el("strong", label+" · "+(last==null?"—":format(last))));
    if (peak != null) head.append(el("span", "Peak "+format(peak), "nas-graph-peak"));
    box.append(head);

    const span=minutes*60000, end=rows.at(-1)?.time || Date.now();
    const width=minutes===5?30:60, buckets=Array(width).fill(null);
    for (const sample of rows) {
      const i=width-1-Math.floor((end-sample.time)*width/span);
      if (i>=0 && i<width && sample[key]!=null && (buckets[i]?.[key]??-1)<sample[key]) buckets[i]=sample;
    }

    const W=320, H=96, padX=4, padT=8, padB=8, plotW=W-padX*2, plotH=H-padT-padB;
    const svg=svgEl("svg",{viewBox:`0 0 ${W} ${H}`,preserveAspectRatio:"none",class:"nas-svg-chart","aria-label":label});

    for (const frac of [0, 0.5, 1]) {
      const y=(padT + plotH * frac).toFixed(1);
      svg.append(svgEl("line",{x1:"0",y1:y,x2:String(W),y2:y,stroke:"rgba(255,255,255,0.08)","stroke-width":"1"}));
    }

    const pts = buckets.map((s, idx) => {
      if (!s) return null;
      const x = padX + (width > 1 ? (idx * plotW) / (width - 1) : plotW);
      const ratio = Math.min(1, Math.max(0, s[key] / scale));
      const y = padT + plotH * (1 - ratio);
      return {x, y, s};
    });

    // Draw contiguous straight polyline segments; break only on genuine gaps
    // (>3× normal sample cadence or >90s missing) so regular samples stay connected.
    const maxGapMs = Math.max(90000, (span / width) * 3.5);
    let seg = [];
    const flush = () => {
      if (seg.length >= 2) {
        const points = seg.map(p => p.x.toFixed(1) + "," + p.y.toFixed(1)).join(" ");
        svg.append(svgEl("polyline",{points,fill:"none",stroke,"stroke-width":"1.75","stroke-linejoin":"miter"}));
      }
      seg = [];
    };
    for (const p of pts) {
      if (!p) continue;
      if (seg.length && p.s.time - seg.at(-1).s.time > maxGapMs) flush();
      seg.push(p);
    }
    flush();

    // Always draw crisp square marks for every sample (including isolated points)
    for (const p of pts) {
      if (!p) continue;
      const mark = svgEl("rect",{
        x:(p.x - 2).toFixed(1),
        y:(p.y - 2).toFixed(1),
        width:"4",
        height:"4",
        fill:stroke
      });
      const tip = svgEl("title");
      tip.textContent = new Date(p.s.time).toLocaleTimeString()+" "+format(p.s[key]);
      mark.append(tip);
      svg.append(mark);
    }

    const wrap=el("div",null,"nas-chart-canvas");
    wrap.append(svg);
    const axis=el("div",null,"nas-chart-axis");
    axis.append(
      el("span", new Date(end - span).toLocaleTimeString([], {hour:"2-digit",minute:"2-digit"})),
      el("span", ceiling ? format(ceiling) : format(scale)),
      el("span", new Date(end).toLocaleTimeString([], {hour:"2-digit",minute:"2-digit"}))
    );
    box.append(wrap, axis);
    return box;
  }

  function render() {
    for (const [m,b] of choices) b.setAttribute("aria-pressed",String(m===minutes));
    const end=samples.at(-1)?.time;
    const rows=samples.filter(x=>x.time>end-minutes*60000);
    if (!rows.length) {chart.replaceChildren(note("Waiting for samples."));return;}
    const pct=n=>n+"%",speed=n=>bytes(n)+"/s";
    const metrics=[["CPU","cpu",pct,100],["Memory","ram",pct,100],
      ["Network in","rx",speed],["Network out","tx",speed],["Disk read","read",speed],
      ["Disk write","write",speed],["Disk IOPS","iops",n=>n+" ops/s"],["ZFS ARC","arc",bytes],
      ["Peak sensor","temp",n=>(n/1000).toFixed(1)+" °C"],["Fastest fan","fan",n=>n+" RPM"]];
    chart.replaceChildren(...metrics.filter(([,k])=>k==="cpu" || k==="ram" || rows.some(x=>x[k]!=null))
      .map(spec=>graph(rows,...spec)));
    legend.textContent=(persistent?"Saved on host":"In memory")+" ("+new Date(rows[0].time).toLocaleTimeString()+
      " to "+new Date(end).toLocaleTimeString()+")";
  }

  async function refreshHealth() {
    health=[];
    if (caps.tools.lsblk && caps.tools.smartctl) {
      try {
        const cards=[];
        for (const [disk,model,size,state,temp] of await smart()) {
          const item=el("div",null,"nas-drive");
          const hot=parseFloat(temp)>=55;
          const bad=state!=="passed" || hot;
          item.append(
            el("strong",disk,"mono"),
            el("span",model||size,"nas-drive-model"),
            el("span",size,"trail"),
            el("span",state+" "+temp, bad ? "chip warn" : "state-plain")
          );
          cards.push(item);
          if (state!=="passed") health.push(disk+" SMART "+state);
          if (hot) health.push(disk+" "+temp);
        }
        drives.replaceChildren(...(cards.length?cards:[note("No whole disks reported.")]));
      } catch {health.push("SMART scan unavailable");drives.replaceChildren(note("SMART scan unavailable."));}
    } else drives.replaceChildren(note("Drive health requires lsblk and smartctl."));
    if (pools) {
      try {
        const rows=lines(await report("pools"));
        for (const row of rows) if (row[4]!=="ONLINE") health.push(row[0]+" "+row[4]);
        pools.replaceChildren(table(["Pool","Allocated","Free","Used","Health"],
          rows.map(([n,s,a,f,h])=>[n,bytes(a),bytes(f),Number(s)?Math.round(100*a/s)+"%":"—",h])));
        if (rows.length) pools.append(el("pre",await report("scrubs")));
      } catch {health.push("ZFS health unavailable");pools.replaceChildren(note("ZFS health unavailable."));}
    }
    if (clients) {
      try {clients.replaceChildren(el("pre",(await report("clients")).trim() || "No open shares."));}
      catch {clients.replaceChildren(note("Session data unavailable."));}
    }
    if (services) {
      try {
        const units=(await report("services")).trim().split(/\n\s*\n/).map(block=>Object.fromEntries(block.split("\n").map(line=>line.split("="))));
        const known=n=>/^\d+$/.test(n) && Number(n)<Number.MAX_SAFE_INTEGER;
        services.replaceChildren(table(["Service","State","Memory","CPU time","Tasks"],units.filter(x=>x.LoadState==="loaded")
          .map(x=>[x.Id,x.ActiveState,known(x.MemoryCurrent)?bytes(x.MemoryCurrent):"—",
            known(x.CPUUsageNSec)?(x.CPUUsageNSec/1e9).toFixed(1)+" s":"—",known(x.TasksCurrent)?x.TasksCurrent:"—"])));
      } catch {services.replaceChildren(note("Service counters unavailable."));}
    }
  }

  async function poll() {
    try {
      const [system,stats,jobs]=await Promise.all([api("system"),api("nas/history").catch(()=>null),api("jobs").catch(()=>null)]);
      const now=Date.now();
      persistent=!!stats?.persistent;
      if (stats?.samples?.length) samples=stats.samples;
      else samples=[...samples,{time:now,cpu:system.cpu_percent>=0?system.cpu_percent:null,
        ram:system.mem_total?Math.round(100*(1-system.mem_avail/system.mem_total)):null}].slice(-360);
      render();
      const last=samples.at(-1);
      hardware.replaceChildren(table(["Host","Architecture","Cores","RAM","Hottest sensor","Fastest fan"],
        [[system.host,system.arch,system.cores,system.mem_total?bytes(system.mem_total):"—",
          last.temp==null?"—":(last.temp/1000).toFixed(1)+" °C",last.fan==null?"—":last.fan+" RPM"]]));
      events.replaceChildren(jobs?table(["Job","Action","Target","Result","Duration"],
        jobs.jobs.slice(0,6).map(x=>[x.id,x.verb,x.target||"—",x.state,x.ms+" ms"])):note("Job data unavailable."));
      const issues=[];
      const {disks}=await api("disks").catch(()=>{issues.push("Volume data unavailable");return {disks:[]};});
      for (const d of disks) {
        if (!d.mounted) issues.push(d.name+" is offline");
        else if (d.used_percent>=90) issues.push(d.name+" is "+d.used_percent+"% full");
      }
      if (now-healthTime>=60000) {
        await refreshHealth();
        healthTime=now;
      }
      issues.push(...health);
      lastAlertCount = issues.length;
      if (healthBadge) {
        healthBadge.textContent = String(issues.length);
        healthBadge.hidden = issues.length === 0;
      }
      list.replaceChildren(...(issues.length?issues:["No active alerts."]).map(msg =>
        el("p", msg, issues.length ? "alert-item warn" : "policy")));
      list.className=issues.length?"nas-warn":"";
      if (enabled) for (const issue of issues) if (!previous.has(issue)) new Notification("Hemlin "+system.host,{body:issue});
      previous=new Set(issues);
    } catch {list.replaceChildren(note("Monitoring interrupted. Retrying in 10 seconds."));}
    finally {setTimeout(poll,10000);}
  }
  poll();
}

  if (screen==="jobs" && session.role==="admin") {
    const panel=card("Saved results"), output=el("pre");
    for (const job of (await api("jobs")).jobs) panel.append(button("#"+job.id+" "+job.verb,async()=>{
      try {const result=await api("jobs/"+job.id);output.textContent=result.output || result.state;}
      catch (err) {output.textContent=err.message;}
    }));
    panel.append(output);
    return;
  }
  if (!["overview","manage","users","shares","disks","inventory"].includes(screen)) return;
  caps ||= await api("nas/capabilities");
  if (screen==="overview") {monitor();return;}
  if (screen==="inventory" || screen==="disks") {storage();return;}
  if (screen==="users" || screen==="shares") {await access();return;}
  const nav=el("nav",null,"nas-nav nas-tabs");
  nav.setAttribute("aria-label","Host sections");
  root.append(nav);
  const sections={Storage:storage,ZFS:zfs,Network:network,Services:services,Access:access,Generations:generations,Logs:logs,Configuration:configuration};
  const stage=root.closest?.("main.stage");
  let selected;
  function show() {
    if (stage?.hidden) return;
    const active=Object.hasOwn(sections,location.hash.slice(1))?location.hash.slice(1):"Configuration";
    if (active===selected && !stage?.dirty) return;
    if (stage) stage.dirty=false;
    selected=active;
    root.replaceChildren(nav);
    if (caps.admin) root.append(note(caps.worker==="connected"?"Privileged worker connected":
      caps.worker==="disconnected"?"Worker disconnected. Check host logs.":"Local mode"));
    nav.replaceChildren();
    for (const key of Object.keys(sections)) {
      const link=el("a",key,"pill ghost");
      link.href="#"+key;
      if (key===active) link.setAttribute("aria-current","page");
      nav.append(link);
    }
    if (!caps.admin || !window.isSecureContext) root.append(note(!caps.admin?
      "Monitoring only. Host actions require administrator access.":"Open through HTTPS or localhost to manage this host."));
    Promise.resolve(sections[active]()).catch(e=>root.append(note(e.message)));
  }
  window.addEventListener("hashchange",show);
  if (stage) {
    stage.refreshRoute=show;
    stage.disposeRoute=()=>window.removeEventListener("hashchange",show);
  }
  show();
}

function setupError(key,v,plan) {
  const label=/^[a-z0-9]([a-z0-9-]{0,61}[a-z0-9])?$/i;
  const ip=s=>s.split(".").length===4 && s.split(".").every(n=>/^(0|[1-9]\d{0,2})$/.test(n)&&+n<=255);
  const numeric=s=>s.split(".").reduce((n,part)=>n*256+Number(part),0);
  switch (key) {
    case "token": if (!/^[a-f0-9]{16}$/.test(v.token)) return "Enter the setup token printed on the console."; break;
    case "hostname": if (!label.test(v.hostname)) return "Use 1–63 letters, numbers or interior hyphens."; break;
    case "timezone": if (v.timezone.length>80 || !/^[\w+-]+(\/[\w+-]+)*$/.test(v.timezone)) return "Enter a time zone such as Australia/Melbourne."; break;
    case "ntp": if (v.ntp.length>253 || !v.ntp.split(".").every(s=>label.test(s))) return "Enter one NTP host or IPv4 address."; break;
    case "username": if (!/^[a-z_][a-zA-Z0-9_-]{0,31}$/.test(v.username) || ["root","nobody"].includes(v.username)) return "Choose a valid administrator name."; break;
    case "password": if (!/^[ -~]{12,128}$/.test(v.password) || !v.password.trim()) return "Use 12 to 128 printable ASCII characters."; break;
    case "repeat": if (!v.repeat || v.password!==v.repeat) return "Passwords do not match."; break;
    case "ssh": if (v.ssh && (v.ssh.length>1024 || !/^(ssh-ed25519|ssh-rsa|ecdsa-sha2-nistp256) [A-Za-z0-9+/=]{32,}( [ -~]*)?$/.test(v.ssh))) return "Enter a single OpenSSH public key."; break;
    case "confirm": if (!plan || plan.name!==v.disk || v.confirm!==v.disk) return "Preview the layout and type the exact disk name."; break;
  }
  if (v.network!=="static") return "";
  if (key==="interface" && !v.interface) return "Choose a network interface.";
  const [addr,prefix]=v.address.split("/");
  const valid=ip(addr) && /^([1-9]|[12]\d|30)$/.test(prefix) && v.address===addr+"/"+prefix;
  const block=2**(32-Number(prefix));
  const usable=s=>ip(s) && !/^(0|127)\./.test(s) && +s.split(".")[0]<224 &&
    numeric(s)%block>0 && numeric(s)%block<block-1;
  if (key==="address" && (!valid || !usable(addr))) return "Enter a usable IPv4 address and a prefix from 1 to 30.";
  if (key==="gateway" && valid && (!usable(v.gateway) || addr===v.gateway ||
      Math.floor(numeric(addr)/block)!==Math.floor(numeric(v.gateway)/block))) return "Choose a different gateway on the same subnet.";
  if (key==="dns" && (!ip(v.dns) || !numeric(v.dns))) return "Enter an IPv4 DNS server.";
  return "";
}

function defaultTimeZones() {
  const fallback = [
    "UTC", "Australia/Melbourne", "Australia/Sydney", "Australia/Brisbane",
    "Australia/Perth", "Australia/Adelaide", "Pacific/Auckland",
    "Asia/Tokyo", "Asia/Singapore", "Asia/Hong_Kong", "Asia/Seoul",
    "Europe/London", "Europe/Dublin", "Europe/Paris", "Europe/Berlin",
    "Europe/Amsterdam", "Europe/Stockholm", "Europe/Zurich",
    "America/New_York", "America/Chicago", "America/Denver",
    "America/Los_Angeles", "America/Toronto", "America/Vancouver",
  ];
  try {
    const supported = Intl.supportedValuesOf?.("timeZone");
    if (Array.isArray(supported) && supported.length) return supported.includes("UTC") ? supported : ["UTC", ...supported];
  } catch {}
  return fallback;
}

function browserTimeZone() {
  try {
    const tz = Intl.DateTimeFormat().resolvedOptions().timeZone;
    if (tz && /^[\w+-]+(\/[\w+-]+)*$/.test(tz)) return tz;
  } catch {}
  return "UTC";
}

function sshBytes(bytes) {
  const out = new Uint8Array(4 + bytes.length);
  new DataView(out.buffer).setUint32(0, bytes.length, false);
  out.set(bytes, 4);
  return out;
}

function concatBytes(...parts) {
  const total = parts.reduce((n, p) => n + p.length, 0);
  const out = new Uint8Array(total);
  let off = 0;
  for (const p of parts) { out.set(p, off); off += p.length; }
  return out;
}

function encodeOpenSshEd25519Public(rawPub, comment) {
  const enc = new TextEncoder();
  const body = concatBytes(sshBytes(enc.encode("ssh-ed25519")), sshBytes(rawPub));
  let bin = "";
  for (const byte of body) bin += String.fromCharCode(byte);
  const safeComment = comment ? " " + comment.replace(/[^\x21-\x7e]/g, "-") : "";
  return "ssh-ed25519 " + btoa(bin) + safeComment;
}

function encodeOpenSshEd25519Private(rawPub, pkcs8, comment) {
  if (rawPub.length !== 32 || pkcs8.length < 48 || pkcs8[14] !== 0x04 || pkcs8[15] !== 0x20) {
    throw Error("Unsupported Ed25519 key encoding");
  }
  const seed = pkcs8.slice(16, 48);
  const enc = new TextEncoder();
  const keyType = enc.encode("ssh-ed25519");
  const safeComment = enc.encode((comment || "").replace(/[^\x20-\x7e]/g, "-"));
  const pubBlob = concatBytes(sshBytes(keyType), sshBytes(rawPub));
  const check = new Uint8Array(4);
  crypto.getRandomValues(check);
  const privRaw = concatBytes(
    check, check,
    sshBytes(keyType),
    sshBytes(rawPub),
    sshBytes(concatBytes(seed, rawPub)),
    sshBytes(safeComment),
  );
  const padLen = (8 - (privRaw.length % 8)) % 8;
  const pad = new Uint8Array(padLen);
  for (let i = 0; i < padLen; i++) pad[i] = i + 1;
  const count = new Uint8Array([0, 0, 0, 1]);
  const magic = enc.encode("openssh-key-v1\0");
  const body = concatBytes(
    magic,
    sshBytes(enc.encode("none")),
    sshBytes(enc.encode("none")),
    sshBytes(new Uint8Array(0)),
    count,
    sshBytes(pubBlob),
    sshBytes(concatBytes(privRaw, pad)),
  );
  let bin = "";
  for (const byte of body) bin += String.fromCharCode(byte);
  const b64 = btoa(bin).match(/.{1,70}/g)?.join("\n") || "";
  return "-----BEGIN OPENSSH PRIVATE KEY-----\n" + b64 + "\n-----END OPENSSH PRIVATE KEY-----\n";
}

function downloadTextFile(name, text) {
  const blob = new Blob([text], {type: "application/octet-stream"});
  const url = URL.createObjectURL(blob);
  const a = el("a");
  a.href = url;
  a.download = name;
  document.body.append(a);
  a.click();
  a.remove();
  setTimeout(() => URL.revokeObjectURL(url), 1000);
}

// Setup secrets live only in this closure. No URL, local storage or job
// payload carries them. Refreshing a running installation resumes its job.
function setupWizard(boot) {
  const box=el("main",null,"setup"), panel=el("section",null,"card nas-panel");
  box.append(buildLoginBackdrop(),panel);
  document.body.replaceChildren(box);
  const titles=["Welcome to Hemlin","System identity","Admin account","Network",
    "Install disk","Data storage","Review and install","Finish and reboot"];
  const data={hostname:"hemlin",timezone:browserTimeZone(),ntp:"pool.ntp.org",username:"admin",network:"dhcp"};
  let step=0, plan=null, busy=false, generation=0;
  function page(title) {
    generation++;
    const heading=el("h1",title), progress=el("ol",null,"setup-steps");
    heading.tabIndex=-1;
    progress.setAttribute("aria-label","Setup progress");
    titles.forEach((name,i)=>{
      const item=el("li",null,i<=step?"filled":"");
      item.setAttribute("aria-label",name);
      if (i===step) item.setAttribute("aria-current","step");
      progress.append(item);
    });
    const brand=el("div",null,"setup-brand");
    brand.append(iconSvg("logo",22),el("strong","Hemlin"),el("span","Step "+(step+1)+" of 8"));
    panel.replaceChildren(brand,progress,heading);
    box.scrollTop=0;
    heading.focus?.({preventScroll:true});
  }
  function finish() {
    step=7;
    page(titles[7]);
    panel.append(note("Installation verified. Remove the USB installer or eject the VM ISO before rebooting. Sign in with your admin password on the installed system."));
    const token=loginField("Setup token","From the boot console","lock","password"), status=note("");
    token.input.autocomplete="off";
    status.setAttribute("role","status");
    if (!data.token) panel.append(token.wrap);
    const reboot=button("Reboot",async()=>{
      if (reboot.disabled) return;
      reboot.disabled=true;
      try {
        await sessionPost("installer/reboot",{token:data.token || token.input.value});
        status.textContent="Reboot requested. Reconnect to the installed host.";
      } catch (e) {
        status.textContent=e.message;
        reboot.disabled=false;
        if (data.token) panel.append(token.wrap);
      } finally {delete data.token;token.input.value="";}
    },"pill primary");
    panel.append(reboot,status);
  }
  async function watch(id) {
    step=6;
    page("Installing Hemlin");
    delete data.password;
    const log=el("pre"),status=note("Checking progress…");
    log.setAttribute("aria-live","polite");
    const bar=el("progress");
    bar.max=8;
    bar.setAttribute("aria-label","Installation steps");
    status.setAttribute("role","status");
    panel.append(bar,log,status);
    async function poll() {
      try {
        const job=(await api("jobs")).jobs.find(j=>j.id===id && j.verb==="run_install");
        if (!job) throw Error("Installation status unavailable.");
        log.textContent=job.output || "Verifying installer media…";
        bar.value=Math.min(7,log.textContent.split("\n").length);
        if (job.state==="done") {finish();return;}
        if (job.state!=="running") {
          delete data.token;
          const help=el("div",null,"log-help");
          help.append(
            el("strong","Where to find full logs: "),
            el("span","On HemVM, check "),
            el("code","~/.hemvm/<vm>/serial.log"),
            el("span"," (or "),
            el("code","hemvm logs"),
            el("span","). On a bare-metal NAS, check the attached monitor or serial console ("),
            el("code","ttyS0"),
            el("span",")."),
          );
          status.textContent="Installation stopped. Review the error above and disk state before trying again.";
          const back=button("Back to setup",()=>{step=4;draw();},"pill ghost");
          panel.append(help,el("div",null,"nas-nav"));
          panel.lastChild.append(back);
          return;
        }
        status.textContent="Keep the system powered on.";
        setTimeout(poll,1000);
      } catch (e) {
        status.replaceChildren(note(e.message),button("Retry status",()=>watch(id)));
      }
    }
    await poll();
  }
  async function draw() {
    page(titles[step]);
    const epoch=generation, fields={}, content=el("div",null,"setup-fields"), status=note("");
    status.setAttribute("role","status");
    const actions=el("div",null,"nas-nav");
    panel.append(content,status,actions);
    const values=()=>Object.fromEntries(Object.entries(fields).map(([k,f])=>[k,f.value || ""]));
    const checks={};
    function add(key,label,placeholder="",type="text") {
      const f=type==="password"?loginField(label,placeholder,"lock",type):field(label,placeholder,type);
      fields[key]=f.input;
      f.input.name=key;
      if (data[key]!=null) f.input.value=data[key];
      f.input.autocomplete=["password","repeat"].includes(key)?"new-password":"off";
      const err=f.err || el("span","","login-field-err");
      if (!f.err) f.wrap.append(err);
      err.id="setup-error-"+key;
      f.input.setAttribute("aria-describedby",err.id);
      f.input.setAttribute("aria-label",label);
      checks[key]=()=>{
        const problem=setupError(key,values(),plan);
        f.input.setAttribute("aria-invalid",String(!!problem));
        f.wrap.classList?.toggle("invalid",!!problem);
        f.wrap.classList?.toggle("valid",!problem && !!f.input.value);
        err.textContent=problem;
        return problem;
      };
      f.input.onblur=checks[key];
      f.input.oninput=()=>{
        checks[key]();
        if (key==="password" && fields.repeat?.value) checks.repeat();
        if (key==="address" && fields.gateway?.value) checks.gateway();
      };
      content.append(f.wrap);
      return f;
    }
    if (step===0) {
      content.append(note((boot.copytoram?"Running from RAM — boot media can be safely removed":"Boot media still in use")+" · "+(boot.boot_source || "Source unknown")));
      if (!boot.worker_connected || !window.isSecureContext) {
        content.append(note(!boot.worker_connected?"Installer worker unavailable. Check ~/.hemvm/<vm>/serial.log (HemVM) or the NAS console (ttyS0).":"Use HTTPS or a localhost port forward to protect setup credentials."),
          button("Check again",()=>location.reload()));
        const preview=button("Explore live preview",()=>{try{sessionStorage.setItem("hemlin.live_preview","1");}catch{}location.reload();},"pill ghost");
        actions.append(preview);
        return;
      }
      add("token","Setup token","16 characters from serial.log or boot console","password");
      content.append(note("Tip: on HemVM, find it in ~/.hemvm/<vm>/serial.log. On bare metal, check the attached screen or ttyS0."));
      const preview=button("Explore live preview",()=>{try{sessionStorage.setItem("hemlin.live_preview","1");}catch{}location.reload();},"pill ghost");
      actions.append(preview);
    } else if (step===1) {
      add("hostname","Hostname");
      const tz=add("timezone","Time zone","Australia/Melbourne");
      const listId="hemlin-tz-list";
      const dl=el("datalist");
      dl.id=listId;
      for (const z of defaultTimeZones()) {
        const opt=el("option");
        opt.value=z;
        dl.append(opt);
      }
      tz.input.setAttribute("list",listId);
      content.append(dl);
      add("ntp","NTP server");
    } else if (step===2) {
      add("username","Portal administrator");
      add("password","Password","At least 12 printable characters","password");
      add("repeat","Confirm password","","password");
      const sshField=add("ssh","SSH public key (optional)","ssh-ed25519 …");
      sshField.input.required=false;
      const tools=el("div",null,"ssh-tools");
      const sshNote=note("Leave blank for portal-only access, or paste / generate / upload an OpenSSH public key.");
      const genBtn=button("Generate Ed25519 key",async()=>{
        if (!window.crypto?.subtle?.generateKey) {
          sshNote.textContent="Browser cannot generate Ed25519 keys here. Use the ssh-keygen command button or upload a .pub file.";
          return;
        }
        try {
          const pair=await crypto.subtle.generateKey({name:"Ed25519"},true,["sign","verify"]);
          const rawPub=new Uint8Array(await crypto.subtle.exportKey("raw",pair.publicKey));
          const pkcs8=new Uint8Array(await crypto.subtle.exportKey("pkcs8",pair.privateKey));
          const comment=(fields.username?.value || data.username || "admin")+"@"+(data.hostname || "hemlin");
          const pubLine=encodeOpenSshEd25519Public(rawPub,comment);
          sshField.input.value=pubLine;
          checks.ssh();
          const fname="hemlin-"+(data.hostname || "nas")+"-ed25519";
          downloadTextFile(fname,encodeOpenSshEd25519Private(rawPub,pkcs8,comment));
          sshNote.textContent="Generated key pair and downloaded "+fname+" (run chmod 600 "+fname+" before ssh -i).";
        } catch (err) {
          sshNote.textContent="Ed25519 generation unavailable in this browser ("+err.message+"). Use Copy ssh-keygen command or Upload .pub.";
        }
      },"pill sm ghost");
      const fileInput=el("input");
      fileInput.type="file";
      fileInput.accept=".pub,text/plain";
      fileInput.hidden=true;
      fileInput.onchange=async()=>{
        const file=fileInput.files?.[0];
        if (!file) return;
        const text=(await file.text()).trim().split(/\r?\n/)[0] || "";
        sshField.input.value=text;
        checks.ssh();
        sshNote.textContent="Loaded "+file.name+".";
        fileInput.value="";
      };
      const upBtn=button("Upload .pub",()=>fileInput.click(),"pill sm ghost");
      const copyBtn=button("Copy ssh-keygen",async()=>{
        const cmd='ssh-keygen -t ed25519 -C "'+(fields.username?.value || data.username || "admin")+'@'+(data.hostname || "hemlin")+'"';
        try {
          await navigator.clipboard.writeText(cmd);
          sshNote.textContent="Copied: "+cmd;
        } catch {
          sshNote.textContent="Run: "+cmd;
        }
      },"pill sm ghost");
      tools.append(genBtn,upBtn,copyBtn,fileInput);
      content.append(tools,sshNote);
    } else if (step===3) {
      content.append(table(["Interface","Current IPv4"],boot.interfaces.map(i=>[i.name,i.address || "No lease"])));
      const mode=add("network","Address assignment",["dhcp","static"]).input;
      const settings=[add("interface","Interface",boot.interfaces.map(i=>i.name)),
        add("address","IPv4 / prefix","192.168.1.20/24"),add("gateway","Gateway","192.168.1.1"),add("dns","DNS server","192.168.1.1")];
      mode.onchange=()=>settings.forEach(f=>{f.wrap.hidden=f.input.disabled=mode.value!=="static";});
      mode.onchange();
    } else if (step===4) {
      plan=null;
      delete data.confirm;
      status.textContent="Checking disks…";
      try {
        const disks=await api("installer/disks");
        if (generation!==epoch) return;
        status.textContent="";
        const eligible=disks.filter(d=>d.eligible).map(d=>d.name);
        if (!eligible.length) {
          content.append(table(["Disk","Size","Model","Transport","Status"],disks.map(d=>
            [d.name,bytes(d.size_bytes),d.model || d.serial || "—",d.transport || "—",(d.reason || "unavailable").replaceAll("_"," ")]),disks.length,()=>"warn"));
          throw Error("No eligible blank disk. Existing data cannot be wiped here.");
        }
        if (!eligible.includes(data.disk)) data.disk=eligible[0];
        const tbl=table(["Disk","Size","Model / ID","Transport","Status"],disks.map(d=>
          [d.name,bytes(d.size_bytes),[d.model,d.serial || d.by_id].filter(Boolean).join(" · ") || "—",d.transport || "—",d.eligible?"Ready":(d.reason || "unavailable").replaceAll("_"," ")]),disks.length,
          reason=>reason==="Ready"?"ok":"warn");
        const disk=add("disk","Target disk",eligible).input;
        disk.closest?.("label")?.setAttribute("hidden","");
        const preview=el("div");
        const confirmField=add("confirm","Type the exact disk name to confirm","");
        const confirm=confirmField.input;
        let attempt=0;
        const tbody=tbl.querySelector?.("tbody") || tbl.children?.find(c=>(c.tag || c.tagName)?.toUpperCase()==="TBODY");
        const rows=tbl.querySelectorAll?[...tbl.querySelectorAll("tbody tr")]:(tbody?.children || []);
        const markSelected=()=>{
          rows.forEach((tr,i)=>{
            const d=disks[i];
            if (!d) return;
            tr.classList?.add("disk-row");
            if (!d.eligible) tr.classList?.add("disabled");
            tr.classList?.toggle("selected",d.name===disk.value);
          });
        };
        const loadPreview=async()=>{
          const target=disk.value;
          plan=null;
          confirm.value="";
          confirm.placeholder=target;
          preview.replaceChildren();
          const request=++attempt;
          markSelected();
          status.textContent="Loading GPT layout for "+target+"…";
          try {
            const result=await sessionPost("installer/plan",{disk:target});
            if (generation!==epoch || request!==attempt) return;
            if (result.diskseq!==disks.find(d=>d.name===target)?.diskseq)
              throw Error("Disk changed. Refresh the disk list before continuing.");
            if (result.verified!==true || result.name!==target || result.label!=="gpt" ||
                typeof result.diskseq!=="string" || !/^\d{1,20}$/.test(result.diskseq) ||
                !Array.isArray(result.partitions) || result.partitions.length!==4 ||
                result.partitions.some((p,i)=>p.name!=="HEMLIN-"+["EFI","A","B","STATE"][i] ||
                  !Number.isSafeInteger(p.size_bytes) || p.size_bytes<=0))
              throw Error("Unverified disk layout.");
            const layout=el("div",null,"setup-layout");
            layout.setAttribute("aria-hidden","true");
            for (const p of result.partitions) {
              const segment=el("span");
              segment.style.flexGrow=String(p.size_bytes);
              layout.append(segment);
            }
            preview.replaceChildren(note("SHA-256 verified · GPT layout for "+target),layout,
              table(["Partition","Start","Size"],result.partitions.map(p=>[p.name,bytes(p.start_byte),bytes(p.size_bytes)])));
            plan=result;
            status.textContent="";
          } catch (e) {if (generation===epoch && request===attempt) status.textContent=e.message;}
        };
        rows.forEach((tr,i)=>{
          const d=disks[i];
          if (!d?.eligible) return;
          tr.tabIndex=0;
          const choose=()=>{
            if (disk.value===d.name && plan) return;
            disk.value=d.name;
            loadPreview();
          };
          tr.onclick=choose;
          tr.onkeydown=e=>{
            if (e.key==="Enter" || e.key===" ") { e.preventDefault(); choose(); }
          };
        });
        disk.onchange=loadPreview;
        const rowTools=el("div",null,"ssh-tools");
        rowTools.append(button("Preview layout",loadPreview,"pill sm ghost"),button("Refresh disks",draw,"pill sm ghost"));
        content.replaceChildren(tbl,preview,disk.closest?.("label") || disk,confirmField.wrap,rowTools);
        await loadPreview();
      } catch (e) {
        status.textContent=e.message;
        actions.append(button("Back",()=>{step--;draw();}),button("Refresh disks",draw));
        return;
      }
    } else if (step===5) {
      content.append(note("Additional disks will be left untouched. Configure data volumes in Storage after reboot."));
    } else {
      content.append(table(["Setting","Selection"],[
        ["Host",data.hostname],["Time",data.timezone+" · "+data.ntp],["Administrator",data.username],
        ["SSH key",data.ssh?"Enrol shared key":"None"],["Network",data.network==="dhcp"?"DHCP":[data.interface,data.address,data.gateway,data.dns].join(" · ")],
        ["Partition",data.disk+" · "+bytes(plan.size_bytes)],["Other disks","Unchanged"]]));
      content.append(note("Hemlin checks the entire disk for existing data before writing the partition table and both system slots. Large disks can take hours. Keep the computer powered on."));
    }
    const back=button("Back",()=>{if (!busy) {step--;draw();}});
    if (step) actions.append(back);
    const next=button(step===6?"Install on "+data.disk:step===5?"Skip data storage":"Continue",async()=>{
      if (busy || generation!==epoch) return;
      const v=values();
      for (const key of Object.keys(fields)) {
        if (checks[key]()) {fields[key].focus?.();return;}
      }
      delete v.repeat;
      if (v.network==="dhcp") v.interface=v.address=v.gateway=v.dns="";
      if (step===4) v.diskseq=plan.diskseq;
      Object.assign(data,v);
      if (step<6) {step++;return draw();}
      busy=next.disabled=back.disabled=true;
      status.textContent="Checking target and media…";
      try {
        const result=await sessionPost("installer/install",data);
        if (!Number.isInteger(result.id)) throw Error("Missing installation job.");
        return watch(result.id);
      } catch (e) {
        if (e.status===400 || e.status===403 || e.status===409) {
          if (e.status===403) {
            delete data.token;delete data.password;step=0;await draw();panel.append(note(e.message));
          } else if (e.status===409) {
            step=4;await draw();panel.append(note(e.message));
          } else status.textContent=e.message;
          busy=next.disabled=back.disabled=false;
        } else {
          delete data.password;
          delete data.token;
          status.replaceChildren(note("Outcome unknown. Check status before retrying."),button("Check status",()=>location.reload()));
        }
      }
    },"pill primary");
    actions.append(next);
    content.onkeydown=e=>{
      if (e.key==="Enter" && !e.isComposing && e.target.tagName==="INPUT") {
        e.preventDefault();
        next.click();
      }
    };
  }
  if (!window.isSecureContext || !boot.worker_connected) draw();
  else if (boot.completed) finish();
  else if (boot.job_id) watch(boot.job_id);
  else draw();
}

// blood-dom shares a single Wasm instance for connected islands with the
// same hashed URL. Keep visited stages connected (one per static route) so
// its MutationObserver never closes a handle on a sidebar transition.
function softRouter(stage, mount) {
  const rail=document.querySelector(".rail");
  if (!rail || !stage || !window.history?.pushState) return;
  const path=url=>url.pathname==="/"?"/portal/":url.pathname.replace(/\/(index\.html)?$/,"")+"/";
  const views=new Map([[path(location),stage]]);
  const stale=new Set();
  window.addEventListener("hemlin-change",()=>{
    for (const key of views.keys()) if (key!=="/portal/") stale.add(key);
    if (stage.refreshRoute && path(location)==="/portal/manage/") stage.dirty=true;
  });
  let ticket=0;
  const highlight=url=>{
    const links=rail.querySelectorAll(".rail-nav a");
    const match=[...links].find(a=>a.hash && a.hash===url.hash && path(a)===path(url));
    for (const a of links) {
      const on=match?a===match:!a.hash && path(a)===path(url);
      a.classList.toggle("on",on);
      if (on) a.setAttribute("aria-current","page");
      else a.removeAttribute("aria-current");
    }
  };
  async function go(url,push) {
    const request=++ticket, key=path(url);
    let next=stale.has(key) && views.get(key)!==stage?null:views.get(key);
    try {
      if (!next) {
        const response=await fetch(key,{cache:"no-store",mode:"same-origin",redirect:"error"});
        if (!response.ok) throw Error("Page unavailable");
        const doc=new DOMParser().parseFromString(await response.text(),"text/html");
        if (request!==ticket) return;
        next=doc.querySelector("main.stage");
        if (!next?.querySelector("[data-nas]")) throw Error("Missing portal stage");
        // /manage/ has no island of its own on a direct load.
        const selector='script[src^="/portal/assets/blood-dom."]';
        const runtime=doc.querySelector(selector);
        if (runtime && !document.querySelector(selector)) {
          const script=el("script");
          script.type="module";
          script.src=runtime.getAttribute("src");
          document.head.append(script);
        }
      }
      if (push) history.pushState(null,"",url.href);
      if (stage!==next) {
        stage.hidden=true;
        stage=next;
        stage.hidden=false;
        if (views.get(key)!==stage) {
          const old=views.get(key);
          stale.delete(key);
          views.set(key,stage);
          document.body.append(stage);
          mount(stage.querySelector("[data-nas]"));
          old?.disposeRoute?.();
          old?.remove();
        }
        stage.querySelector("h2")?.focus({preventScroll:true});
      }
      highlight(url);
      stage.refreshRoute?.();
      const heading=stage.querySelector("h2")?.textContent;
      if (heading) document.title=heading+" · Hemlin";
    } catch {
      if (request===ticket) location.assign(url.href);
    }
  }
  rail.addEventListener("click",event=>{
    const a=event.target.closest("a[href]");
    if (!a || event.defaultPrevented || event.button!==0 || event.altKey || event.metaKey ||
        event.ctrlKey || event.shiftKey || a.target || a.hasAttribute("download") ||
        a.origin!==location.origin || !/^\/portal\/((manage|disks|shares|users|inventory|jobs)\/)?$/.test(a.pathname)) return;
    event.preventDefault();
    return go(new URL(a.href),a.href!==location.href);
  });
  window.addEventListener("popstate",()=>go(new URL(location.href),false));
  window.addEventListener("hashchange",()=>highlight(location));
  window.addEventListener("pageshow",e=>{if (e.persisted) location.reload();});
  highlight(location);
}

function shareSystemReads() {
  const send=window.fetch.bind(window);
  let snapshot, at=0;
  window.fetch=async (url,opts={})=>{
    if (typeof url!=="string" || !url.startsWith("/api/")) return send(url,opts);
    if (opts.method && opts.method!=="GET") {
      snapshot=null;
      try {
        const response=await send(url,opts);
        if (response.ok) window.dispatchEvent?.(new Event("hemlin-change"));
        return response;
      } finally {snapshot=null;}
    }
    if (url!=="/api/system") {
      const response=await send(url,opts);
      if (response.status===401 || url==="/api/session") snapshot=null;
      return response;
    }
    if (!snapshot || Date.now()-at>=3000) {
      at=Date.now();
      snapshot=send(url,opts);
    }
    const pending=snapshot;
    try {
      const response=await pending;
      if (!response.ok && snapshot===pending) snapshot=null;
      return response.clone();
    } catch (e) {
      if (snapshot===pending) snapshot=null;
      throw e;
    }
  };
}

async function init() {
  document.documentElement?.classList.add("js");
  const boot=await api("installer/status").catch(()=>api("health").catch(()=>null));
  let previewMode=false;
  try { previewMode=sessionStorage.getItem("hemlin.live_preview")==="1"; } catch {}
  if (boot?.mode==="installer" && boot.installed===false) {
    if (!previewMode) {setupWizard(boot);return;}
    const banner=el("div",null,"preview-banner");
    banner.append(
      el("span","Live preview — running from "+(boot.copytoram?"RAM":"boot media")+"; changes are not saved."),
      button("Resume setup",()=>{try{sessionStorage.removeItem("hemlin.live_preview");}catch{}location.reload();},"pill sm primary"),
    );
    document.querySelector("main.stage")?.prepend(banner);
  }
  session=await api("session");
  if (screen==="login") {signIn(!session.required);return;}
  if (session.required) {
    if (!session.name) {signIn(false);return;}
    signedIn();
  } else {
    renderSessionChrome();
    protectIslandWrites();
  }
  shareSystemReads();
  const mount=node=>mountPanel(node).catch(e=>node.append(note("NAS information unavailable. "+e.message)));
  softRouter(document.querySelector("main.stage"),mount);
  await mount(root);
}
init().catch(e=>root.append(note("NAS information unavailable. "+e.message),button("Retry connection",()=>location.reload())));
