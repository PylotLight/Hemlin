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
const note = text => el("p", text, "policy");
const button = (text, run) => {
  const b = el("button", text, "pill sm");
  b.type = "button";
  b.onclick = run;
  return b;
};
function card(title) {
  const section = el("section", null, "card nas-panel");
  section.append(el("h3", title));
  root.append(section);
  return section;
}
async function api(path, options) {
  const response = await fetch("/api/" + path, {cache:"no-store", ...options});
  const result = await response.json();
  if (!response.ok) throw Error(result.error || "Host request failed");
  return result;
}
const report = async name => (await api("nas/" + name)).output;
const bytes = n => {
  if (n == null || !Number.isFinite(+n)) return "—";
  let i = 0;
  while (n >= 1024 && i < 5) { n /= 1024; i++; }
  return Number(n).toFixed(i ? 1 : 0) + " " + ["B","KiB","MiB","GiB","TiB","PiB"][i];
};
function table(labels, rows) {
  if (!rows.length) return note("No entries reported.");
  const wrap = el("div", null, "nas-table");
  const t = el("table"), tr = el("tr");
  for (const label of labels) tr.append(el("th", label));
  t.append(tr);
  for (const row of rows) {
    const line = el("tr");
    for (const cell of row) line.append(el("td", cell ?? "—"));
    t.append(line);
  }
  wrap.append(t);
  return wrap;
}
async function load(section, render) {
  const slot = el("div","Reading host…");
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
function signIn() {
  const panel=el("main",null,"card nas-panel nas-login");
  panel.append(el("h2","Sign in to Hemlin"));
  document.body.replaceChildren(panel);
  if (!window.isSecureContext) {panel.append(note("Open through HTTPS or localhost to sign in."));return;}
  const form=el("form",null,"rowform");
  const name=field("Account","Operator name"),secret=field("Access key","Private access key","password");
  const code=field("Authenticator code","Six digits");
  name.input.autocomplete="username";
  secret.input.autocomplete="current-password";
  code.input.autocomplete="one-time-code";
  code.input.inputMode="numeric";
  code.input.pattern="[0-9]{6}";
  const submit=el("button","Sign in","pill primary"),status=note("");
  status.setAttribute("role","status");
  form.append(name.wrap,secret.wrap,code.wrap,submit);
  panel.append(form,status);
  form.onsubmit=async e=>{
    e.preventDefault();
    submit.disabled=true;
    try {
      await sessionPost("login",{name:name.input.value,secret:secret.input.value,code:code.input.value});
      if (!(await api("session")).name) throw Error("Session cookie unavailable. Check HTTPS and browser settings.");
      location.reload();
    } catch (err) {status.textContent=err.message;}
    finally {secret.input.value=code.input.value="";submit.disabled=false;}
  };
}
function signedIn() {
  const send=window.fetch.bind(window);
  window.fetch=async (url,opts={})=>{
    if (typeof url!=="string" || !url.startsWith("/api/")) return send(url,opts);
    const headers=new Headers(opts.headers);
    if (opts.method && opts.method!=="GET") headers.set("X-Hemlin","1");
    const response=await send(url,{...opts,headers,mode:"same-origin",redirect:"error"});
    if (response.status===401) location.reload();
    return response;
  };
  const bar=document.querySelector(".topbar");
  bar.append(el("span",session.name+" · "+session.role),button("Sign out",async()=>{
    try {await sessionPost("logout");location.reload();}
    catch {bar.append(note("Sign-out failed. Retry."));}
  }));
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
function action(panel, label, op, target, value, explanation) {
  if (!caps.admin || !window.isSecureContext) return;
  if (!["permission","import","config-backup","config-restore"].includes(op) && (caps.worker==="disconnected" ||
      (caps.worker==="connected" && !caps.actions.split(",").includes(op)))) return;
  const form = el("form", null, "rowform");
  const controls = [target,value].filter(v => typeof v !== "string");
  for (const c of controls) form.append(...(c.fields || [c]).map(x=>x.wrap));
  const submit = el("button",label,"pill primary");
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
    const details = op === "password" ? "" : argument ? " · "+argument :
      op === "permission" ? " · Any authenticated user" : "";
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
    p.append(note("Approved device · "+caps.disk));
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
    p.append(note("Approved filesystem · "+caps.volume));
    action(p,"Mount read-only","mount",caps.volume,"","Mount with execution and device files disabled.");
    action(p,"Unmount","unmount",caps.volume,"","Clients may lose access. Busy mounts will be refused.");
  }
  const h=card("SMART health and temperature");
  if (caps.tools.smartctl) load(h,async()=>table(["Disk","Model","Size","SMART","Temperature"],await smart()));
  else h.append(note("smartctl unavailable. No disk health readings."));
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
  form.append(el("button","Browse snapshot","pill primary"));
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
      if (data.partial) output.append(note("Partial listing · up to 256 entries."));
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
    const recovery=card("Recovery · "+caps.recovery);
    load(recovery,async()=>{
      const row=lines(await report("retention")).find(x=>x[0]===caps.recovery);
      if (!row) return note("Recovery dataset unavailable.");
      action(recovery,"Save retention policy","retention",caps.recovery,field("Keep newest","2–365","number"),
        "Save the number of managed snapshots to retain. Run rotation separately.");
      if (/^\d+$/.test(row[1])) action(recovery,"Rotate snapshots","rotate",caps.recovery,row[1],
        "Take a managed snapshot, then permanently delete older Hemlin snapshots beyond the saved count. Held snapshots can block rotation.");
      return note("Mounted: "+row[2]+" · Keep: "+row[1]+" · Manual rotation");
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
    const view=el("div"),filter=field("Find snapshots","Dataset or snapshot"),results=el("div");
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
      p.append(note("Approved profile · "+caps.connection+" · Changes take effect on next activation."));
      action(p,"Save static IPv4","ipv4",caps.connection,field("Address/prefix,gateway","192.168.1.5/24,192.168.1.1"),
        "Replace IPv4 addressing and gateway. Verify console access before changing the management address.");
      action(p,"Use DHCP","dhcp",caps.connection,"","Clear static IPv4 addresses and gateway. The management address may change.");
    }
  }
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
  s.append(note("Group restrictions apply to SMB only. Filesystem permissions still apply. NFS access is unchanged."));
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

function configuration() {
  const p=card("Portal configuration");
  p.append(note("The host keeps one local backup of managed users, volumes and share settings. File contents and credentials are separate."));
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
  function add(id,title) {
    const panel=card(title),controls=el("div",null,"nas-move");
    const grip=el("span","⠿","nas-grip");
    grip.title="Drag "+title;
    grip.draggable=true;
    grip.ondragstart=e=>{dragged=id;e.dataTransfer.setData("text/plain",id);};
    grip.ondragend=()=>{dragged=null;};
    panel.ondragover=e=>{if (dragged) e.preventDefault();};
    panel.ondrop=e=>{e.preventDefault();move(dragged,order.indexOf(id));dragged=null;};
    controls.append(grip);
    for (const [symbol,direction,delta] of [["↑","up",-1],["↓","down",1]]) {
      const b=button(symbol,()=>{move(id,order.indexOf(id)+delta);b.focus?.();});
      b.setAttribute("aria-label","Move "+title+" "+direction);
      controls.append(b);
    }
    panel.append(controls);
    panels.set(id,panel);
    return panel;
  }
  return {add,arrange};
}
function monitor() {
  const {add,arrange}=widgets();
  const p=add("history","Performance history");
  const chart=el("div",null,"nas-charts"), legend=note("");
  const ranges=el("div",null,"nas-nav");
  const choices=new Map();
  let minutes=15,persistent=false;
  for (const m of [5,15,60]) {
    const b=button(m===60?"1 hour":m+" min",()=>{minutes=m;render();});
    choices.set(m,b);ranges.append(b);
  }
  p.append(ranges,chart,legend);
  const alerts=add("alerts","Notifications");
  const list=el("div");
  list.setAttribute("role","status");
  alerts.append(list);
  function slot(id,title) {
    const output=el("div","Reading host…");
    add(id,title).append(output);
    return output;
  }
  const drives=slot("drives","Drive health"),hardware=slot("hardware","Hardware");
  const pools=caps.tools.zpool && slot("pools","ZFS topology and allocation");
  const clients=caps.tools.smbstatus && slot("clients","SMB sessions");
  const services=caps.tools.systemctl && slot("services","Service resources");
  const events=slot("events","Recent jobs");
  arrange();
  let enabled=false, previous=new Set(), samples=[], health=[], healthTime=0;
  if ("Notification" in window && window.isSecureContext) {
    const b=button("Notify while this dashboard is open",async()=>{
      enabled=!enabled && await Notification.requestPermission()==="granted";
      b.textContent=enabled?"Turn off desktop alerts":"Enable desktop alerts";
      if (enabled) previous.clear();
    });
    alerts.append(b);
  }
  function graph(rows,label,key,format,ceiling) {
    const box=el("div",null,"nas-graph");
    const last=rows.at(-1)?.[key];
    const scale=ceiling || Math.max(1,...rows.map(s=>s[key]??0));
    box.append(el("strong",label+" · "+(last==null?"—":format(last))));
    const bars=el("div",null,"nas-bars");
    // Keep gaps visible and bound the DOM even in the one-hour view.
    const span=minutes*60000,end=rows.at(-1)?.time || Date.now();
    const width=minutes===5?30:90, buckets=Array(width).fill(null);
    for (const sample of rows) {
      const i=width-1-Math.floor((end-sample.time)*width/span);
      if (i>=0 && i<width && sample[key]!=null && (buckets[i]?.[key]??-1)<sample[key]) buckets[i]=sample;
    }
    for (const sample of buckets) {
      const bar=el("i");
      bar.style.height=!sample?"0":Math.min(100,Math.max(1,sample[key]*100/scale))+"%";
      bar.title=sample?new Date(sample.time).toLocaleTimeString()+" · "+format(sample[key]):"No sample";
      bars.append(bar);
    }
    box.append(bars);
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
    legend.textContent=(persistent?"Saved on host":"In memory")+" · "+new Date(rows[0].time).toLocaleTimeString()+
      " – "+new Date(end).toLocaleTimeString()+" · Peak per bar, rates scaled independently. Gaps indicate missing counters.";
  }
  async function refreshHealth() {
    health=[];
    if (caps.tools.lsblk && caps.tools.smartctl) {
      try {
        const cards=[];
        for (const [disk,model,size,state,temp] of await smart()) {
          const item=el("div",null,"nas-drive");
          const hot=parseFloat(temp)>=55;
          item.append(el("strong",disk+" · "+(model||size)),el("span",size),
            el("span",state+" · "+temp,"chip "+(state==="passed" && !hot?"ok":"warn")));
          cards.push(item);
          if (state!=="passed") health.push(disk+" · SMART "+state);
          if (hot) health.push(disk+" · "+temp);
        }
        drives.replaceChildren(...(cards.length?cards:[note("No whole disks reported.")]));
      } catch {health.push("SMART scan unavailable");drives.replaceChildren(note("SMART scan unavailable."));}
    } else drives.replaceChildren(note("Drive health requires lsblk and smartctl."));
    if (pools) {
      try {
        const rows=lines(await report("pools"));
        for (const row of rows) if (row[4]!=="ONLINE") health.push(row[0]+" · "+row[4]);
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
          last.temp==null?"—":last.temp/1000+" °C",last.fan==null?"—":last.fan+" RPM"]]));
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
      list.replaceChildren(...(issues.length?issues:["No active alerts from available checks."]).map(note));
      list.className=issues.length?"nas-warn":"";
      if (enabled) for (const issue of issues) if (!previous.has(issue)) new Notification("Hemlin · "+system.host,{body:issue});
      previous=new Set(issues);
    } catch {list.replaceChildren(note("Monitoring interrupted. Retrying in 10 seconds."));}
    finally {setTimeout(poll,10000);}
  }
  poll();
}
async function init() {
  session=await api("session");
  if (session.required) {
    if (!session.name) {signIn();return;}
    signedIn();
  } else if (["users","shares","disks","jobs"].includes(screen)) protectIslandWrites();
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
  caps=await api("nas/capabilities");
  if (screen==="overview") {monitor();return;}
  if (screen==="inventory" || screen==="disks") {storage();return;}
  if (screen==="users" || screen==="shares") {await access();return;}
  const nav=el("nav",null,"nas-nav");
  nav.setAttribute("aria-label","Host sections");
  root.append(nav);
  const sections={Storage:storage,ZFS:zfs,Network:network,Access:access,Configuration:configuration};
  function show() {
    const active=Object.hasOwn(sections,location.hash.slice(1))?location.hash.slice(1):"Storage";
    root.replaceChildren(nav);
    if (caps.admin) root.append(note(caps.worker==="connected"?"Privileged worker connected · Host policy enforced":
      caps.worker==="disconnected"?"Worker disconnected · Check host logs":"Local mode · Actions run with the portal account’s permissions"));
    nav.replaceChildren();
    for (const key of Object.keys(sections)) {
      const link=el("a",key,"pill");
      link.href="#"+key;
      if (key===active) link.setAttribute("aria-current","page");
      nav.append(link);
    }
    if (!caps.admin || !window.isSecureContext) root.append(note(!caps.admin?
      "Monitoring only. Host actions require the NAS profile and administrator access.":"Open through HTTPS or localhost to manage this host."));
    Promise.resolve(sections[active]()).catch(e=>root.append(note(e.message)));
  }
  window.addEventListener("hashchange",show);
  show();
}
init().catch(e=>root.append(note("NAS information unavailable. "+e.message)));
