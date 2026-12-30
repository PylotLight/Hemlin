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

// Exercise the shipped module with a small DOM and fixture host. No browser
// permissions, desktop notifications or system commands are needed.
async function nasPanel(screen, hash, admin = true, session={required:false}, generations, logs, installer) {
  const page = readFileSync(new URL("../web/portal/manage/index.html", import.meta.url), "utf8");
  const path = page.match(/src="(\/portal\/assets\/nas\.[a-f0-9]+\.js)"/)[1];
  const script = readFileSync(new URL("../web" + path, import.meta.url), "utf8");
  expect(script).toBe(readFileSync(new URL("../web/blood/nas.js", import.meta.url), "utf8"));
  class Element {
    children = [];
    style = {};
    dataset = {nas:screen};
    textContent = "";
    constructor(tag) {this.tag=tag;}
    append(...items) {this.children.push(...items);}
    replaceChildren(...items) {this.children=items;}
    add(item) {if (!this.children.length) this.value=item.value; this.append(item);}
    setAttribute(name,v) {this[name]=v;}
    focus() {this.focused=true;}
    removeAttribute(name) {delete this[name];}
    showModal() {}
    close() {this.onclose?.();}
    remove() {}
    all() {return [this,...this.children.flatMap(c=>c instanceof Element?c.all():[])];}
    text() {return this.all().map(c=>c.textContent).join(" ");}
  }
  const root=new Element("main"), body=new Element("body"), actions=[];
  const reports={
    session,
    generations,
    "nas/capabilities":{admin,accounts:true,tools:{zpool:true,zfs:true,smartctl:true,lsblk:true,
      ip:true,nmcli:true,systemctl:true,gpasswd:true,smbpasswd:true,setfacl:true,smbstatus:true},pool:"tank",connection:"lan",
      recovery:"tank/photos",browse:true},
    "nas/pools":{output:"tank\t100\t20\t80\tONLINE\n"},
    "nas/datasets":{output:"tank/photos\t42\t58\t/photos\n"},
    "nas/snapshots":{output:"tank/photos@before\t10\t1\t18446744073709551612\t0\t-\n"},
    "nas/retention":{output:"tank/photos\t7\tno\n"},
    "nas/scrubs":{output:"scrub in progress"},
    "nas/clients":{output:"photos 42 laptop"},
    "nas/history":{persistent:true,samples:[
      {time:1000,cpu:70,rx:3072,read:8192,iops:15,arc:2048},
      {time:601000,cpu:37,rx:2048,read:4096,iops:8,fan:1500,temp:39400}
    ]},
    jobs:{jobs:[{id:7,verb:"replicate",state:"done",ms:21}]},
    "nas/storage":{output:JSON.stringify({blockdevices:[{name:"sda",size:1024,fstype:"ext4"}]})},
    "nas/network":{output:'[{"ifname":"eth0","addr_info":[]}]'},
    "nas/routes":{output:"[]"}, "nas/connections":{output:"lan:ethernet:eth0"},
    "nas/services":{output:"Id=smbd.service\nLoadState=loaded\nActiveState=active"},
    "nas/groups":{groups:[{name:"nas_team",members:"alice"}]},
    users:{users:[{name:"alice",exists:true,uid:1001}]},
    shares:{shares:[{name:"photos",ready:true,smb_group:"nas_team"}]},
    inventory:{devices:[{name:"sda",type:"disk"}]},
    "nas/smart/sda":{health:"passed",temperature:57},
    system:{host:"nas",mem_total:100,mem_avail:24,cpu_percent:37},
    disks:{disks:[{name:"data",mounted:true,used_percent:93}]},
  };
  async function fetch(url,opts) {
    if (installer) return installer(url,opts);
    if (url.startsWith("/api/logs?") && logs) return logs(url,opts);
    if (opts?.method==="POST") {
      actions.push(opts);
      return {ok:true,json:async()=>({state:"done"})};
    }
    const data=reports[url.slice(5)];
    if (!data) throw Error(url);
    return {ok:true,json:async()=>data};
  }
  const window={isSecureContext:installer?.secure!==false,addEventListener(){},fetch};
  const document={body,querySelector:()=>root,createElement:tag=>new Element(tag)};
  function Option(label,value) {this.label=label;this.value=value;}
  const prefs=new Map();
  const localStorage={getItem:k=>prefs.get(k),setItem:(k,v)=>prefs.set(k,v)};
  const timers=[];
  runInNewContext(script,{document,window,location:{hash},Option,fetch,TextEncoder,localStorage,setTimeout:fn=>timers.push(fn)});
  await Bun.sleep(0);
  return {root,body,actions,prefs,timers};
}

const live={mode:"installer",installed:false,copytoram:true,boot_source:"/dev/sr0",worker_connected:true,
  interfaces:[{name:"eth0",address:"192.168.1.20"}]};
const wizard=(boot,reply)=>nasPanel("overview","",true,undefined,undefined,undefined,(url,opts)=>
  url==="/api/installer/status" ? Response.json(boot) : reply(url,opts));

test("installer follows verified layout, confirmation, job and reboot with ephemeral credentials",async()=>{
  const calls=[];
  let planCount=0, poll=0;
  const {body,prefs,timers}=await wizard(live,(url,opts)=>{
    const input=opts.body && JSON.parse(opts.body);
    calls.push([url,input]);
    if (opts.body) expect(opts.headers["X-Hemlin"]).toBe("1");
    switch (url) {
      case "/api/installer/disks":return Response.json([{name:"vda",diskseq:"42",eligible:true,model:"<img onerror=bad>"},{name:"sda",eligible:false,reason:"boot_media"}]);
      case "/api/installer/plan":
        if (!planCount++) return Response.json({error:"Media changed"},{status:409});
        return Response.json({verified:true,name:"vda",diskseq:"42",label:"gpt",size_bytes:2147483648,
          partitions:["EFI","A","B","STATE"].map((name,i)=>({name:"HEMLIN-"+name,size_bytes:536870912,start_byte:1048576+i*536870912}))});
      case "/api/installer/install":return Response.json({id:5,state:"running"});
      case "/api/jobs":return Response.json({jobs:[{verb:"run_install",state:poll++?"done":"running",id:5,output:"Flashing A"}]});
      case "/api/installer/reboot":return Response.json({rebooting:true});
      default: throw Error(url);
    }
  });
  const set=(name,value)=>{body.all().find(n=>n.name===name).value=value;};
  const click=async(text="Continue")=>{
    const b=body.all().find(n=>n.tag==="button"&&n.textContent===text);
    expect(b?.disabled).not.toBe(true);
    await b.onclick();
  };
  expect(body.text()).toContain("Running from RAM");
  expect(body.all().find(n=>n.tag==="ol").children).toHaveLength(8);
  expect(body.all().find(n=>n["aria-current"]==="step")["aria-label"]).toBe("Welcome to Hemlin");
  expect(body.text()).toContain("/dev/sr0");
  await click();
  expect(body.text()).toContain("Enter the setup token");
  const token="1234567890abcdef",pw="not-a-real-password";
  set("token",token); await click();
  set("hostname","cedar");set("ntp","bad..example");await click();
  expect(body.all().find(n=>n.name==="ntp")).toMatchObject({"aria-invalid":"true",focused:true});
  set("ntp","pool.ntp.org");await click();
  await click("Back");
  expect(body.all().find(n=>n.name==="hostname").value).toBe("cedar");
  await click();
  const eye=body.all().find(n=>n["aria-label"]==="Show password");
  eye.onclick();
  expect(body.all().find(n=>n.name==="password").type).toBe("text");
  expect(eye["aria-pressed"]).toBe("true");
  eye.onclick();
  expect(body.all().find(n=>n.name==="password").type).toBe("password");
  set("password","short");await click();
  expect(body.text()).toContain("12 to 128");
  set("password",pw);await click();
  expect(body.text()).toContain("do not match");
  set("repeat",pw);await click();
  expect(body.text()).toContain("192.168.1.20");
  set("network","static");await click();
  expect(body.text()).toContain("prefix from 1 to 30");
  set("address","192.168.1.3/24");set("gateway","192.168.2.1");set("dns","192.168.1.1");
  await click();
  expect(body.text()).toContain("same subnet");
  set("gateway","192.168.1.1");
  await click();
  expect(body.text()).toContain("boot media");
  expect(body.text()).toContain("<img onerror=bad>");
  expect(body.all().some(n=>n.tag==="img")).toBe(false);
  expect(body.all().some(n=>n.className==="chip warn")).toBe(true);
  await click("Preview layout");
  expect(body.text()).toContain("Media changed");
  await click("Preview layout");
  expect(body.text()).toContain("HEMLIN-A");
  expect(body.all().find(n=>n.className==="setup-layout").children).toHaveLength(4);
  set("confirm","sda");await click();
  expect(body.text()).toContain("exact disk name");
  set("confirm","vda");await click();await click("Skip data storage");
  expect(body.text()).toContain("cedar");
  expect(body.text()).not.toContain(token);
  expect(body.text()).not.toContain(pw);
  expect(prefs.size).toBe(0);
  expect(calls.filter(([,v])=>v).map(([,v])=>v)).toEqual([{disk:"vda"},{disk:"vda"}]);
  await click("Install on vda");
  expect(body.text()).toContain("Flashing A");
  expect(body.all().find(n=>n.tag==="progress")).toMatchObject({value:1,max:8});
  expect(body.text()).not.toContain("Reboot");
  expect(calls.find(([url])=>url.endsWith("/install"))[1]).toEqual({token,password:pw,username:"admin",hostname:"cedar",
    timezone:"UTC",ntp:"pool.ntp.org",ssh:"",disk:"vda",diskseq:"42",confirm:"vda",network:"static",interface:"eth0",
    address:"192.168.1.3/24",gateway:"192.168.1.1",dns:"192.168.1.1"});
  await timers.shift()();
  expect(body.text()).toContain("Remove the USB");
  await click("Reboot");
  expect(calls.at(-1)).toEqual(["/api/installer/reboot",{token}]);
  expect(body.text()).toContain("Reboot requested");
});

test("installer refuses missing worker, resumes interrupted status checks and never retries a write",async()=>{
  const insecure=Object.assign(()=>Response.json(live),{secure:false});
  const blocked=await nasPanel("overview","",true,undefined,undefined,undefined,insecure);
  expect(blocked.body.text()).toContain("Use HTTPS");
  expect(blocked.body.all().some(e=>e.tag==="input")).toBe(false);
  const offline=await wizard({...live,worker_connected:false},()=>{throw Error("unexpected");});
  expect(offline.body.text()).toContain("worker unavailable");
  expect(offline.body.all().some(e=>e.tag==="input")).toBe(false);
  let count=0;
  const {body}=await wizard({...live,job_id:7},(url,opts)=>{
    expect(url).toBe("/api/jobs");
    expect(opts.method).toBeUndefined();
    if (!count++) throw Error("offline");
    return Response.json({jobs:[{id:7,verb:"run_install",state:"error"}]});
  });
  await body.all().find(n=>n.textContent==="Retry status").onclick();
  expect(body.text()).toContain("Installation stopped");
  expect(body.text()).not.toContain("Reboot");
  const login=await nasPanel("overview","",true,{required:true,password:true});
  expect(login.body.all().filter(e=>e.tag==="input")).toHaveLength(2);
});

test("a stale preview cannot authorize a replacement disk or replay an uncertain install",async()=>{
  let writes=0, previews=0;
  const {body}=await wizard(live,(url,opts)=>{
    if (url.endsWith("/disks")) return Response.json([{name:"vda",diskseq:"11",eligible:true}]);
    if (url.endsWith("/plan")) {
      previews++;
      return Response.json({name:"vda",verified:true,label:"gpt",diskseq:previews===1?"12":"11",
        partitions:previews===2?[]:["EFI","A","B","STATE"].map(name=>({name:"HEMLIN-"+name,size_bytes:1024}))});
    }
    expect(url).toBe("/api/installer/install");
    expect(opts.method).toBe("POST");
    writes++;
    throw Error("offline");
  });
  const set=(name,value)=>{body.all().find(n=>n.name===name).value=value;};
  const click=(label="Continue")=>body.all().find(n=>n.tag==="button" && n.textContent===label).onclick();
  set("token","0123456789abcdef");await click();await click();
  set("password","fixture password");set("repeat","fixture password");await click();await click();
  await click("Preview layout");
  expect(body.text()).toContain("Disk changed");
  set("confirm","vda");await click();
  expect(body.text()).toContain("Preview the layout");
  await click("Preview layout");
  expect(body.text()).toContain("Unverified disk layout");
  await click("Preview layout");set("confirm","vda");await click();await click("Skip data storage");
  await click("Install on vda");await click("Install on vda");
  expect(writes).toBe(1);
  expect(body.text()).toContain("Outcome unknown");
  expect(body.text()).toContain("Check status");
});

test("rail uses connected cached stages, real links and back/forward without document reloads",async()=>{
  const source=readFileSync(new URL("../web/blood/nas.js",import.meta.url),"utf8");
  const handlers={}, pages=[], pushed=[], rendered=[];
  const location=new URL("https://localhost/portal/");
  location.assign=()=>{throw Error("unexpected reload");};
  const links=["/portal/","/portal/disks/","/portal/manage/#Network"].map(path=>Object.assign(new URL(path,location),{
    hasAttribute:()=>false,setAttribute(){},removeAttribute(){},classList:{toggle(){}}
  }));
  const rail={addEventListener:(k,f)=>handlers[k]=f,querySelectorAll:()=>links};
  const document={querySelector:s=>s===".rail"?rail:{},body:{append:s=>pages.push(s)}};
  const history={pushState:(_,__,href)=>{pushed.push(href);location.href=href;}};
  const window={history,addEventListener:(k,f)=>handlers[k]=f};
  const initial={scrollTop:245,input:"draft",querySelector:()=>null};
  class DOMParser {
    parseFromString(value) {
      const stage={querySelector:s=>s==="[data-nas]"?{dataset:{nas:value}}:null,remove(){this.removed=true;}};
      return {querySelector:s=>s==="main.stage"?stage:null};
    }
  }
  const fetch=async path=>{
    const html=readFileSync(new URL("../web"+path+"index.html",import.meta.url),"utf8");
    expect(html).toContain('class="stage"');
    for (const link of links) expect(html).toContain('href="'+link.pathname+link.hash+'"');
    return {ok:true,text:()=>html.match(/data-nas="([^"]+)"/)[1]};
  };
  const route=runInNewContext(source.slice(source.indexOf("function softRouter"),source.indexOf("function shareSystemReads"))+"\nsoftRouter",
    {URL,location,document,window,history,DOMParser,fetch});
  route(initial,node=>rendered.push(node.dataset.nas));
  const click=(idx,ctrlKey=false)=>handlers.click({target:{closest:()=>links[idx]},button:0,ctrlKey,preventDefault(){}});
  await click(1,true);expect(pushed).toHaveLength(0);
  await click(1);await click(2);
  expect(initial.hidden).toBe(true);
  expect(rendered).toEqual(["disks","manage"]);
  location.href=links[1].href;
  await handlers.popstate();
  expect(pages[0].hidden).toBe(false);
  expect(pages[1].hidden).toBe(true);
  expect(pushed).toHaveLength(2);
  await click(0);expect(initial).toMatchObject({hidden:false,scrollTop:245,input:"draft"});
  expect(pages).toHaveLength(2);
  handlers["hemlin-change"]();
  await click(1);
  expect(rendered).toEqual(["disks","manage","disks"]);
  expect(pages[0].removed).toBe(true);
  expect(pages[2].hidden).toBe(false);
});

test("the shell coalesces system reads and retries a failed snapshot",async()=>{
  const source=readFileSync(new URL("../web/blood/nas.js",import.meta.url),"utf8");
  let requests=0,now=0;
  const window={fetch:async()=>Response.json({sample:++requests},{status:requests===2?503:200})};
  runInNewContext(source.slice(source.indexOf("function shareSystemReads"),source.indexOf("async function init()"))+"\nshareSystemReads()",
    {window,Date:{now:()=>now}});
  const read=async()=> (await window.fetch("/api/system")).json();
  expect(await Promise.all([read(),read()])).toEqual([{sample:1},{sample:1}]);
  now=3001;
  expect(await read()).toEqual({sample:2});
  expect(await read()).toEqual({sample:3});
  await window.fetch("/api/users",{method:"POST"});
  expect(await read()).toEqual({sample:5});
  await window.fetch("/api/session");
  expect(await read()).toEqual({sample:7});
  await window.fetch("/api/logout",{method:"POST"});
  expect(await read()).toEqual({sample:9});
});

test("glass and offline fallbacks are present in the shipped pages",()=>{
  const page=readFileSync(new URL("../web/portal/index.html",import.meta.url),"utf8");
  const css=readFileSync(new URL("../web"+page.match(/href="(\/portal\/assets\/portal\.\w+\.css)"/)[1],import.meta.url),"utf8");
  expect(css).toBe(readFileSync(new URL("../web/blood/portal.css",import.meta.url),"utf8"));
  for (const token of ["#f4f8fc","#d4dce6","#b4c0ce","#7ee8da","#f87171","#fbbf24","--r-panel: 16px",
    "prefers-reduced-motion: reduce","prefers-reduced-transparency: reduce","backdrop-filter: none",
    "focus-visible","animation: stage-in","safe-area-inset-bottom","--glass:"]) expect(css).toContain(token);
  expect(css).not.toMatch(/@import|url\(["']?https?:/);
  for (const sub of ["","login/","manage/","inventory/","disks/","shares/","users/","jobs/"]) {
    const html=readFileSync(new URL("../web/portal/"+sub+"index.html",import.meta.url),"utf8");
    expect(html).toContain("Enable JavaScript");
    expect(html).not.toMatch(/(?:src|href)="(?:https?:)?\/\//);
    expect(html).toContain("data-nas=");
  }
});

test("seeded login reports a rejected password and clears the field",async()=>{
  const {body}=await nasPanel("login","",true,undefined,undefined,undefined,url=>{
    if (url==="/api/login") return Response.json({error:"Wrong password"},{status:401});
    return Response.json({required:true,password:true});
  });
  const [name,pw]=body.all().filter(x=>x.tag==="input");
  name.value="alice";pw.value="never-echo";
  await body.all().find(x=>x.tag==="form").onsubmit({preventDefault(){}});
  expect(body.text()).toContain("Wrong password");
  expect(pw.value).toBe("");
  expect(body.text()).not.toContain("never-echo");
});

test("signed-out clients get only the login form; keys and codes are cleared",async()=>{
  const {body,actions,root}=await nasPanel("manage","#Storage",true,{required:true});
  expect(body.text()).toContain("Sign in to Hemlin");
  expect(root.text()).not.toContain("Physical disks");
  const [name,key,code]=body.all().filter(x=>x.tag==="input");
  name.value="alex"; key.value="private"; code.value="123456";
  await body.all().find(x=>x.tag==="form").onsubmit({preventDefault(){}});
  expect(actions[0].headers["X-Hemlin"]).toBe("1");
  expect(key.value+code.value).toBe("");
  expect(body.text()).not.toContain("private");
});

test("NAS panels render host data and suppress privileged controls without a token file",async()=>{
  const health=await nasPanel("manage","#Storage");
  expect(health.root.text()).toContain("57 °C");
  const network=await nasPanel("manage","#Network");
  expect(network.root.text()).toContain("Save static IPv4");
  expect((await nasPanel("manage","#Services")).root.text()).toContain("Apply service action");
  const limited=await nasPanel("manage","#ZFS",false);
  expect(limited.root.text()).toContain("tank/photos@before");
  expect(limited.root.text()).not.toContain("Take snapshot");
  const overview=await nasPanel("overview","");
  expect(overview.root.text()).toContain("37%");
  expect(overview.root.text()).toContain("93% full");
  expect(overview.root.text()).toContain("57 °C");
});

test("host logs encode searches, respect access errors and distinguish missing files from no matches",async()=>{
  const requests=[];
  let reply={sources:{system:true,storage:true},entries:[{source:"system",line:"<disk> ready"}]};
  const {root,actions}=await nasPanel("manage","#Logs",true,undefined,undefined,async(url,opts)=>{
    requests.push([url,opts.cache]);
    return {ok:!reply.error,json:async()=>reply};
  });
  expect(requests[0]).toEqual(["/api/logs?source=all&limit=50&q=","no-store"]);
  expect(root.text()).toContain("Unavailable logs — Authentication, Service");
  expect(root.all().some(e=>e.tag==="td"&&e.textContent==="<disk> ready")).toBe(true);
  const form=root.all().find(e=>e.tag==="form");
  const submit=()=>form.onsubmit({preventDefault(){}});
  const [source,query,limit]=form.all().filter(e=>["select","input"].includes(e.tag));
  source.value="auth"; query.value="a +&b"; limit.value="100";
  reply={sources:{auth:true},entries:[]};
  await submit();
  expect(requests[1][0]).toBe("/api/logs?source=auth&limit=100&q=a%20%2B%26b");
  expect(root.text()).toContain("No matching lines.");
  reply={error:"NAS administrator authorization required"};
  await submit();
  expect(root.text()).toContain(reply.error);
  expect(root.text()).not.toContain("No matching lines.");
  query.value="é".repeat(65);
  await submit();
  expect(root.text()).toContain("128 bytes");
  expect(requests).toHaveLength(3);
  expect(actions).toEqual([]);
});

test("generation inventory is read-only and distinguishes empty from unavailable",async()=>{
  const view=data=>nasPanel("manage","#Generations",false,undefined,data);
  const active="a".repeat(64), previous="b".repeat(64), other="c".repeat(64);
  const {root,actions}=await view({active,previous,role:"reference",trial:true,available:[active,previous,other]});
  for (const value of ["Active","Previous","Trial","reference",active,previous,other])
    expect(root.text()).toContain(value);
  expect(root.all().some(e=>e.tag==="button" || e.tag==="form")).toBe(false);
  expect(actions).toEqual([]);
  const empty=await view({active,previous:null,role:"runtime",trial:false,available:[]});
  for (const value of ["Confirmed","None recorded","No generations on disk"])
    expect(empty.root.text()).toContain(value);
  const missing=await view({active:null,previous:null,role:null,trial:null,available:null});
  expect(missing.root.text()).toContain("Generation list unavailable");
  expect(missing.root.text()).not.toContain("Confirmed");
  expect((await view()).root.text()).toContain("Generation inventory unavailable");
});

test("dashboard charts use host samples, window selection and accessible widget moves",async()=>{
  const {root,prefs}=await nasPanel("overview","");
  const text=root.text();
  for (const expected of ["Network in · 2.0 KiB/s","Disk read · 4.0 KiB/s","8 ops/s","1500 RPM",
    "39.4 °C","scrub in progress","photos 42 laptop","replicate","Saved on host","ZFS ARC"])
    expect(text).toContain(expected);
  root.all().find(x=>x.textContent==="5 min").onclick();
  expect(root.text()).not.toContain("ZFS ARC");
  root.all().find(x=>x["aria-label"]==="Move Notifications up").onclick();
  expect(root.children[0].text()).toContain("Notifications");
  expect(JSON.parse(prefs.get("hemlin:overview:order"))[0]).toBe("alerts");
  const grip=root.children[1].all().find(x=>x.draggable);
  grip.ondragstart({dataTransfer:{setData(){}}});
  root.children[0].ondrop({preventDefault(){}});
  expect(root.children[0].text()).toContain("Performance history");
});

test("ZFS recovery confirms the full snapshot and preserves 64-bit GUIDs",async()=>{
  const {root,body,actions}=await nasPanel("manage","#ZFS");
  expect(root.text()).toContain("Rotate snapshots");
  expect(root.text()).toContain("Browse snapshot");
  const form=root.all().find(x=>x.tag==="form" && x.text().includes("Roll back dataset"));
  form.onsubmit({preventDefault(){}});
  const review=body.all().find(x=>x.tag==="form");
  await review.onsubmit({preventDefault(){}});
  expect(actions).toHaveLength(0);
  const check=review.all().find(x=>x.type==="text");
  check.value="tank/photos@before";check.oninput();
  await review.onsubmit({preventDefault(){}});
  expect(JSON.parse(actions[0].body)).toEqual({action:"rollback",target:"tank/photos@before",value:"18446744073709551612"});
});

test("recursive ACL edits preserve the reviewed principal and permissions",async()=>{
  const {root,body,actions}=await nasPanel("shares","");
  expect(root.text()).toContain("Import existing directory");
  const form=root.all().find(x=>x.tag==="form" && x.text().includes("Edit ACL recursively"));
  const fields=form.all().filter(x=>x.tag==="select");
  fields[1].value="default";
  fields[3].value="r-x";
  form.onsubmit({preventDefault(){}});
  fields[3].value="rwx";
  await body.all().find(x=>x.tag==="form").onsubmit({preventDefault(){}});
  expect(JSON.parse(actions[0].body)).toEqual({action:"acl-tree",target:"photos",value:"d:u:alice:r-x"});
});

test("SMB credentials require confirmation and stay out of labels and URLs",async()=>{
  const {root,body,actions}=await nasPanel("manage","#Access");
  const form=root.all().find(x=>x.tag==="form" && x.text().includes("Set SMB password"));
  form.all().find(x=>x.type==="password").value="private-fixture";
  form.onsubmit({preventDefault(){}});
  expect(actions).toHaveLength(0);
  expect(body.text()).not.toContain("private-fixture");
  body.all().find(x=>x.type==="password").value="test-token";
  await body.all().find(x=>x.tag==="form").onsubmit({preventDefault(){}});
  expect(actions[0].headers.Authorization).toBe("Bearer test-token");
  expect(JSON.parse(actions[0].body)).toEqual({action:"password",target:"alice",value:"private-fixture"});
  expect(form.all().find(x=>x.type==="password").value).toBe("");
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
