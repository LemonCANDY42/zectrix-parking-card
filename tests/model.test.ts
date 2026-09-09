import { describe, it, expect } from "vitest";
import {
  emptyState,
  parkingCard,
  bindQrPhone,
  qrPayload,
  validate,
  parseImport,
} from "../web/src/model";
import { packPixels, unpackPixels, qrLayout } from "../web/src/render";
describe("editable device documents", () => {
  const state = () => {
    const s = emptyState(),
      c = parkingCard();
    s.cards = [c];
    s.activeId = c.id;
    return s;
  };
  it("accepts the default public parking card", () =>
    expect(() => validate(state())).not.toThrow());
  it("rejects duplicate identities and out of bounds items", () => {
    const s = state();
    s.cards.push(structuredClone(s.cards[0]));
    expect(() => validate(s)).toThrow();
    s.cards.pop();
    s.cards[0].items[0].x = 399;
    expect(() => validate(s)).toThrow();
  });
  it("protects the reserved recovery key and gray clock boundary", () => {
    const s = state();
    s.settings.buttons["ok.long"] = "none";
    expect(() => validate(s)).toThrow();
    delete s.settings.buttons["ok.long"];
    s.cards[0].mode = "gray";
    s.cards[0].items[0].type = "clock";
    expect(() => validate(s)).toThrow();
  });
  it("imports editable documents without accepting unsupported schemas", () => {
    const s = state();
    expect(parseImport(JSON.stringify(s))).toEqual(s);
    expect(() => parseImport(JSON.stringify({ ...s, schema: 2 }))).toThrow();
  });
});
describe("device raster format", () => {
  it("round trips all gray levels in high nibble first order", () => {
    const bytes = new Uint8Array(60000);
    for (let i = 0; i < bytes.length; i++) bytes[i] = i % 256;
    expect(packPixels(unpackPixels(bytes, true), true, 160, false)).toEqual(
      bytes,
    );
  });
  it("preserves pure QR black and white with dithering", () => {
    const bytes = new Uint8Array(15000);
    for (let i = 0; i < bytes.length; i++) bytes[i] = i % 256;
    expect(packPixels(unpackPixels(bytes, false), false, 160, true)).toEqual(
      bytes,
    );
  });
  it("keeps four quiet modules and at least two pixels per module", () => {
    const l = qrLayout("tel:13800000000", 180, 180);
    expect(l.scale).toBeGreaterThanOrEqual(2);
    expect(l.size).toBe((l.qr.modules.size + 8) * l.scale);
    expect(() => qrLayout("a".repeat(600), 50, 50)).toThrow();
  });
});

it("rejects malformed editable attributes before rendering imported data", () => {
  const state = emptyState(),
    card = parkingCard();
  state.cards = [card];
  state.activeId = card.id;
  const bad = JSON.parse(JSON.stringify(state));
  bad.cards[0].items[0].fontSize = '" onfocus=alert(1)';
  expect(() => validate(bad)).toThrow();
  bad.cards[0].items[0].fontSize = 20;
  bad.settings.buttons["unexpected-key"] = "none";
  expect(() => validate(bad)).toThrow();
});

it("switches a QR between live phone binding and independent text without a stale second payload", () => {
  const card = parkingCard(), qr = card.items.find(i => i.type === "qr")!, phone = card.items.find(i => i.type === "phone")!;
  bindQrPhone(card, qr, phone.id);
  expect(qr.text).toBeUndefined();
  phone.text = "139 1234 5678";
  expect(qrPayload(card, qr)).toBe("tel:13912345678");
  bindQrPhone(card, qr);
  expect(qr.phoneId).toBeUndefined();
  expect(qr.text).toBe("tel:13912345678");
  phone.text = "13800000000";
  expect(qrPayload(card, qr)).toBe("tel:13912345678");
  const before = structuredClone(qr);
  expect(() => bindQrPhone(card, qr, "missing")).toThrow();
  expect(qr).toEqual(before);
});

it("validates optional phone fitting mode without changing legacy documents",()=>{
  const s=emptyState(),c=parkingCard();s.cards=[c];s.activeId=c.id;
  const phone=c.items.find(i=>i.type==="phone")!;
  phone.autoFit=false;expect(()=>validate(s)).not.toThrow();
  (phone as any).autoFit="false";expect(()=>validate(s)).toThrow();
  delete phone.autoFit;c.items.find(i=>i.type==="text")!.autoFit=true;
  expect(()=>validate(s)).toThrow();
});
