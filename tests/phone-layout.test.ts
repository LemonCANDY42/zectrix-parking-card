import {describe,it,expect} from "vitest";
import {phoneLayout} from "../web/src/phone-layout";
import {dualPhoneParkingCard,parkingCard,qrPayload} from "../web/src/model";
const measure=(text:string,m:{size:number})=>Math.ceil(text.length*m.size/2);
describe("complete phone rendering",()=>{
  it("fits a prefixed number in an existing dual-phone frame without altering its QR",()=>{
    const c=dualPhoneParkingCard(),p=c.items.find(i=>i.type==="phone")!;
    p.text="+86 13800138000";p.w=180;p.h=30;p.fontSize=24;
    const layout=phoneLayout(p,measure);
    expect(layout.metrics.size).toBe(23);
    expect(layout.lines).toEqual([p.text]);
    expect(layout.metrics.size).toBeLessThanOrEqual(p.h);
    expect(measure(layout.lines[0],layout.metrics)+1).toBeLessThanOrEqual(p.w);
    expect(qrPayload(c,c.items.find(i=>i.phoneId===p.id)!)).toBe("tel:+8613800138000");
    expect(p.fontSize).toBe(24);
  });
  it("honors every intermediate manual pixel size",()=>{
    const p=dualPhoneParkingCard().items.find(i=>i.type==="phone")!;
    p.autoFit=false;p.w=300;p.h=40;
    for(const size of [20,21,23,24,25,28]) {
      p.fontSize=size;const result=phoneLayout(p,measure);
      expect(result.metrics.size).toBe(size);expect(result.fits).toBe(true);
    }
  });
  it("honors a manual size even when the bounds need adjustment",()=>{
    const p=dualPhoneParkingCard().items.find(i=>i.type==="phone")!;
    p.autoFit=false;p.fontSize=48;
    const result=phoneLayout(p,measure);
    expect(result.metrics.size).toBe(48);
    expect(result.fits).toBe(false);
    expect(result.lines.join("")).toBe(p.text);
    p.h=result.requiredHeight;
    expect(phoneLayout(p,measure).fits).toBe(true);
  });
  it("uses a 24 pixel default that also fits a country prefix",()=>{
    const p=dualPhoneParkingCard().items.find(i=>i.type==="phone")!;
    expect(phoneLayout(p,measure).metrics.size).toBe(24);
    p.text="+86 13800138000";expect(phoneLayout(p,measure).metrics.size).toBe(24);
  });
  it("preserves explicit lines on the original tall layout",()=>{
    const p=parkingCard().items.find(i=>i.type==="phone")!;
    const result=phoneLayout(p,measure);
    expect(result.lines).toEqual(["138","0000 0000"]);
    expect(result.metrics.size).toBe(30);
  });
  it("accounts for bold overhang and refuses impossible bounds",()=>{
    const p=dualPhoneParkingCard().items.find(i=>i.type==="phone")!;
    p.text="1";p.w=4;p.h=8;
    expect(()=>phoneLayout(p,measure)).toThrow("手机号框太小");
    p.bold=false;expect(phoneLayout(p,measure).lines).toEqual(["1"]);
  });
  it("retains all digits when wrapping and uses intermediate integer pixel sizes",()=>{
    const p=dualPhoneParkingCard().items.find(i=>i.type==="phone")!;
    p.text="+123456789012345";p.w=80;p.h=60;p.font="fusion";
    const result=phoneLayout(p,measure);
    expect(result.lines.join("")).toBe(p.text);
    expect(Number.isInteger(result.metrics.size)).toBe(true);
    expect(result.metrics.size%12).not.toBe(0);
    expect(result.metrics.size+(result.lines.length-1)*result.lineHeight).toBeLessThanOrEqual(p.h);
  });
});
