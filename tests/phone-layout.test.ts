import {describe,it,expect} from "vitest";
import {phoneLayout} from "../web/src/phone-layout";
import {dualPhoneParkingCard,parkingCard,qrPayload} from "../web/src/model";
const measure=(text:string,m:{size:number})=>text.length*m.size/2;
describe("complete phone rendering",()=>{
  it("fits a prefixed number in an existing dual-phone frame without altering its QR",()=>{
    const c=dualPhoneParkingCard(),p=c.items.find(i=>i.type==="phone")!;
    p.text="+86 13800138000";
    const layout=phoneLayout(p,measure);
    expect(layout.metrics.size).toBe(16);
    expect(layout.lines).toEqual([p.text]);
    expect(layout.metrics.size).toBeLessThanOrEqual(p.h);
    expect(measure(layout.lines[0],layout.metrics)+1).toBeLessThanOrEqual(p.w);
    expect(qrPayload(c,c.items.find(i=>i.phoneId===p.id)!)).toBe("tel:+8613800138000");
    expect(p.fontSize).toBe(24);
  });
  it("preserves explicit lines on the original tall layout",()=>{
    const p=parkingCard().items.find(i=>i.type==="phone")!;
    const result=phoneLayout(p,measure);
    expect(result.lines).toEqual(["138","0000 0000"]);
    expect(result.metrics.size).toBe(32);
  });
  it("accounts for bold overhang and refuses impossible bounds",()=>{
    const p=dualPhoneParkingCard().items.find(i=>i.type==="phone")!;
    p.text="1";p.w=8;p.h=16;
    expect(()=>phoneLayout(p,measure)).toThrow("手机号框太小");
    p.bold=false;expect(phoneLayout(p,measure).lines).toEqual(["1"]);
  });
  it("retains all digits when wrapping and uses integer native font scales",()=>{
    const p=dualPhoneParkingCard().items.find(i=>i.type==="phone")!;
    p.text="+123456789012345";p.w=80;p.h=60;p.font="fusion";
    const result=phoneLayout(p,measure);
    expect(result.lines.join("")).toBe(p.text);
    expect(result.metrics.size%12).toBe(0);
    expect(result.metrics.size+(result.lines.length-1)*result.lineHeight).toBeLessThanOrEqual(p.h);
  });
});
