import type { RefreshRules, Card } from "./model";
export const minuteText = (v: number) => `${String(Math.floor(v / 60)).padStart(2, "0")}:${String(v % 60).padStart(2, "0")}`;
export function parseDailyTimes(text: string): number[] {
  const values = text.split(/[,，]/).map((v) => v.trim()).filter(Boolean);
  if (values.some((v) => !/^([01]\d|2[0-3]):[0-5]\d$/.test(v))) throw Error("每日时刻请按 08:00,18:00 填写");
  return [...new Set(values.map((v) => Number(v.slice(0,2)) * 60 + Number(v.slice(3))))].sort((a,b) => a-b);
}
export function refreshSummary(s: RefreshRules, c?: Card): string {
  const rules: string[] = [];
  if (s.triggerMask & 2) rules.push("保存后更新屏幕");
  if (s.intervalSeconds) rules.push(`每 ${s.intervalSeconds % 60 ? s.intervalSeconds + " 秒" : s.intervalSeconds / 60 + " 分钟"}检查更新`);
  if (s.dailyMinutes.length) rules.push(`每日 ${s.dailyMinutes.map(minuteText).join("、")} 检查更新`);
  if (s.triggerMask & 8) rules.push("充电状态变化时检查更新");
  if (s.triggerMask & 16 && c?.items.some((i) => i.type === "clock" && ["time", "date", "datetime", "weekday", "elapsed"].includes(i.format ?? ""))) rules.push("当前页面的时钟每分钟更新");
  let text = rules.length ? rules.join("；") + "。" : "自动刷新已关闭，请手动更新屏幕。";
  if (s.quietEnabled && s.quietStart !== s.quietEnd) text += ` ${minuteText(s.quietStart)}–${minuteText(s.quietEnd)} 暂停自动刷新。`;
  return text;
}
