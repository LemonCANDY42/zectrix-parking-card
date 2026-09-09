import {phoneRegions, splitPhone, composePhone} from "./phone";
import {editImage} from "./image-editor";
import {curatedCard,curatedNames} from "./curated-cards";
import {powerMarkup,updatePowerView,setPowerConnection} from "./power-ui";
import {parsePowerHistory,chargeNames,type PowerHistory} from "./power";
import "./style.css";
import { fontNames, fontMetrics, phoneFontMetrics, fontSizes } from "./fonts";
import { minuteText, parseDailyTimes, refreshSummary } from "./refresh";
import { profilePayload, networkModes, networkStates, networkErrors, type NetworkProfiles, type ProfileName } from "./network";
import {
  emptyState,
  parkingCard,
  clockCard,
  dualPhoneParkingCard,
  bindQrPhone,
  refreshRules,
  copyRefreshRules,
  uuid,
  validate,
  parseImport,
  type DeviceState,
  type DeviceStatus,
  type Item,
  type ItemType,
} from "./model";
import { render, toBase64 } from "./render";
import {
  request,
  restoreToken,
  setToken,
  hasToken,
  isNative,
  nativeCall,
  nativeConnection,
} from "./transport";
let state = emptyState(),
  selected = "",
  dirty = false,
  busy = false,
  status: DeviceStatus | undefined,
  renderVersion = 0,
  editVersion = 0;
let powerHistory: PowerHistory | undefined;
let powerHistoryError="";
const app = document.querySelector<HTMLDivElement>("#app")!;
app.innerHTML = `<header><a class="brand" href="#">NOTE4<span>设备控制台</span></a><span id="connection">尚未连接设备</span><button id="connect" class="primary">连接设备</button></header>
<nav class="main-nav" aria-label="主要功能"><button data-view="device-view" aria-current="page">设备管理</button><button data-view="settings-view">设备设置</button><button data-view="pages-view">页面配置</button><button data-view="power-view">电池与续航</button></nav>
<main>
<section id="device-view" class="view overview" aria-labelledby="device-title">
  <div class="view-heading"><div><p class="eyebrow">设备管理</p><h1 id="device-title">你的 NOTE4</h1><p class="subtle">查看设备状态，管理连接与日常操作。</p></div><button id="read">重新读取设备</button></div>
  <div class="device-summary"><div><span>电池</span><strong id="battery-summary">—</strong><small id="power-summary">连接后读取</small></div><div><span>管理连接</span><strong id="network-summary">尚未连接</strong><small id="network-detail">从设备菜单开启管理</small></div><div><span>选用页面</span><strong id="page-summary">—</strong><small id="page-detail">连接后读取</small></div></div>
  <div class="management-layout"><section class="management-section"><h2>连接与网络</h2><div id="device"><p class="subtle">连接设备后显示网络地址与运行状态。</p></div><button id="wifi">配置移动与家庭 Wi-Fi</button><p class="hint">保存 Wi-Fi 后，在 NOTE4 菜单选择要连接的网络。</p></section><section class="management-section"><h2>功能</h2><button class="feature-link" data-view="pages-view"><span><strong>页面配置</strong><small>管理卡片、编辑内容与显示样式</small></span><span aria-hidden="true">→</span></button><button class="feature-link" data-view="settings-view"><span><strong>设备设置</strong><small>定时刷新、按键、供电与声音</small></span><span aria-hidden="true">→</span></button></section></div>
  <section class="management-section"><h2>日常操作</h2><div class="device-actions"><button id="time">同步时间</button><button id="parking">记录停车时间</button><button id="refresh">立即更新屏幕</button><button id="clear">清除残影</button><button id="sleep">设备休眠</button></div><p class="hint">立即更新显示已保存的内容；清除残影会完整刷新并闪烁。页面内容相同时，普通更新不会重复刷屏。</p></section>
  <details class="device-diagnostics"><summary>设备检测</summary><div class="device-actions"><button id="diagnostics">基础检测</button><button id="audio">音频检测</button></div><p class="hint">检查 RTC、NFC 与音频硬件。结果不代表完整硬件验收。</p></details>
</section>
<section id="settings-view" class="view settings-view" aria-labelledby="settings-title" hidden><div class="view-heading"><div><p class="eyebrow">设备设置</p><h1 id="settings-title">刷新、按键与声音</h1><p class="subtle">调整完成后，使用底部的“保存更改”。</p></div></div><section class="management-section refresh-overview"><h2>刷新管理</h2><p>电子墨水屏会保留画面，无需持续刷新。普通停车牌通常只需保存后更新；显示时钟时再开启自动更新。</p><p id="refresh-summary" class="refresh-summary" aria-live="polite"></p><p id="refresh-next" class="hint"></p></section><div id="settings" class="settings-grid"></div><section class="settings-group button-settings"><h2>按键动作</h2><p class="hint">确认键长按 2 秒进入菜单；下键长按 2 秒查看右上角状态，10 秒后收起。下键或确认键可唤醒。</p><div id="buttons" class="button-grid"></div></section></section>
<section id="pages-view" class="view pages-view" aria-label="页面配置" hidden><aside class="card-list"><div class="section-title">我的页面 <span id="count">0 / 8</span></div><div id="cards"></div><label>卡片模板<select id="template"><option value="single">单号码布局</option><option value="blank">空白画布 · 图片排版</option><option value="dual">双手机 · 扫码拨打</option><option value="digital">数字时钟</option><option value="analog">指针时钟</option>${Object.entries(curatedNames).map(([key,name])=>`<option value="${key}">${name}</option>`).join("")}</select></label><button id="add" class="wide">＋ 新建卡片</button><div class="aside-bottom"><button id="import">导入配置</button><button id="export">导出草稿</button></div></aside><section class="workspace"><div class="toolbar"><input id="name" aria-label="页面名称" placeholder="选择或创建页面"><button id="duplicate">复制</button><button id="move">上移</button><button id="delete">删除</button></div><div class="canvas-area"><div class="paper"><canvas id="canvas" width="400" height="300" aria-label="400 × 300 页面预览"></canvas><div id="selection"></div></div><p class="caption">400 × 300 · 拖动组件移动位置，拖动右下角调整大小</p><p id="preview-error" role="alert"></p></div><div id="tools" class="tools"></div></section><aside class="properties"><details open><summary>组件属性</summary><div id="props">选择画布上的组件</div></details><details open><summary>页面显示样式</summary><div id="card-settings"></div></details></aside></section>
${powerMarkup}
</main>
<footer class="savebar"><div><strong id="saved">尚未读取设备</strong><small id="displayed">连接后查看屏幕状态</small></div><button id="save" class="primary">保存更改</button></footer>
<div id="toast" role="status" aria-live="polite"></div>
<dialog id="auth"><h2>连接你的 NOTE4</h2><p>长按设备确认键进入菜单，打开 Wi-Fi 或蓝牙管理。</p><div id="ble"></div><label>设备屏幕上的访问码<input id="code" inputmode="numeric" autocomplete="off"></label><p id="auth-hint" class="hint" role="status" aria-live="polite">提交后，请在设备上按确认键授权。</p><div class="actions"><button id="cancel">取消</button><button id="authorize" class="primary">请求授权</button></div></dialog>
<dialog id="network-dialog"><h2>Wi-Fi 配置</h2><p>保存后，在 NOTE4 菜单选择对应网络。当前连接保持不变。</p><label>使用场景<select id="network-profile"><option value="mobile">移动 Wi-Fi · U60 Pro</option><option value="home">家庭 Wi-Fi · 小米</option></select></label><label>Wi-Fi 名称<input id="network-ssid" autocomplete="off" autocapitalize="none" spellcheck="false"></label><label>密码<input id="network-password" type="password" autocomplete="new-password" placeholder="同一网络留空则保留已保存密码"></label><label><input id="network-open" type="checkbox">这是无需密码的开放网络</label><p id="network-hint" class="hint" role="alert"></p><p class="hint">NOTE4 仅连接 2.4 GHz。设备热点无需此处配置；三种模式都在设备菜单切换。连接失败时可用设备热点重新配置。</p><div class="actions"><button id="network-forget">清除此配置</button><button id="network-cancel">取消</button><button id="network-save" class="primary">保存配置</button></div></dialog><input id="file" type="file" accept="application/json" hidden>`;
const $ = <T extends HTMLElement = HTMLElement>(id: string) =>
  document.getElementById(id) as T;
const card = () => state.cards.find((c) => c.id === state.activeId);
const item = () => card()?.items.find((i) => i.id === selected);
const esc = (v: unknown) =>
  String(v ?? "").replace(
    /[&<>"']/g,
    (c) =>
      ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" })[
        c
      ]!,
  );
let toastTimer: ReturnType<typeof setTimeout> | undefined;
function toast(message: string) {
  clearTimeout(toastTimer);
  $("toast").textContent = message;
  if (message) toastTimer = setTimeout(() => { $("toast").textContent = ""; }, 7000);
}
function finishFieldEdit() {
  const field = document.activeElement;
  if (field instanceof HTMLInputElement || field instanceof HTMLTextAreaElement || field instanceof HTMLSelectElement) field.blur();
}
function showView(id: string) {
  finishFieldEdit();
  document.querySelectorAll<HTMLElement>("main > .view").forEach(view => { view.hidden = view.id !== id; });
  document.querySelectorAll<HTMLButtonElement>(".main-nav [data-view]").forEach(button => {
    if (button.dataset.view === id) button.setAttribute("aria-current", "page");
    else button.removeAttribute("aria-current");
  });
  if (id === "pages-view") { void preview(); selection(); }
  window.scrollTo({top: 0, behavior: "instant"});
}
document.querySelectorAll<HTMLButtonElement>("[data-view]").forEach(button => {
  button.onclick = () => showView(button.dataset.view!);
});

async function syncBluetoothConnection() {
  if (!isNative()) return true;
  const phase = await nativeConnection();
  const ready = phase === "ready";
  $<HTMLButtonElement>("authorize").disabled = !ready;
  if (!ready) {
    setPowerConnection(false);
    $("connection").textContent = phase === "connecting" ? "正在建立蓝牙连接" : "蓝牙未连接";
    $("network-summary").textContent = "蓝牙";
    $("network-detail").textContent = phase === "connecting" ? "正在连接" : "请唤醒设备并重新连接";
    if ($<HTMLDialogElement>("auth").open)
      $("auth-hint").textContent = phase === "connecting" ? "正在连接和配对，请稍候" : "请先选择上方的 NOTE4 蓝牙设备，再输入访问码";
  } else if (!hasToken()) {
    $("connection").textContent = "蓝牙已连接，待授权";
    $("network-summary").textContent = "蓝牙";
    $("network-detail").textContent = "已连接，待授权";
  }
  return ready;
}

async function run(fn: () => Promise<void>) {
  if (busy) return;
  busy = true;
  document.body.classList.add("busy");
  $<HTMLButtonElement>("save").disabled = true;
  const networkControls = document.querySelectorAll<HTMLInputElement | HTMLSelectElement | HTMLButtonElement>("#network-dialog input, #network-dialog select, #network-dialog button");
  networkControls.forEach(control => control.disabled = true);
  try {
    await fn();
  } catch (e) {
    if (isNative()) await syncBluetoothConnection().catch(() => {});
    else if(e instanceof TypeError || e instanceof DOMException) setPowerConnection(false);
    const message = e instanceof Error ? e.message : String(e);
    if ($<HTMLDialogElement>("auth").open) $("auth-hint").textContent = message;
    else toast(message);
    if ($<HTMLDialogElement>("network-dialog").open) $("network-hint").textContent = message;
  } finally {
    busy = false;
    document.body.classList.remove("busy");
    updatePageSummary();
    networkControls.forEach(control => control.disabled = false);
  }
}
function updatePageSummary() {
  $<HTMLButtonElement>("save").disabled = !dirty || busy;
  const stale = status && status.revision !== state.revision;
  $("page-summary").textContent = stale ? "待读取" : card()?.name ?? "暂无页面";
  $("page-detail").textContent = dirty ? "草稿有未保存的更改" : stale ? "设备内容已更新，请重新读取" : status?.cardVisible && status.displayedRevision === status.revision ? "已显示在屏幕上" : status ? "尚未上屏" : "连接后读取";
}
function changed() {
  editVersion++;
  dirty = true;
  $("saved").textContent = "有未保存的更改";
  updateRefreshSummary();
  updatePageSummary();
  void preview();
}
let statusReceivedAt = 0;
function showStatus(s: DeviceStatus) {
  status = s;
  setPowerConnection(true);
  statusReceivedAt = Date.now();
  updateRefreshSummary();
  updatePowerView(s,powerHistory,state.settings.timezoneMinutes,powerHistoryError);
  if (!$("pages-view").hidden && card()?.items.some(i=>i.type==="clock")) void preview();
  $("connection").textContent = "设备已连接";
  $("connect").textContent = "重新连接";
  $("battery-summary").textContent = s.batteryValid ? `${s.batteryPercent}%` : "电量未知";
  $("power-summary").textContent = s.chargeState!==undefined ? chargeNames[s.chargeState] : s.charging ? "正在充电" : s.externalPower ? "外接电源" : "电池供电";
  $("network-summary").textContent = isNative() ? "蓝牙" : s.network ? networkModes[s.network.mode] ?? s.network.mode : s.address ? "Wi-Fi" : "蓝牙";
  $("network-detail").textContent = isNative() ? "设备已连接" : s.network ? networkStates[s.network.state] ?? s.network.state : "设备已连接";
  updatePageSummary();
  $("saved").textContent = dirty
    ? "有未保存的更改"
    : "所有更改已保存";
  $("displayed").textContent =
    s.cardVisible && s.displayedRevision === s.revision
      ? "已上屏"
      : "页面尚未上屏";
  const deviceStates: Record<string, string> = {management: "管理中", menu: "设备菜单", refreshing: "刷新中", display: "显示页面"};
  $("device").textContent = [
    `设备状态：${deviceStates[s.state] ?? s.state}`,
    s.network?.ssid ? `Wi-Fi：${s.network.ssid}` : "",
    s.address ? `管理地址：http://${s.address}` : "",
    s.bluetooth ? `蓝牙：${({Off:"已关闭",Starting:"启动中","Ready to connect":"等待连接",Pairing:"配对中",Connected:"已连接","Bluetooth failed":"启动或配对失败"} as Record<string,string>)[s.bluetooth] ?? s.bluetooth}` : "",
    s.language ? `设备语言：${s.language === "zh" ? "中文" : "English"}` : "",
    s.network?.mdns ? "本地名称：http://note4.local" : "",
    s.network?.error ? networkErrors[s.network.error] ?? s.network.error : "",
    s.storageHealthy === false ? "存储需要在设备菜单中初始化" : "",
    s.error || "",
  ].filter(Boolean).join("\n");
}
async function readPowerHistory() {
  if(status?.powerHistoryRevision===undefined) {
    powerHistoryError="此固件未提供充电记录，请先更新设备。";
  } else {
    try {powerHistory=parsePowerHistory(await request("power.history"));powerHistoryError="";}
    catch(error){powerHistoryError=error instanceof Error?error.message:String(error);}
  }
  updatePowerView(status,powerHistory,state.settings.timezoneMinutes,powerHistoryError);
}
$("power-read").onclick=()=>void run(async()=>{showStatus(await request<DeviceStatus>("status"));await readPowerHistory();});
$("identify").onclick=()=>void run(async()=>{await request("identify");$("identify-result").textContent="闪灯指令已送达，请确认 NOTE4 是否短闪三次。";});
async function read() {
  powerHistory=undefined;powerHistoryError="";
  if (dirty && !confirm("重新读取会替换未保存草稿，请先导出。是否继续？"))
    return;
  const incoming = await request<DeviceState>("state.get");
  validate(incoming);
  state = incoming;
  dirty = false;
  // Frame bytes are a derived cache. Offer Save when an older phone raster
  // differs from the complete layout, without writing to the device on read.
  for (const c of state.cards.filter(c=>c.items.some(i=>i.type==="phone"))) {
    try {
      if(toBase64((await render(c,false)).bytes)!==c.frame) dirty=true;
    } catch(error) {
      toast(error instanceof Error ? error.message : String(error));
    }
  }
  selected = "";
  draw();
  showStatus(await request<DeviceStatus>("status"));
  await readPowerHistory();
}
async function preview() {
  if ($("pages-view").hidden) return;
  const version = ++renderVersion;
  const c = card();
  const canvas = $<HTMLCanvasElement>("canvas");
  if (!c) {
    canvas.getContext("2d")!.clearRect(0, 0, 400, 300);
    selection();
    return;
  }
  try {
    const result = await render(c, true, state.settings.timezoneMinutes, {now:status?.epoch === 0 ? 0 : status?.epoch ? status.epoch + Math.floor((Date.now()-statusReceivedAt)/1000) : Math.floor(Date.now()/1000),parked:status?.parkedAt??0,updated:status?.updatedAt??0});
    if (version !== renderVersion) return;
    canvas.getContext("2d")!.drawImage(result.canvas, 0, 0);
    $("preview-error").textContent = result.warnings.join(" ");
    const phoneSize=document.querySelector<HTMLElement>("#phone-size-status");
    if(phoneSize && result.phoneSizes[selected]) phoneSize.textContent=`实际显示：${result.phoneSizes[selected]} px${item()?.autoFit===false?" · 手动字号":" · 自动适配"}`;
  } catch (e) {
    $("preview-error").textContent = String(e);
  }
  selection();
}
function selection() {
  const i = item(),
    box = $("selection");
  box.style.display = i ? "block" : "none";
  if (i) {
    Object.assign(box.style, {
      left: i.x / 4 + "%",
      top: i.y / 3 + "%",
      width: i.w / 4 + "%",
      height: i.h / 3 + "%",
    });
    box.innerHTML = "<i></i>";
  }
}
const names: Record<ItemType, string> = {
  text: "文字",
  phone: "手机号",
  qr: "二维码",
  image: "图片",
  line: "线条",
  rect: "矩形",
  clock: "时钟",
};
function draw() {
  const c = card();
  updatePageSummary();
  $("cards").innerHTML = state.cards
    .map(
      (v) =>
        `<button class="card ${v.id === state.activeId ? "active" : ""}" data-id="${v.id}"><span>▤</span>${esc(v.name)}<small>${v.mode === "bw" ? "黑白" : "16 灰阶"} · ${v.items.length} 个组件</small></button>`,
    )
    .join("");
  $("count").textContent = `${state.cards.length} / 8`;
  $<HTMLInputElement>("name").value = c?.name ?? "";
  drawProps();
  drawSettings();
  void preview();
}
function drawProps() {
  const i = item();
  const phoneParts = splitPhone(i?.text ?? "");
  const phoneControls = i?.type === "phone" ? `<label>国家／地区区号<select id="phone-region"><option value="" ${!phoneParts.country ? "selected" : ""}>不添加区号 / 手动输入完整号码</option>${phoneRegions.map(r => `<option value="${r.country}" ${phoneParts.country===r.country ? "selected" : ""}>${esc(r.name)} +${r.code}</option>`).join("")}</select></label><label>${phoneParts.country ? "本地手机号" : "手机号"}<input id="phone-local" type="tel" autocomplete="off" value="${esc(phoneParts.local)}" placeholder="输入手机号"></label><p class="hint">选择区号后自动组合完整号码，绑定的拨号二维码同步更新。已有号码不会自动补区号。</p>` : "";
  const phones = card()?.items.filter(candidate => candidate.type === "phone") ?? [];
  const qrControls = i?.type === "qr" ? `<label>二维码内容来源<select id="qr-source"><option value="text" ${!i.phoneId ? "selected" : ""}>自定义文本 / 链接</option><option value="phone" ${i.phoneId ? "selected" : ""} ${!phones.length ? "disabled" : ""}>绑定手机号</option></select></label>${i.phoneId ? `<label>绑定哪个手机号<select id="qr-phone">${phones.map((phone,index) => `<option value="${esc(phone.id)}" ${phone.id === i.phoneId ? "selected" : ""}>手机号 ${index+1} · ${esc(phone.text?.replace(/\s+/g," ") || "未填写")}</option>`).join("")}</select></label><p class="hint">扫码可拨打所选号码。修改号码组件，二维码会自动更新；删除号码组件也会删除此二维码。</p>` : `<label>扫码显示的文本或链接<textarea data-prop="text" rows="4" placeholder="输入说明文字或完整网址">${esc(i.text)}</textarea></label><p class="hint">${phones.length ? "需要扫码拨号？将内容来源改为“绑定手机号”。" : "需要扫码拨号？先添加并填写一个“手机号”组件，再在这里绑定。"}</p>`}` : "";
  $("props").innerHTML = !i
    ? '<p class="hint">点击画布中的组件以编辑</p>'
    : `<div class="section-title">${names[i.type]}<button id="remove-item">删除</button></div>${qrControls}${i.type === "image" ? `<button id="edit-image" type="button">裁切与风格化 · 更换图片</button><p class="hint">在本地处理图片，再应用到此组件。</p>` : ""}${phoneControls}${i.type === "phone" ? `<label>号码字号模式<select data-prop="autoFit"><option value="true" ${i.autoFit!==false?"selected":""}>自动适配文本框</option><option value="false" ${i.autoFit===false?"selected":""}>手动字号</option></select></label><p class="hint" id="phone-size-status"></p><p class="hint">调整字号会切换到手动模式；空间不足时提示调整文本框，不再自动缩小。</p>` : ""}${i.type === "text" ? `<label>内容<textarea data-prop="text" rows="4">${esc(i.text)}</textarea></label>` : ""}<div class="grid">${(["x", "y", "w", "h"] as const).map((k) => `<label>${{ x: "左边距", y: "上边距", w: "宽度", h: "高度" }[k]}<input type="number" data-prop="${k}" value="${i[k]}" min="${k === "x" || k === "y" ? 0 : 1}" max="400"></label>`).join("")}</div>${["text", "phone", "clock"].includes(i.type) ? `<label>字体<select data-prop="font">${Object.entries(fontNames).map(([value,label])=>`<option value="${value}" ${(i.font??"unifont")===value?"selected":""}>${label}</option>`).join("")}</select></label>${i.type === "phone" ? `<label>字号（px）<input type="number" data-prop="fontSize" min="8" max="100" step="1" value="${phoneFontMetrics(i).size}"></label><p class="hint">支持 8–100 px，每次调整 1 px。可试 20、24、28 px；像素缩放保持黑白边缘清晰。</p>` : `<label>字号<select data-prop="fontSize">${fontSizes(i.font).map(size=>`<option value="${size}" ${fontMetrics(i).size===size?"selected":""}>${size} px</option>`).join("")}</select></label><p class="hint">使用原生点阵或整数倍字号，预览与屏幕字形一致。</p>`}` : ""}${["text", "phone"].includes(i.type) ? `<label><input type="checkbox" data-prop="bold" ${i.bold ? "checked" : ""}> 粗体</label>` : ""}${i.type === "rect" ? `<label><input type="checkbox" data-prop="fill" ${i.fill ? "checked" : ""}> 实心</label>` : ""}${
        i.type === "clock"
          ? `<label>显示<select data-prop="format">${Object.entries({
              time: "时间",
              date: "日期",
              datetime: "日期与时间",
              weekday: "星期",
              elapsed: "停车计时（已停多久）",
              parked: "停车时间",
              updated: "最近保存时间",
            })
              .map(
                ([v, n]) =>
                  `<option value="${v}" ${i.format === v ? "selected" : ""}>${n}</option>`,
              )
              .join("")}</select></label>${["time","datetime"].includes(i.format??"time")?`<label>时钟样式<select data-prop="clockStyle"><option value="digital" ${i.clockStyle!=="analog"?"selected":""}>数字时钟</option><option value="analog" ${i.clockStyle==="analog"?"selected":""}>指针时钟</option></select></label>`:""}${i.clockStyle!=="analog"&&!["date","weekday","elapsed"].includes(i.format??"time")?`<label><input type="checkbox" data-prop="hour12" ${i.hour12?"checked":""}> 12 小时制（AM / PM）</label>`:""}${["time","parked","updated"].includes(i.format??"time")?`<label><input type="checkbox" data-prop="showDate" ${i.showDate?"checked":""}> 同时显示日期</label>`:""}${i.format!=="weekday"&&i.format!=="elapsed"?`<label><input type="checkbox" data-prop="showWeekday" ${i.showWeekday?"checked":""}> 同时显示星期</label>`:""}<p class="hint">${i.format==="elapsed"?"从设备最近一次“记录停车时间”开始，按分钟计时；未记录时显示 --:--。":i.clockStyle==="analog"?"指针按分钟更新，建议预留至少 120 × 120；日期和星期显示在表盘下方。":"实时时钟按分钟更新，不显示秒。停车时间是记录时刻，最近保存时间是配置保存时刻。"} 需在卡片刷新规则中开启时钟更新。</p>`
          : ""
      }<button id="center">水平居中</button><button id="front">移到顶层</button>`;
  $("props")
    .querySelectorAll<
      HTMLInputElement | HTMLTextAreaElement | HTMLSelectElement
    >("[data-prop]")
    .forEach(
      (el) =>
        (el.onchange = () => {
          const target = item();
          if (!target) return;
          const key = el.dataset.prop!;
          const value =
            el instanceof HTMLInputElement && el.type === "checkbox"
              ? el.checked
              : el instanceof HTMLInputElement && el.type === "number"
                ? Math.round(Number(el.value))
                : el.value;
          Object.assign(target, { [key]: key === "fontSize" ? Number(value) : key === "autoFit" ? value === "true" : value });
          if (target.type === "phone" && key === "fontSize") target.autoFit=false;
          if (key === "font") target.fontSize = target.type === "phone" ? phoneFontMetrics(target).size : fontMetrics(target).size;
          if (key === "format" && !["time","datetime"].includes(String(value))) delete target.clockStyle;
          target.w = Math.max(1, Math.min(400, target.w));
          target.h = Math.max(1, Math.min(300, target.h));
          target.x = Math.max(0, Math.min(400 - target.w, target.x));
          target.y = Math.max(0, Math.min(300 - target.h, target.y));
          changed();
          drawProps();
        }),
    );
  if (i?.type === "phone") {
    const region=$<HTMLSelectElement>("phone-region");
    const local=$<HTMLInputElement>("phone-local");
    const update=() => {
      try {
        i.text=composePhone(region.value as typeof phoneParts.country,local.value);
        local.setCustomValidity("");
        changed();
      } catch(error) {
        const message=error instanceof Error ? error.message : String(error);
        local.setCustomValidity(message);local.reportValidity();
        return;
      }
      drawProps();
    };
    region.onchange=update;local.onchange=update;
  }
  if (i?.type === "image") $("edit-image").onclick = () => void run(async () => {
    const c=card()!;
    const result=await editImage({src:i.src,width:i.w,height:i.h,allowGray:!c.items.some(x=>x.type==="clock")});
    if(!result)return;
    i.src=result.src;if(result.gray)c.mode="gray";
    changed();drawSettings();
  });
  if (i?.type === "qr") {
    $("qr-source").onchange = () => {
      try {
        bindQrPhone(card()!, i, $<HTMLSelectElement>("qr-source").value === "phone" ? phones[0]?.id : undefined);
        changed();
      } catch (error) { toast(error instanceof Error ? error.message : String(error)); }
      drawProps();
    };
    if (i.phoneId) $("qr-phone").onchange = () => {
      try { bindQrPhone(card()!, i, $<HTMLSelectElement>("qr-phone").value); changed(); }
      catch (error) { toast(error instanceof Error ? error.message : String(error)); }
      drawProps();
    };
  }
  if (i) {
    $("remove-item").onclick = () => {
      card()!.items = card()!.items.filter((x) => x.id !== i.id && x.phoneId !== i.id);
      selected = "";
      changed();
      drawProps();
    };
    $("center").onclick = () => {
      i.x = Math.floor((400 - i.w) / 2);
      changed();
      drawProps();
    };
    $("front").onclick = () => {
      card()!.items = card()!
        .items.filter((x) => x !== i)
        .concat(i);
      changed();
    };
  }
}
function updateRefreshSummary() {
  $("refresh-summary").textContent = (dirty ? "待保存的设备默认规则：" : "设备默认规则：") + refreshSummary(state.settings, card());
  const cardSummary=document.getElementById("card-refresh-summary");
  if(cardSummary)cardSummary.textContent=(card()?.refresh?"此卡片独立规则：":"继承设备设置：")+refreshSummary(refreshRules(state.settings,card()),card());
  $("refresh-next").textContent = !status ? "连接后可查看设备计划时间。" : !status.epoch ? "设备时间尚未同步，定时刷新暂不可用。" : status.nextWake ? `设备下次卡片定时检查：${new Date((status.nextWake + state.settings.timezoneMinutes * 60) * 1000).toISOString().slice(5,16).replace("T", " ")}（设备时区；保存新规则后更新）` : "设备当前没有卡片定时检查计划。";
}
function drawSettings() {
  const c = card(),
    s = state.settings;
  $("card-settings").innerHTML =
    `${c ? `<label>显示模式<select id="mode"><option value="bw">黑白</option><option value="gray" ${c.mode === "gray" ? "selected" : ""}>16 灰阶（静态）</option></select></label><label>黑白阈值<input id="threshold" type="range" min="1" max="254" value="${c.threshold}"></label><label><input id="dither" type="checkbox" ${c.dither ? "checked" : ""}> 图片抖动</label>` : ""}`;
  if (c) {
    const r=refreshRules(s,c);
    $("card-settings").insertAdjacentHTML("beforeend",`<h2>这张卡片的刷新规则</h2><label>规则来源<select id="card-refresh-mode"><option value="inherit" ${!c.refresh?"selected":""}>继承设备设置</option><option value="custom" ${c.refresh?"selected":""}>单独配置此卡片</option></select></label><p class="hint">只对当前选用并显示的卡片生效；其他卡片不会在后台轮流刷新。</p><p id="card-refresh-summary" class="hint">${refreshSummary(r,c)}</p>${c.refresh?`<label><input data-card-trigger="2" type="checkbox" ${r.triggerMask&2?"checked":""}> 保存后更新屏幕</label><label>检查间隔（秒，0 为关闭）<input data-card-refresh="intervalSeconds" type="number" min="0" max="86400" value="${r.intervalSeconds}"></label><p class="hint">开启时至少 60 秒。画面未变化时会跳过实际刷新。</p><label>每日指定时刻<input id="card-daily" placeholder="08:00,18:00" value="${r.dailyMinutes.map(minuteText).join(",")}"></label><label><input data-card-trigger="16" type="checkbox" ${r.triggerMask&16?"checked":""}> 每分钟更新时钟与停车计时</label><label><input data-card-trigger="8" type="checkbox" ${r.triggerMask&8?"checked":""}> 充电状态变化时检查</label><label><input data-card-refresh="quietEnabled" type="checkbox" ${r.quietEnabled?"checked":""}> 启用静默时段</label><div class="grid">${(["quietStart","quietEnd"] as const).map(key=>`<label>${key==="quietStart"?"开始":"结束"}<input data-card-minute="${key}" type="time" value="${minuteText(r[key])}"></label>`).join("")}</div><p class="hint">时区继承设备设置。静默时段不阻止手动更新与清除残影。</p>`:""}`);
    $("card-refresh-mode").onchange=()=>{if($<HTMLSelectElement>("card-refresh-mode").value==="inherit")delete c.refresh;else c.refresh=copyRefreshRules(s);changed();drawSettings();};
    $("card-settings").querySelectorAll<HTMLInputElement>("[data-card-refresh]").forEach(el=>el.onchange=()=>{Object.assign(c.refresh!,{[el.dataset.cardRefresh!]:el.type==="checkbox"?el.checked:Number(el.value)});changed();});
    $("card-settings").querySelectorAll<HTMLInputElement>("[data-card-minute]").forEach(el=>el.onchange=()=>{const [h,m]=el.value.split(":").map(Number);Object.assign(c.refresh!,{[el.dataset.cardMinute!]:h*60+m});changed();});
    $("card-settings").querySelectorAll<HTMLInputElement>("[data-card-trigger]").forEach(el=>el.onchange=()=>{const mask=Number(el.dataset.cardTrigger);c.refresh!.triggerMask=el.checked?c.refresh!.triggerMask|mask:c.refresh!.triggerMask&~mask;changed();});
    if(c.refresh) $("card-daily").onchange=()=>{const input=$<HTMLInputElement>("card-daily");try{c.refresh!.dailyMinutes=parseDailyTimes(input.value);input.setCustomValidity("");changed();}catch(error){input.setCustomValidity(error instanceof Error?error.message:String(error));input.reportValidity();}};
  }
  $("settings").innerHTML =
    `<section class="settings-group"><h2>自动刷新</h2>
      <label><input data-trigger="2" type="checkbox" ${s.triggerMask & 2 ? "checked" : ""}> 保存后更新屏幕</label><p class="hint">关闭后只保存内容，需手动点击“立即更新屏幕”。静默时段内保存也不会立即上屏。</p>
      <label>定时检查<select id="interval-preset">${[[0,"关闭"],[60,"每分钟"],[300,"每 5 分钟"],[600,"每 10 分钟"],[900,"每 15 分钟"],[3600,"每小时"]].map(([value,label])=>`<option value="${value}" ${s.intervalSeconds === value ? "selected" : ""}>${label}</option>`).join("")}<option value="custom" ${![0,60,300,600,900,3600].includes(s.intervalSeconds) ? "selected" : ""}>自定义间隔</option></select></label>
      <label id="custom-interval" ${[0,60,300,600,900,3600].includes(s.intervalSeconds) ? "hidden" : ""}>间隔秒数<input data-setting="intervalSeconds" type="number" value="${s.intervalSeconds || 60}" min="60" max="86400"></label>
      <label>每日指定时刻<input id="daily" placeholder="例如 08:00,18:00" value="${s.dailyMinutes.map(minuteText).join(",")}" aria-describedby="daily-hint"></label><p id="daily-hint" class="hint">留空关闭。可与间隔同时启用；屏幕内容未变化时不会重复刷新。</p>
      <label><input data-trigger="16" type="checkbox" ${s.triggerMask & 16 ? "checked" : ""}> 更新页面中的时钟</label><p class="hint">仅对当前页面的实时时钟生效，每分钟检查一次。停车时间和更新时间不会随时钟走动。</p>
      <details><summary>其他自动触发</summary><label><input data-trigger="8" type="checkbox" ${s.triggerMask & 8 ? "checked" : ""}> 充电状态变化时检查更新</label><p class="hint">按键操作和“立即更新屏幕”始终有效，无需开启自动触发。</p></details>
    </section><section class="settings-group"><h2>静默时段与时间</h2><label><input data-setting="quietEnabled" type="checkbox" ${s.quietEnabled ? "checked" : ""}> 在指定时段暂停自动刷新</label><div class="grid">${(["quietStart", "quietEnd"] as const).map((k) => `<label>${k === "quietStart" ? "开始" : "结束"}<input type="time" data-minute="${k}" value="${minuteText(s[k])}"></label>`).join("")}</div><p class="hint">会暂停保存、定时、充电状态和时钟引起的自动刷新。手动更新与清除残影仍有效；开始和结束相同表示不暂停。</p><details><summary>设备时区</summary><label>UTC 偏移（分钟）<input data-setting="timezoneMinutes" type="number" value="${s.timezoneMinutes}" min="-720" max="840"></label><p class="hint">中国和新加坡为 480。每日时刻与静默时段按此时区执行。设备时间不准时，在设备管理中点击“同步时间”。</p></details><p class="hint">这些规则保存后生效。管理入口和授权提示显示期间，后台定时更新不会遮住连接信息。</p></section><section class="settings-group"><h2>供电与声音</h2><label><input data-setting="poweredManagement" type="checkbox" ${s.poweredManagement ? "checked" : ""}> 接电时持续管理</label><label>音量<input data-setting="volume" type="range" min="0" max="100" value="${s.volume}"></label><label><input data-setting="muted" type="checkbox" ${s.muted ? "checked" : ""}> 静音</label></section>`;
  updateRefreshSummary();
  $<HTMLSelectElement>("interval-preset").onchange = (e) => {
    const value = (e.target as HTMLSelectElement).value;
    $("custom-interval").hidden = value !== "custom";
    if (value === "custom") {
      s.intervalSeconds = s.intervalSeconds || 60;
      changed();
      return;
    }
    s.intervalSeconds = Number(value);
    $<HTMLInputElement>("custom-interval").querySelector<HTMLInputElement>("input")!.value = String(s.intervalSeconds || 60);
    changed();
  };
  $("settings")
    .querySelectorAll<HTMLInputElement>("[data-setting]")
    .forEach(
      (el) =>
        (el.onchange = () => {
          Object.assign(s, {
            [el.dataset.setting!]:
              el.type === "checkbox" ? el.checked : Number(el.value),
          });
          changed();
        }),
    );
  $("settings")
    .querySelectorAll<HTMLInputElement>("[data-minute]")
    .forEach(
      (el) =>
        (el.onchange = () => {
          const [h, m] = el.value.split(":").map(Number);
          Object.assign(s, { [el.dataset.minute!]: h * 60 + m });
          changed();
        }),
    );
  $("settings")
    .querySelectorAll<HTMLInputElement>("[data-trigger]")
    .forEach(
      (el) =>
        (el.onchange = () => {
          const mask = Number(el.dataset.trigger);
          s.triggerMask = el.checked
            ? s.triggerMask | mask
            : s.triggerMask & ~mask;
          changed();
        }),
    );
  $<HTMLInputElement>("daily").onchange = () => {
    try {
      s.dailyMinutes = parseDailyTimes($<HTMLInputElement>("daily").value);
      $<HTMLInputElement>("daily").setCustomValidity("");
    } catch (error) {
      $<HTMLInputElement>("daily").setCustomValidity(error instanceof Error ? error.message : String(error));
      $<HTMLInputElement>("daily").reportValidity();
      return;
    }
    changed();
  };
  if (c) {
    $<HTMLSelectElement>("mode").onchange = (e) => {
      c.mode = (e.target as HTMLSelectElement).value as "bw" | "gray";
      changed();
    };
    $<HTMLInputElement>("threshold").oninput = (e) => {
      c.threshold = Number((e.target as HTMLInputElement).value);
      changed();
    };
    $<HTMLInputElement>("dither").onchange = (e) => {
      c.dither = (e.target as HTMLInputElement).checked;
      changed();
    };
  }
  const actions = {
    none: "无动作",
    previous: "上一张",
    next: "下一张",
    refresh: "刷新",
    clear: "清残影",
    manage: "打开管理",
    sleep: "休眠",
  };
  $("buttons").innerHTML = Object.entries(s.buttons)
    .filter(([key]) => key !== "down.long")
    .map(
      ([k, v]) =>
        `<label>${esc(k.replace("up", "上键").replace("down", "下键").replace("ok", "确认键").replace(".click", "短按").replace(".double", "双击").replace(".long", "长按"))}<select data-button="${k}">${Object.entries(
          actions,
        )
          .map(
            ([a, n]) =>
              `<option value="${a}" ${a === v ? "selected" : ""}>${n}</option>`,
          )
          .join("")}</select></label>`,
    )
    .join("");
  $("buttons").insertAdjacentHTML("beforeend", '<label>下键长按<span class="hint">查看状态（固定）</span></label>');
  $("buttons")
    .querySelectorAll<HTMLSelectElement>("select")
    .forEach(
      (el) =>
        (el.onchange = () => {
          s.buttons[el.dataset.button!] = el.value as keyof typeof actions;
          changed();
        }),
    );
}
$("cards").onclick = (e) => {
  const id = (e.target as HTMLElement).closest<HTMLButtonElement>("[data-id]")
    ?.dataset.id;
  if (id) {
    state.activeId = id;
    selected = "";
    changed();
    draw();
  }
};
$("add").onclick = () => {
  if (state.cards.length >= 8) return toast("最多 8 张卡片");
  const template=$<HTMLSelectElement>("template").value;
  const c = template in curatedNames ? curatedCard(template as keyof typeof curatedNames) : template === "dual" ? dualPhoneParkingCard() : template === "digital" || template === "analog" ? clockCard(template) : parkingCard();
  if(template==="blank") {c.name="图片卡片";c.items=[];}
  if(c.items.some(i=>i.type==="clock")) {c.refresh=copyRefreshRules(state.settings);c.refresh.triggerMask |= 16;}
  state.cards.push(c);
  state.activeId = c.id;
  changed();
  draw();
};
$("duplicate").onclick = () => {
  const c = card();
  if (!c || state.cards.length >= 8) return;
  const copy = structuredClone(c);
  copy.id = uuid();
  copy.name = (c.name + " 副本").slice(0, 40);
  const ids = new Map(copy.items.map((i) => [i.id, uuid()]));
  copy.items.forEach((i) => { i.id = ids.get(i.id)!; if (i.phoneId) i.phoneId = ids.get(i.phoneId)!; });
  state.cards.push(copy);
  state.activeId = copy.id;
  changed();
  draw();
};
$("move").onclick = () => {
  const i = state.cards.findIndex((c) => c.id === state.activeId);
  if (i > 0) {
    [state.cards[i - 1], state.cards[i]] = [state.cards[i], state.cards[i - 1]];
    changed();
    draw();
  }
};
$("delete").onclick = () => {
  if (!card() || !confirm("删除这张卡片？保存到设备后生效。")) return;
  state.cards = state.cards.filter((c) => c.id !== state.activeId);
  state.activeId = state.cards[0]?.id ?? "";
  changed();
  draw();
};
$<HTMLInputElement>("name").onchange = (e) => {
  if (card()) {
    card()!.name = (e.target as HTMLInputElement).value;
    changed();
    draw();
  }
};
$("tools").innerHTML = Object.entries(names)
  .map(([type, name]) => `<button data-type="${type}">＋ ${name}</button>`)
  .join("");
$("tools").onclick = (e) => {
  const type = (e.target as HTMLElement).closest<HTMLButtonElement>(
    "[data-type]",
  )?.dataset.type as ItemType;
  if (!type || !card()) return;
  if (card()!.items.length >= 32) return toast("最多 32 个组件");
  const add = (src?: string) => {
    const i: Item = {
      id: uuid(),
      type,
      x: 20,
      y: 20,
      w: type === "qr" ? 180 : type === "clock" ? 240 : 160,
      h: type === "line" ? 2 : type === "qr" ? 180 : type === "clock" ? 120 : 50,
      text: type === "qr" ? "tel:13800000000" : "新内容",
      fontSize: type === "clock" ? 32 : 16,
      font: "unifont",
      format: "time",
      ...(src ? { src } : {}),
    };
    card()!.items.push(i);
    if (type === "clock") { const c=card()!; c.refresh=copyRefreshRules(refreshRules(state.settings,c)); c.refresh.triggerMask |= 16; }
    selected = i.id;
    changed();
    drawProps();
    if (type === "clock") drawSettings();
  };
  if (type === "image") {
    void run(async()=>{
      const c=card()!;
      const result=await editImage({allowGray:!c.items.some(x=>x.type==="clock")});
      if(!result)return;
      const i:Item={id:uuid(),type:"image",x:Math.floor((400-result.width)/2),y:Math.floor((300-result.height)/2),w:result.width,h:result.height,src:result.src};
      c.items.push(i);selected=i.id;if(result.gray)c.mode="gray";
      changed();drawProps();drawSettings();
    });
  } else add();
};
let drag:
  | {
      id: string;
      x: number;
      y: number;
      ox: number;
      oy: number;
      w: number;
      h: number;
      resize: boolean;
    }
  | undefined;
const paper = document.querySelector<HTMLElement>(".paper")!;
paper.onpointerdown = (e) => {
  if (!card()) return;
  const b = paper.getBoundingClientRect(),
    x = ((e.clientX - b.left) * 400) / b.width,
    y = ((e.clientY - b.top) * 300) / b.height;
  const resize = (e.target as HTMLElement).tagName === "I";
  const i = resize
    ? item()
    : [...card()!.items]
        .reverse()
        .find((i) => x >= i.x && x < i.x + i.w && y >= i.y && y < i.y + i.h);
  selected = i?.id ?? "";
  drawProps();
  selection();
  if (i) {
    drag = { id: i.id, x, y, ox: i.x, oy: i.y, w: i.w, h: i.h, resize };
    paper.setPointerCapture(e.pointerId);
  }
};
paper.onpointermove = (e) => {
  if (!drag) return;
  const b = paper.getBoundingClientRect(),
    dx = Math.round(((e.clientX - b.left) * 400) / b.width - drag.x),
    dy = Math.round(((e.clientY - b.top) * 300) / b.height - drag.y);
  const i = item()!;
  if (drag.resize) {
    i.w = Math.max(1, Math.min(400 - i.x, drag.w + dx));
    i.h = Math.max(1, Math.min(300 - i.y, drag.h + dy));
  } else {
    i.x = Math.max(0, Math.min(400 - i.w, drag.ox + dx));
    i.y = Math.max(0, Math.min(300 - i.h, drag.oy + dy));
  }
  changed();
};
paper.onpointerup = () => {
  drag = undefined;
  drawProps();
};
paper.onpointercancel = () => {
  drag = undefined;
};
$("save").onclick = () => {
  finishFieldEdit();
  const phoneInput=document.querySelector<HTMLInputElement>("#phone-local");
  if(phoneInput && !phoneInput.reportValidity()) return;
  const invalid = document.querySelector<HTMLInputElement>("#settings input:invalid, #card-settings input:invalid, #props input:invalid");
  if (invalid) { showView(invalid.closest("#card-settings, #props") ? "pages-view" : "settings-view"); invalid.reportValidity(); return; }
  void run(async () => {
    const version = editVersion,
      draft = structuredClone(state);
    validate(draft);
    for (const c of draft.cards)
      c.frame = toBase64((await render(c, false)).bytes);
    if (new TextEncoder().encode(JSON.stringify(draft)).length > 768 * 1024)
      throw Error("卡片总大小超过设备限制");
    const s = await request<DeviceStatus>("state.put", {
      expectedRevision: draft.revision,
      state: draft,
    });
    state.revision = s.revision;
    dirty = version !== editVersion;
    showStatus(s);
    toast("已保存到设备；上屏状态将单独确认");
  });
};
$("read").onclick = () => { finishFieldEdit(); void run(read); };
$("refresh").onclick = () =>
  void run(async () => {
    if (dirty) throw Error("请先保存更改");
    showStatus(await request<DeviceStatus>("refresh"));
  });
for (const [id, op] of Object.entries({
  time: "time.set",
  parking: "parking.start",
  clear: "clear",
  sleep: "sleep",
  diagnostics: "diagnostics",
  audio: "audio.test",
}))
  $(id).onclick = () =>
    void run(async () => {
      const result = await request(
        op,
        id === "time" ? { epoch: Math.floor(Date.now() / 1000) } : {},
      );
      if (["diagnostics", "audio"].includes(id)) toast(JSON.stringify(result));
      else showStatus(result as DeviceStatus);
    });
let networkProfiles: NetworkProfiles | undefined;
const selectedProfile = () => $<HTMLSelectElement>("network-profile").value as ProfileName;
function showProfile() {
  if (!networkProfiles) return;
  const p = networkProfiles[selectedProfile()];
  $<HTMLInputElement>("network-ssid").value = p.ssid;
  $<HTMLInputElement>("network-password").value = "";
  $<HTMLInputElement>("network-open").checked = !!p.ssid && !p.hasPassword;
  $("network-hint").textContent = p.ssid ? (p.hasPassword ? "已保存密码；密码不会回传或包含在卡片导出中。" : "当前保存的是开放网络。") : "尚未配置此网络。";
}
$("wifi").onclick = () => void run(async () => {
  networkProfiles = await request<NetworkProfiles>("network.get");
  if (networkProfiles.healthy === false) throw Error("Wi-Fi 配置读取异常，请重启设备后重新读取");
  showProfile();
  $<HTMLDialogElement>("network-dialog").showModal();
});
$("network-profile").onchange = showProfile;
$("network-dialog").addEventListener("close", () => { $<HTMLInputElement>("network-password").value = ""; });
$("network-cancel").onclick = () => { $<HTMLInputElement>("network-password").value = ""; $<HTMLDialogElement>("network-dialog").close(); };
$("network-save").onclick = () => void run(async () => {
  if (!networkProfiles) return;
  const payload = profilePayload(networkProfiles, selectedProfile(), $<HTMLInputElement>("network-ssid").value, $<HTMLInputElement>("network-password").value, $<HTMLInputElement>("network-open").checked);
  networkProfiles = await request<NetworkProfiles>("network.configure", payload);
  $<HTMLInputElement>("network-password").value = "";
  $<HTMLDialogElement>("network-dialog").close();
  toast("配置已保存。请在 NOTE4 菜单选择对应网络；当前连接保持不变。");
});
$("network-forget").onclick = () => void run(async () => {
  if (!networkProfiles || !confirm("清除此场景的 Wi-Fi 名称和密码？卡片不受影响。")) return;
  networkProfiles = await request<NetworkProfiles>("network.configure", {profile: selectedProfile(), ssid: "", expectedRevision: networkProfiles.revision});
  showProfile();
  toast("已清除此配置，下次开启对应模式时生效");
});
$("export").onclick = () => {
  if (isNative()) {
    void run(async () => {
      await nativeCall({
        kind: "export",
        content: JSON.stringify(state, null, 2),
      });
    });
    return;
  }
  const blob = new Blob([JSON.stringify(state, null, 2)], {
      type: "application/json",
    }),
    url = URL.createObjectURL(blob),
    a = document.createElement("a");
  a.href = url;
  a.download = "note4-cards.json";
  a.click();
  setTimeout(() => URL.revokeObjectURL(url), 1000);
};
$("import").onclick = () => $<HTMLInputElement>("file").click();
$<HTMLInputElement>("file").onchange = () =>
  void run(async () => {
    const f = $<HTMLInputElement>("file").files?.[0];
    if (!f) return;
    const imported = parseImport(await f.text());
    imported.revision = state.revision;
    state = imported;
    selected = "";
    changed();
    draw();
  });
$("connect").onclick = () => {
  toast("");
  $("auth-hint").textContent = "提交后，请在设备上按确认键授权。";
  $<HTMLInputElement>("code").value = "";
  $<HTMLDialogElement>("auth").showModal();
  if (isNative())
    void run(async () => {
      $<HTMLButtonElement>("authorize").disabled = true;
      await syncBluetoothConnection();
      const devices = (await nativeCall({ kind: "scan" })) as {
        id: string;
        name: string;
      }[];
      $("ble").innerHTML =
        (devices.length ? "<p>选择蓝牙设备</p>" : "<p>未找到设备，请在 NOTE4 菜单开启蓝牙管理后重试。</p>") +
        devices
          .map(
            (d) => `<button data-device="${esc(d.id)}">${esc(d.name)}</button>`,
          )
          .join("");
      $("ble")
        .querySelectorAll<HTMLButtonElement>("button")
        .forEach(
          (b) =>
            (b.onclick = () =>
              void run(async () => {
                $<HTMLButtonElement>("authorize").disabled = true;
                $("auth-hint").textContent = "正在连接和配对，请稍候";
                await nativeCall({ kind: "connect", id: b.dataset.device });
                await restoreToken();
                await syncBluetoothConnection();
                if (hasToken()) {
                  $<HTMLDialogElement>("auth").close();
                  await read();
                } else $("auth-hint").textContent = "蓝牙已连接，请输入屏幕访问码";
              })),
        );
    });
};
$("cancel").onclick = () => $<HTMLDialogElement>("auth").close();
$("authorize").onclick = () =>
  void run(async () => {
    if (!await syncBluetoothConnection()) return;
    const { claimId } = await request<{ claimId: string }>("claim.begin", {
      code: $<HTMLInputElement>("code").value,
    });
    $("auth-hint").textContent = "请在 NOTE4 上按确认键授权";
    for (let n = 0; n < 55; n++) {
      await new Promise((r) => setTimeout(r, 1000));
      const result = await request<{ approved: boolean; token?: string }>(
        "claim.poll",
        { claimId },
      );
      if (result.approved && result.token) {
        await setToken(result.token);
        $("auth-hint").textContent = "";
        $<HTMLDialogElement>("auth").close();
        await read();
        toast("授权成功，设备已连接");
        return;
      }
    }
    throw Error("授权超时，请重试");
  });
window.addEventListener("beforeunload", (e) => {
  if (dirty) {
    e.preventDefault();
  }
});
draw();
void run(async () => {
  if (!await syncBluetoothConnection()) return;
  await restoreToken();
  if (hasToken()) await read();
});
setInterval(() => {
  if (!busy && document.visibilityState === "visible")
    void run(async () => {
      if (!await syncBluetoothConnection() || !hasToken()) return;
      const interaction = lastInteraction;
      showStatus(
        await request<DeviceStatus>(
          interaction > reportedInteraction ? "activity" : "status",
        ),
      );
      if(!$("power-view").hidden && status?.powerHistoryRevision!==powerHistory?.revision) await readPowerHistory();
      reportedInteraction = interaction;
    });
}, 5000);

let lastInteraction = 0,
  reportedInteraction = 0;
document.addEventListener(
  "pointerdown",
  () => {
    lastInteraction = Date.now();
  },
  { passive: true },
);
document.addEventListener("keydown", () => {
  lastInteraction = Date.now();
});

setInterval(()=>{if(!busy && document.visibilityState === "visible" && !$("pages-view").hidden && card()?.items.some(i=>i.type==="clock")) void preview();},60000);
