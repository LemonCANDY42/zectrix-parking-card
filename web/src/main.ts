import "./style.css";
import { profilePayload, networkModes, networkStates, networkErrors, type NetworkProfiles, type ProfileName } from "./network";
import {
  emptyState,
  parkingCard,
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
} from "./transport";
let state = emptyState(),
  selected = "",
  dirty = false,
  busy = false,
  status: DeviceStatus | undefined,
  renderVersion = 0,
  editVersion = 0;
const app = document.querySelector<HTMLDivElement>("#app")!;
app.innerHTML = `<header><a class="brand" href="#">NOTE4<span>独立卡片管理</span></a><span id="connection">尚未连接设备</span><button id="connect">连接设备</button></header><main><aside><div class="section-title">我的卡片 <span id="count">0 / 8</span></div><div id="cards"></div><button id="add" class="wide">＋ 新建停车牌</button><div class="aside-bottom"><button id="import">导入</button><button id="export">导出草稿</button><button id="read">重新读取</button></div></aside><section class="workspace"><div class="toolbar"><input id="name" aria-label="卡片名称" placeholder="选择或创建卡片"><button id="duplicate">复制</button><button id="move">上移</button><button id="delete">删除</button></div><div class="canvas-area"><div class="paper"><canvas id="canvas" width="400" height="300" aria-label="400 × 300 卡片预览"></canvas><div id="selection"></div></div><p class="caption">400 × 300 · 拖动组件移动位置，拖动右下角调整大小</p><p id="preview-error" role="alert"></p></div><div id="tools" class="tools"></div><div class="savebar"><div><strong id="saved">尚未读取设备</strong><small id="displayed">预览不代表设备已刷新</small></div><button id="save" class="primary">保存到设备</button><button id="refresh">立即上屏</button></div></section><aside class="properties"><details open><summary>组件属性</summary><div id="props">选择画布上的组件</div></details><details><summary>显示与刷新</summary><div id="settings"></div></details><details><summary>按键动作</summary><div id="buttons"></div><p class="hint">确认键长按 2 秒固定进入菜单。深睡用下键或确认键唤醒。</p></details><details><summary>设备与网络</summary><div id="device"><p>连接后读取真实状态</p></div><button id="time">使用手机／电脑时间校时</button><button id="parking">记录当前停车时间</button><button id="clear">全刷清残影</button><button id="wifi">管理两组 Wi-Fi</button><button id="diagnostics">基础检测</button><button id="audio">音频检测</button><button id="sleep">设备休眠</button><p class="hint">扬声器、麦克风及 NFC 仅基础检测，实机验收待完成。USB 电流不代表电池侧深睡电流。</p></details></aside></main><div id="toast" role="status" aria-live="polite"></div><dialog id="auth"><h2>连接你的 NOTE4</h2><p>长按设备确认键进入菜单，打开 Wi-Fi 或蓝牙管理。</p><div id="ble"></div><label>设备屏幕上的访问码<input id="code" inputmode="numeric" autocomplete="off"></label><p class="hint">提交后，请在设备上按确认键授权。</p><div class="actions"><button id="cancel">取消</button><button id="authorize" class="primary">请求授权</button></div></dialog><dialog id="network-dialog"><h2>Wi-Fi 配置</h2><p>保存后，在 NOTE4 菜单选择对应网络。当前连接保持不变。</p><label>使用场景<select id="network-profile"><option value="mobile">移动 Wi-Fi · U60 Pro</option><option value="home">家庭 Wi-Fi · 小米</option></select></label><label>Wi-Fi 名称<input id="network-ssid" autocomplete="off" autocapitalize="none" spellcheck="false"></label><label>密码<input id="network-password" type="password" autocomplete="new-password" placeholder="同一网络留空则保留已保存密码"></label><label><input id="network-open" type="checkbox">这是无需密码的开放网络</label><p id="network-hint" class="hint" role="alert"></p><p class="hint">NOTE4 仅连接 2.4 GHz。设备热点无需此处配置；三种模式都在设备菜单切换。连接失败时可用设备热点重新配置。</p><div class="actions"><button id="network-forget">清除此配置</button><button id="network-cancel">取消</button><button id="network-save" class="primary">保存配置</button></div></dialog><input id="file" type="file" accept="application/json" hidden>`;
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
function toast(message: string) {
  $("toast").textContent = message;
}
async function run(fn: () => Promise<void>) {
  if (busy) return;
  busy = true;
  document.body.classList.add("busy");
  const networkControls = document.querySelectorAll<HTMLInputElement | HTMLSelectElement | HTMLButtonElement>("#network-dialog input, #network-dialog select, #network-dialog button");
  networkControls.forEach(control => control.disabled = true);
  try {
    await fn();
  } catch (e) {
    const message = e instanceof Error ? e.message : String(e);
    toast(message);
    if ($<HTMLDialogElement>("network-dialog").open) $("network-hint").textContent = message;
  } finally {
    busy = false;
    document.body.classList.remove("busy");
    networkControls.forEach(control => control.disabled = false);
  }
}
function changed() {
  editVersion++;
  dirty = true;
  $("saved").textContent = "有未保存的更改";
  void preview();
}
function showStatus(s: DeviceStatus) {
  status = s;
  $("connection").textContent = "设备已连接";
  $("saved").textContent = dirty
    ? "有未保存的更改"
    : `已保存到设备 · v${s.revision}`;
  $("displayed").textContent =
    s.cardVisible && s.displayedRevision === s.revision
      ? "已上屏"
      : `尚未上屏 · 屏幕版本 ${s.displayedRevision}`;
  $("device").textContent =
    `${s.state} · ${s.batteryValid ? s.batteryPercent + "%" : "电量未知"}${s.charging ? " · 充电中" : ""}\n${s.network ? `${networkModes[s.network.mode] ?? s.network.mode} · ${networkStates[s.network.state] ?? s.network.state}\n${s.network.ssid}\n${s.network.mdns ? "http://note4.local\n" : ""}${networkErrors[s.network.error] ?? s.network.error}\n` : ""}${s.address ? "http://" + s.address : ""}\n${s.error || ""}`;
}
async function read() {
  if (dirty && !confirm("重新读取会替换未保存草稿，请先导出。是否继续？"))
    return;
  const incoming = await request<DeviceState>("state.get");
  validate(incoming);
  state = incoming;
  dirty = false;
  selected = "";
  draw();
  showStatus(await request<DeviceStatus>("status"));
}
async function preview() {
  const version = ++renderVersion;
  const c = card();
  const canvas = $<HTMLCanvasElement>("canvas");
  if (!c) {
    canvas.getContext("2d")!.clearRect(0, 0, 400, 300);
    selection();
    return;
  }
  try {
    const result = await render(c, true, state.settings.timezoneMinutes);
    if (version !== renderVersion) return;
    canvas.getContext("2d")!.drawImage(result.canvas, 0, 0);
    $("preview-error").textContent = "";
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
  $("props").innerHTML = !i
    ? '<p class="hint">点击画布中的组件以编辑</p>'
    : `<div class="section-title">${names[i.type]}<button id="remove-item">删除</button></div>${["text", "phone", "qr"].includes(i.type) ? `<label>内容<textarea data-prop="text" rows="4">${esc(i.text)}</textarea></label>` : ""}<div class="grid">${(["x", "y", "w", "h"] as const).map((k) => `<label>${{ x: "左边距", y: "上边距", w: "宽度", h: "高度" }[k]}<input type="number" data-prop="${k}" value="${i[k]}" min="${k === "x" || k === "y" ? 0 : 1}" max="400"></label>`).join("")}</div>${["text", "phone", "clock"].includes(i.type) ? `<label>字号<input type="number" data-prop="fontSize" value="${i.fontSize ?? 20}" min="8" max="100"></label>` : ""}${["text", "phone"].includes(i.type) ? `<label><input type="checkbox" data-prop="bold" ${i.bold ? "checked" : ""}> 粗体</label>` : ""}${i.type === "rect" ? `<label><input type="checkbox" data-prop="fill" ${i.fill ? "checked" : ""}> 实心</label>` : ""}${
        i.type === "clock"
          ? `<label>显示<select data-prop="format">${Object.entries({
              time: "时间",
              date: "日期",
              datetime: "日期与时间",
              parked: "停车时间",
              updated: "更新时间",
            })
              .map(
                ([v, n]) =>
                  `<option value="${v}" ${i.format === v ? "selected" : ""}>${n}</option>`,
              )
              .join("")}</select></label>`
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
          Object.assign(target, { [key]: value });
          target.w = Math.max(1, Math.min(400, target.w));
          target.h = Math.max(1, Math.min(300, target.h));
          target.x = Math.max(0, Math.min(400 - target.w, target.x));
          target.y = Math.max(0, Math.min(300 - target.h, target.y));
          changed();
          drawProps();
        }),
    );
  if (i) {
    $("remove-item").onclick = () => {
      card()!.items = card()!.items.filter((x) => x.id !== i.id);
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
function drawSettings() {
  const c = card(),
    s = state.settings;
  $("settings").innerHTML =
    `${c ? `<label>显示模式<select id="mode"><option value="bw">黑白</option><option value="gray" ${c.mode === "gray" ? "selected" : ""}>16 灰阶（静态）</option></select></label><label>黑白阈值<input id="threshold" type="range" min="1" max="254" value="${c.threshold}"></label><label><input id="dither" type="checkbox" ${c.dither ? "checked" : ""}> 图片抖动</label>` : ""}<label>刷新间隔（秒，0 为关闭）<input data-setting="intervalSeconds" type="number" value="${s.intervalSeconds}" min="0" max="86400"></label><label>每日时刻（逗号分隔）<input id="daily" placeholder="08:00,18:00" value="${s.dailyMinutes.map((v) => String(Math.floor(v / 60)).padStart(2, "0") + ":" + String(v % 60).padStart(2, "0")).join(",")}"></label><label>时区偏移（分钟）<input data-setting="timezoneMinutes" type="number" value="${s.timezoneMinutes}"></label><label><input data-setting="quietEnabled" type="checkbox" ${s.quietEnabled ? "checked" : ""}> 夜间暂停定时刷新</label><div class="grid">${(["quietStart", "quietEnd"] as const).map((k) => `<label>${k === "quietStart" ? "开始" : "结束"}<input type="time" data-minute="${k}" value="${String(Math.floor(s[k] / 60)).padStart(2, "0")}:${String(s[k] % 60).padStart(2, "0")}"></label>`).join("")}</div><p class="hint">事件触发</p>${["按键", "保存", "客户端命令", "充电变化", "时钟边界"].map((n, k) => `<label><input data-trigger="${1 << k}" type="checkbox" ${s.triggerMask & (1 << k) ? "checked" : ""}> ${n}</label>`).join("")}<label><input data-setting="poweredManagement" type="checkbox" ${s.poweredManagement ? "checked" : ""}> 接电时持续管理</label><label>音量<input data-setting="volume" type="range" min="0" max="100" value="${s.volume}"></label><label><input data-setting="muted" type="checkbox" ${s.muted ? "checked" : ""}> 静音</label>`;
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
    s.dailyMinutes = $<HTMLInputElement>("daily")
      .value.split(",")
      .filter((x) => x.trim())
      .map((v) => {
        const [h, m] = v.trim().split(":").map(Number);
        return h * 60 + m;
      });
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
  const c = parkingCard();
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
  copy.items.forEach((i) => (i.id = uuid()));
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
      w: type === "qr" ? 180 : 160,
      h: type === "line" ? 2 : type === "qr" ? 180 : 50,
      text: type === "qr" ? "tel:13800000000" : "新内容",
      fontSize: 20,
      format: "time",
      ...(src ? { src } : {}),
    };
    card()!.items.push(i);
    if (type === "clock") state.settings.triggerMask |= 16;
    selected = i.id;
    changed();
    drawProps();
  };
  if (type === "image") {
    const input = document.createElement("input");
    input.type = "file";
    input.accept = "image/png,image/jpeg";
    input.onchange = () =>
      void run(async () => {
        const file = input.files?.[0];
        if (!file) return;
        if (file.size > 130000) throw Error("请选择小于 130 KB 的图片");
        const src = await new Promise<string>((resolve, reject) => {
          const r = new FileReader();
          r.onload = () => resolve(String(r.result));
          r.onerror = reject;
          r.readAsDataURL(file);
        });
        add(src);
      });
    input.click();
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
$("save").onclick = () =>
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
$("read").onclick = () => void run(read);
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
  $<HTMLDialogElement>("auth").showModal();
  if (isNative())
    void run(async () => {
      const devices = (await nativeCall({ kind: "scan" })) as {
        id: string;
        name: string;
      }[];
      $("ble").innerHTML =
        "<p>选择蓝牙设备</p>" +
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
                await nativeCall({ kind: "connect", id: b.dataset.device });
                await restoreToken();
                if (hasToken()) {
                  $<HTMLDialogElement>("auth").close();
                  await read();
                } else toast("蓝牙已连接，请输入屏幕访问码");
              })),
        );
    });
};
$("cancel").onclick = () => $<HTMLDialogElement>("auth").close();
$("authorize").onclick = () =>
  void run(async () => {
    const { claimId } = await request<{ claimId: string }>("claim.begin", {
      code: $<HTMLInputElement>("code").value,
    });
    toast("请在 NOTE4 上按确认键授权");
    for (let n = 0; n < 55; n++) {
      await new Promise((r) => setTimeout(r, 1000));
      const result = await request<{ approved: boolean; token?: string }>(
        "claim.poll",
        { claimId },
      );
      if (result.approved && result.token) {
        await setToken(result.token);
        $<HTMLDialogElement>("auth").close();
        await read();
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
  await restoreToken();
  if (hasToken()) await read();
});
setInterval(() => {
  if (!busy && hasToken() && document.visibilityState === "visible")
    void run(async () => {
      const interaction = lastInteraction;
      showStatus(
        await request<DeviceStatus>(
          interaction > reportedInteraction ? "activity" : "status",
        ),
      );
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
