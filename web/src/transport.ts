import { uuid } from "./model";
export interface Envelope {
  v: 1;
  id: string;
  op: string;
  payload: unknown;
  token?: string;
}
interface Reply<T = unknown> {
  v: 1;
  id: string;
  ok: boolean;
  data: T;
  error?: string;
}
declare global {
  interface Window {
    webkit?: {
      messageHandlers: {
        note4?: { postMessage: (message: unknown) => Promise<unknown> };
      };
    };
  }
}
const native = () => window.webkit?.messageHandlers.note4;
let token = "";
try {
  token = sessionStorage.getItem("note4-token") ?? "";
} catch {
  /* WKWebView private origin. */
}
export async function nativeCall(message: unknown): Promise<unknown> {
  if (!native()) throw Error("未连接蓝牙客户端");
  return native()!.postMessage(message);
}
export async function nativeConnection(): Promise<"ready" | "connecting" | "disconnected"> {
  const result = await nativeCall({ kind: "connection" }) as {state: string};
  if (!["ready", "connecting", "disconnected"].includes(result.state)) throw Error("蓝牙状态格式错误");
  return result.state as "ready" | "connecting" | "disconnected";
}
export async function restoreToken() {
  if (native()) {
    token = String((await nativeCall({ kind: "token.get" })) ?? "");
  }
}
export async function setToken(value: string) {
  token = value;
  if (native()) await nativeCall({ kind: "token.set", value });
  else sessionStorage.setItem("note4-token", value);
}
export function hasToken() {
  return !!token;
}
export function isNative() {
  return !!native();
}
let demoHandler: ((r: Envelope) => Promise<Reply>) | undefined;
export function useDemo(handler: (r: Envelope) => Promise<Reply>) {
  demoHandler = handler;
  token = "demo";
}
export async function request<T>(
  op: string,
  payload: unknown = {},
): Promise<T> {
  const envelope: Envelope = { v: 1, id: uuid(), op, payload, token };
  let reply: Reply<T>;
  if (demoHandler) reply = (await demoHandler(envelope)) as Reply<T>;
  else if (native())
    reply = (await nativeCall({ kind: "rpc", request: envelope })) as Reply<T>;
  else {
    const response = await fetch("/api/v1/rpc", {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify(envelope),
      signal: AbortSignal.timeout(60000),
    });
    if (!response.ok) {
      if (response.status === 403) {
        const detail = await response.json().catch(() => null);
        if (detail?.error === "host_rejected" || detail?.error === "origin_rejected") {
          const reason = detail.error === "host_rejected" ? "页面地址被拒绝" : "请求来源被拒绝";
          throw Error(`${reason}（地址：${String(detail.host ?? "")}；来源：${String(detail.origin ?? "无")}）。请重新扫描设备管理页二维码`);
        }
      }
      const errors: Record<number, string> = {
        400: "设备拒绝了请求格式，请刷新管理页后重试",
        403: "访问来源被拒绝，请在浏览器中打开设备屏幕上的地址后重试",
        431: "浏览器请求头过大，请用无痕窗口打开设备管理页",
        503: "设备管理窗口已关闭，请在设备菜单中重新打开",
      };
      throw Error(errors[response.status] ?? `设备返回 HTTP ${response.status}，请重试`);
    }
    reply = await response.json();
  }
  if (reply.id !== envelope.id || reply.v !== 1) throw Error("设备协议不匹配");
  if (!reply.ok) {
    const messages: Record<string, string> = {
      network_revision_conflict: "Wi-Fi 配置已被其他客户端修改，请关闭并重新打开配置窗口",
      profile_not_configured: "尚未保存对应 Wi-Fi 配置",
      network_save_failed: "Wi-Fi 配置保存未确认，请重启设备后重新读取",
      revision_conflict: "设备已被另一客户端修改，请先导出草稿，再重新读取设备",
      unauthorized: "授权已失效，请重新连接",
      management_closed: "设备已休眠，请长按确认键打开管理",
      invalid_access_code: "访问码不正确",
      claim_expired: "授权已过期，请重新开始",
      storage_recovery_required: "请在设备菜单中初始化存储",
      storage_full: "设备存储空间不足",
    };
    throw Error(messages[reply.error ?? ""] ?? reply.error ?? "操作失败");
  }
  return reply.data;
}
