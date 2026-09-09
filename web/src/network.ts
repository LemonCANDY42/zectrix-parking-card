export type ProfileName = "mobile" | "home";
export interface WifiProfile { ssid: string; hasPassword: boolean }
export interface NetworkProfiles { revision: number; healthy?: boolean; mobile: WifiProfile; home: WifiProfile }
export interface NetworkStatus { mode: string; state: string; ssid: string; address: string; error: string; attempts: number; mdns: boolean }
export const networkModes: Record<string,string> = { off: "Wi-Fi 未开启", hotspot: "设备自带热点", mobile: "移动 Wi-Fi · U60 Pro", home: "家庭 Wi-Fi · 小米" };
export const networkStates: Record<string,string> = { off: "已关闭", connecting: "连接中", connected: "已连接", failed: "连接失败" };
export const networkErrors: Record<string,string> = { network_not_found: "未找到网络，请检查 2.4 GHz Wi-Fi 是否开启", authentication_failed: "认证失败，请检查密码及路由器安全设置", connection_timeout: "连接或获取 IP 超时", connection_lost: "连接中断", ip_address_lost: "IP 地址失效", profile_not_configured: "尚未保存此 Wi-Fi 配置", connection_start_failed: "连接启动失败" };
export function profilePayload(profiles: NetworkProfiles, profile: ProfileName, ssid: string, password: string, open: boolean) {
  if (!ssid || new TextEncoder().encode(ssid).length > 32) throw Error("Wi-Fi 名称应为 1–32 字节");
  const payload: { expectedRevision: number; profile: ProfileName; ssid: string; password?: string } = { expectedRevision: profiles.revision, profile, ssid };
  if (open) payload.password = "";
  else if (password) {
    const size = new TextEncoder().encode(password).length;
    if (size < 8 || size > 63) throw Error("Wi-Fi 密码应为 8–63 字节");
    payload.password = password;
  } else if (ssid !== profiles[profile].ssid || !profiles[profile].hasPassword) throw Error("请输入密码，或明确选择开放网络");
  return payload;
}
