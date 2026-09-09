import { expect, it } from "vitest";
import { emptyState, dualPhoneParkingCard, qrPayload, validate, copyRefreshRules, refreshRules, clockCard } from "../web/src/model";
import { parseDailyTimes, refreshSummary } from "../web/src/refresh";
import { qrLayout } from "../web/src/render";
it("derives each dial QR from its own visible phone and rejects broken links", () => {
  const c = dualPhoneParkingCard(), s = emptyState();
  s.cards = [c]; s.activeId = c.id;
  validate(s);
  const qr = c.items.filter(i => i.type === "qr");
  expect(qr.map(i => qrPayload(c,i))).toEqual(["tel:13800000000", "tel:13900000000"]);
  c.items.find(i=>i.id === qr[0].phoneId)!.text = "+65 8123 4567";
  expect(qrPayload(c,qr[0])).toBe("tel:+6581234567");
  expect(qrPayload(c,qr[1])).toBe("tel:13900000000");
  for (const i of qr) expect(qrLayout(qrPayload(c,i),i.w,i.h).scale).toBeGreaterThanOrEqual(2);
  const restored = JSON.parse(JSON.stringify(s));
  validate(restored);
  c.items = c.items.filter(i=>i.id !== qr[0].phoneId);
  expect(()=>validate(s)).toThrow("电话号码已被删除");
});
it("does not allow dial payload injection through the phone field", () => {
  const c = dualPhoneParkingCard(), q = c.items.find(i=>i.phoneId)!;
  c.items.find(i=>i.id === q.phoneId)!.text = "13800000000;ext=123";
  expect(()=>qrPayload(c,q)).toThrow("电话号码");
});
it("rejects invalid daily times instead of silently rolling over minutes", () => {
  expect(parseDailyTimes("18:00，08:00,18:00")).toEqual([480,1080]);
  expect(parseDailyTimes("")).toEqual([]);
  for (const v of ["08:99", "24:00", "12:00:59", "8", "garbage"]) expect(()=>parseDailyTimes(v)).toThrow();
});
it("summarizes only effective automatic rules and cross-midnight quiet time", () => {
  const s = emptyState().settings;
  s.triggerMask = 1 | 4;
  expect(refreshSummary(s)).toContain("自动刷新已关闭");
  s.intervalSeconds = 600;
  s.quietEnabled = true;
  expect(refreshSummary(s)).toContain("每 10 分钟");
  expect(refreshSummary(s)).toContain("22:00–07:00");
  s.quietEnd = s.quietStart;
  expect(refreshSummary(s)).not.toContain("暂停");
});

it("inherits device rules until opted out and round-trips independent per-card schedules",()=>{
 const state=emptyState(),a=clockCard("digital"),b=clockCard("analog");state.cards=[a,b];state.activeId=a.id;
 expect(refreshRules(state.settings,a)).toBe(state.settings);
 a.refresh=copyRefreshRules(state.settings);a.refresh.intervalSeconds=300;a.refresh.dailyMinutes=[480];a.refresh.triggerMask|=16;
 state.settings.intervalSeconds=900;
 expect(refreshRules(state.settings,a).intervalSeconds).toBe(300);
 expect(refreshRules(state.settings,b).intervalSeconds).toBe(900);
 expect(state.settings.dailyMinutes).toEqual([]);
 const restored=JSON.parse(JSON.stringify(state));expect(()=>validate(restored)).not.toThrow();
 a.refresh.intervalSeconds=10;expect(()=>validate(state)).toThrow("刷新间隔");a.refresh.intervalSeconds=300;
 delete a.refresh;expect(refreshRules(state.settings,a)).toBe(state.settings);
});
