export type ItemType =
  | "text"
  | "phone"
  | "qr"
  | "image"
  | "line"
  | "rect"
  | "clock";
export interface Item {
  id: string;
  type: ItemType;
  x: number;
  y: number;
  w: number;
  h: number;
  text?: string;
  src?: string;
  phoneId?: string;
  fontSize?: number;
  autoFit?: boolean;
  font?: "unifont" | "fusion";
  clockStyle?: "digital" | "analog";
  hour12?: boolean;
  showDate?: boolean;
  showWeekday?: boolean;
  bold?: boolean;
  fill?: boolean;
  format?: "time" | "date" | "datetime" | "weekday" | "parked" | "updated" | "elapsed";
}
export interface Card {
  id: string;
  name: string;
  mode: "bw" | "gray";
  items: Item[];
  frame: string;
  threshold: number;
  dither: boolean;
  refresh?: RefreshRules;
}
export type Action =
  | "none"
  | "previous"
  | "next"
  | "refresh"
  | "clear"
  | "manage"
  | "sleep";
export interface RefreshRules {
  intervalSeconds: number;
  dailyMinutes: number[];
  triggerMask: number;
  quietEnabled: boolean;
  quietStart: number;
  quietEnd: number;
}
export interface Settings extends RefreshRules {
  timezoneMinutes: number;
  poweredManagement: boolean;
  volume: number;
  muted: boolean;
  buttons: Record<string, Action>;
}
export interface DeviceState {
  schema: 1;
  revision: number;
  activeId: string;
  cards: Card[];
  settings: Settings;
}
export interface DeviceStatus {
  state: string;
  revision: number;
  displayedRevision: number;
  cardVisible: boolean;
  batteryMv: number;
  batteryPercent: number;
  batteryValid: boolean;
  charging: boolean;
  chargeState?: 0 | 1 | 2 | 3 | 4 | 5 | 6;
  chargeFull?: boolean;
  batteryAbsent?: boolean;
  chargeFault?: boolean;
  powerHistoryHealthy?: boolean;
  powerHistoryRevision?: number;
  powerNextSample?: number;
  externalPower: boolean;
  storageHealthy: boolean;
  epoch: number;
  parkedAt?: number;
  updatedAt?: number;
  nextWake: number;
  error: string;
  address: string;
  rtcDetected: boolean;
  nfcDetected: boolean;
  hardwareAcceptance: string;
  bluetooth?: string;
  language?: "zh" | "en";
  network?: import("./network").NetworkStatus;
}
export const uuid = () => {
  // crypto.randomUUID is unavailable on device-hosted HTTP origins.
  const b = crypto.getRandomValues(new Uint8Array(16));
  return Array.from(b, (v) => v.toString(16).padStart(2, "0")).join("");
};
export function emptyState(): DeviceState {
  return {
    schema: 1,
    revision: 0,
    activeId: "",
    cards: [],
    settings: {
      intervalSeconds: 0,
      dailyMinutes: [],
      triggerMask: 7,
      quietEnabled: false,
      quietStart: 1320,
      quietEnd: 420,
      timezoneMinutes: 480,
      poweredManagement: false,
      volume: 40,
      muted: true,
      buttons: {
        "up.click": "previous",
        "up.double": "none",
        "up.long": "manage",
        "down.click": "next",
        "down.double": "none",
        "down.long": "sleep",
        "ok.click": "refresh",
        "ok.double": "clear",
      },
    },
  };
}
export function parkingCard(): Card {
  const item = (
    type: ItemType,
    x: number,
    y: number,
    w: number,
    h: number,
    extra: Partial<Item> = {},
  ): Item => ({ id: uuid(), type, x, y, w, h, ...extra });
  return {
    id: uuid(),
    name: "临时停车",
    mode: "bw",
    frame: "",
    threshold: 160,
    dither: false,
    items: [
      item("text", 20, 22, 178, 38, {
        text: "临时停车",
        fontSize: 28,
        bold: true,
      }),
      item("text", 20, 78, 170, 24, { text: "需要挪车请联系", fontSize: 16 }),
      item("phone", 20, 114, 174, 82, {
        text: "138\n0000 0000",
        fontSize: 30,
        bold: true,
      }),
      item("line", 204, 20, 1, 260),
      item("qr", 212, 55, 180, 180, {
        text: "临时停车\n请联系：13800000000\n备用：13900000000",
      }),
      item("text", 20, 214, 173, 54, {
        text: "抱歉占用您的时间\n谢谢理解",
        fontSize: 14,
      }),
      item("text", 219, 246, 173, 22, {
        text: "扫码查看备用号码",
        fontSize: 14,
      }),
    ],
  };
}
// Linked QR payloads are derived from the displayed phone, never a second copy.
export function clockCard(style: "digital" | "analog"): Card {
  return {id:uuid(),name:style==="analog"?"指针时钟":"数字时钟",mode:"bw",frame:"",threshold:160,dither:false,items:[
    {id:uuid(),type:"text",x:16,y:8,w:368,h:32,text:style==="analog"?"时光 / CLOCK":"今日 / TODAY",font:"fusion",fontSize:24},
    {id:uuid(),type:"clock",x:16,y:48,w:368,h:236,format:"datetime",clockStyle:style,font:"unifont",fontSize:style==="analog"?16:48,showWeekday:true}
  ]};
}
export function phoneUri(text: string) {
  const number = text.replace(/[ \t\r\n()-]/g, "");
  if (!/^\+?[0-9]{3,20}$/.test(number)) throw Error("电话号码请使用数字，可带国际区号 +");
  return `tel:${number}`;
}
export function qrPayload(card: Card, item: Item) {
  if (!item.phoneId) return item.text ?? "";
  const phone = card.items.find((candidate) => candidate.id === item.phoneId && candidate.type === "phone");
  if (!phone) throw Error("二维码对应的电话号码已被删除");
  return phoneUri(phone.text ?? "");
}
export function bindQrPhone(card: Card, qr: Item, phoneId?: string) {
  if (qr.type !== "qr") throw Error("请选择二维码组件");
  if (phoneId) {
    qrPayload(card, { ...qr, phoneId }); // Validate the target before changing either field.
    qr.phoneId = phoneId;
    delete qr.text;
  } else {
    const content = qrPayload(card, qr);
    delete qr.phoneId;
    qr.text = content;
  }
}
export function dualPhoneParkingCard(): Card {
  const c = parkingCard();
  c.name = "双号码停车牌";
  c.items = [
    { id: uuid(), type: "text", x: 20, y: 12, w: 360, h: 36, text: "临时停车 · 请联系", fontSize: 26, bold: true },
    { id: uuid(), type: "line", x: 199, y: 58, w: 1, h: 218 },
  ];
  for (const [index, number] of ["13800000000", "13900000000"].entries()) {
    const left = index * 200;
    const phone: Item = { id: uuid(), type: "phone", x: left + 14, y: 59, w: 184, h: 32, text: number, fontSize: 24, bold: true };
    c.items.push(phone,
      { id: uuid(), type: "qr", x: left + 23, y: 94, w: 154, h: 154, phoneId: phone.id },
      { id: uuid(), type: "text", x: left + 50, y: 258, w: 120, h: 22, text: "扫码拨打电话", fontSize: 16 });
  }
  return c;
}
export function validate(state: DeviceState) {
  if (
    !state ||
    state.schema !== 1 ||
    !Array.isArray(state.cards) ||
    state.cards.length > 8
  )
    throw Error("最多保存 8 张卡片");
  const ids = new Set<string>();
  for (const c of state.cards) {
    if (!/^[\w-]{1,64}$/.test(c.id) || ids.has(c.id))
      throw Error("卡片标识重复或无效");
    ids.add(c.id);
    if (
      !c.name?.trim() ||
      c.name.length > 40 ||
      !["bw", "gray"].includes(c.mode)
    )
      throw Error("请检查卡片名称与显示模式");
    if (!Array.isArray(c.items) || c.items.length > 32)
      throw Error("每张卡片最多 32 个组件");
    if (
      !Number.isInteger(c.threshold) ||
      c.threshold < 1 ||
      c.threshold > 254 ||
      typeof c.dither !== "boolean"
    )
      throw Error("图像阈值或抖动设置不正确");
    if (c.refresh !== undefined) validateRefreshRules(c.refresh);
    let clocks = 0;
    const itemIds = new Set<string>();
    for (const i of c.items) {
      if (!/^[\w-]{1,64}$/.test(i.id) || itemIds.has(i.id))
        throw Error("组件标识无效");
      itemIds.add(i.id);
      if (
        !["text", "phone", "qr", "image", "line", "rect", "clock"].includes(
          i.type,
        )
      )
        throw Error("不支持的组件");
      if (
        ![i.x, i.y, i.w, i.h].every(Number.isInteger) ||
        i.x < 0 ||
        i.y < 0 ||
        i.w < 1 ||
        i.h < 1 ||
        i.x + i.w > 400 ||
        i.y + i.h > 300
      )
        throw Error("组件必须位于 400 × 300 画布内");
      if (i.autoFit !== undefined && (i.type !== "phone" || typeof i.autoFit !== "boolean")) throw Error("号码字号模式无效");
      if (i.phoneId !== undefined) {
        if (i.type !== "qr" || typeof i.phoneId !== "string") throw Error("电话号码关联无效");
        qrPayload(c, i);
      }
      if (
        i.fontSize !== undefined &&
        (!Number.isInteger(i.fontSize) || i.fontSize < 8 || i.fontSize > 100)
      )
        throw Error("字号必须为 8–100 的整数");
      if (i.text !== undefined && typeof i.text !== "string")
        throw Error("组件内容必须是文字");
      if (i.font !== undefined && !["unifont", "fusion"].includes(i.font)) throw Error("不支持的字体");
      if (i.clockStyle !== undefined && !["digital", "analog"].includes(i.clockStyle)) throw Error("时钟样式不正确");
      for (const key of ["bold", "fill", "hour12", "showDate", "showWeekday"] as const)
        if (i[key] !== undefined && typeof i[key] !== "boolean")
          throw Error("组件样式不正确");
      if (
        i.type === "clock" &&
        !["time", "date", "datetime", "weekday", "parked", "updated", "elapsed"].includes(
          i.format ?? "",
        )
      )
        throw Error("时钟格式不正确");
      if ((i.text?.length ?? 0) > 650) throw Error("组件文字过长");
      if (
        i.type === "image" &&
        (!/^data:image\/(png|jpeg);base64,/.test(i.src ?? "") ||
          (i.src?.length ?? 0) > 180000)
      )
        throw Error("请使用较小的 PNG 或 JPEG 图片");
      if (i.type === "clock" && (++clocks > 1 || c.mode !== "bw"))
        throw Error("时钟仅支持黑白卡片，每张一个");
    }
  }
  if (state.cards.length && !ids.has(state.activeId))
    throw Error("请选择上屏卡片");
  if (!state.cards.length && state.activeId !== "")
    throw Error("空卡片列表不能指定上屏卡片");
  const s = state.settings;
  if (
    !s ||
    typeof s.buttons !== "object" ||
    !s.buttons ||
    Object.keys(s.buttons).length !== 8
  )
    throw Error("按键配置不完整");
  for (const key of ["quietEnabled", "poweredManagement", "muted"] as const)
    if (typeof s[key] !== "boolean") throw Error("设备设置类型不正确");
  for (const [value, maximum] of [
    [s.triggerMask, 31],
    [s.quietStart, 1439],
    [s.quietEnd, 1439],
    [s.volume, 100],
  ])
    if (!Number.isInteger(value) || value < 0 || value > maximum)
      throw Error("设备设置超出范围");
  if (
    !Number.isInteger(s.intervalSeconds) ||
    s.intervalSeconds < 0 ||
    s.intervalSeconds > 86400 ||
    (s.intervalSeconds > 0 && s.intervalSeconds < 60)
  )
    throw Error("刷新间隔为 0（关闭）或 60–86400 秒");
  if (
    !Array.isArray(s.dailyMinutes) ||
    s.dailyMinutes.length > 24 ||
    s.dailyMinutes.some((v) => !Number.isInteger(v) || v < 0 || v > 1439)
  )
    throw Error("每日时刻格式不正确");
  if (
    !Number.isInteger(s.timezoneMinutes) ||
    s.timezoneMinutes < -720 ||
    s.timezoneMinutes > 840
  )
    throw Error("时区超出范围");
  if (Object.hasOwn(s.buttons, "ok.long"))
    throw Error("确认键长按固定保留为菜单");
  for (const key of Object.keys(emptyState().settings.buttons))
    if (
      ![
        "none",
        "previous",
        "next",
        "refresh",
        "clear",
        "manage",
        "sleep",
      ].includes(s.buttons[key])
    )
      throw Error("按键动作不正确");
}
export function parseImport(text: string): DeviceState {
  if (new TextEncoder().encode(text).length > 768 * 1024)
    throw Error("导入文件过大");
  const value = JSON.parse(text) as DeviceState;
  validate(value);
  return value;
}

export function validateRefreshRules(r: RefreshRules) {
  if (!r || typeof r !== "object" || Array.isArray(r)) throw Error("卡片刷新规则无效");
  if (!Number.isInteger(r.intervalSeconds) || r.intervalSeconds < 0 || r.intervalSeconds > 86400 || (r.intervalSeconds > 0 && r.intervalSeconds < 60)) throw Error("刷新间隔须关闭或为 60–86400 秒");
  if (!Number.isInteger(r.triggerMask) || r.triggerMask < 0 || r.triggerMask > 31 || typeof r.quietEnabled !== "boolean" || ![r.quietStart,r.quietEnd].every(n => Number.isInteger(n) && n >= 0 && n < 1440)) throw Error("刷新触发或静默时段无效");
  if (!Array.isArray(r.dailyMinutes) || r.dailyMinutes.length > 24 || !r.dailyMinutes.every(n => Number.isInteger(n) && n >= 0 && n < 1440)) throw Error("每日刷新时刻无效");
}
export function refreshRules(settings: Settings, card?: Card): RefreshRules { return card?.refresh ?? settings; }
export function copyRefreshRules(r: RefreshRules): RefreshRules {
  return {intervalSeconds:r.intervalSeconds,dailyMinutes:[...r.dailyMinutes],triggerMask:r.triggerMask,quietEnabled:r.quietEnabled,quietStart:r.quietStart,quietEnd:r.quietEnd};
}
