import {describe,it,expect} from "vitest";
import {composePhone,splitPhone} from "../web/src/phone";
import {phoneUri} from "../web/src/model";
describe("country calling code editor",()=>{
  it("preserves legacy local and unsupported international text on opening",()=>{
    expect(splitPhone("138 0013 8000")).toEqual({country:"",local:"138 0013 8000"});
    expect(splitPhone("+800 12345678").local).toBe("+800 12345678");
    expect(composePhone("","138 0013 8000")).toBe("138 0013 8000");
  });
  it("produces matching display and dial numbers",()=>{
    const number=composePhone("CN","13800138000");
    expect(number).toBe("+86 13800138000");
    expect(phoneUri(number)).toBe("tel:+8613800138000");
    expect(splitPhone(number)).toEqual({country:"CN",local:"13800138000"});
    expect(composePhone("SG","8123 4567")).toBe("+65 81234567");
  });
  it("handles national prefixes and avoids duplicate international prefixes",()=>{
    expect(composePhone("GB","07911 123456")).toBe("+44 7911123456");
    expect(composePhone("CN","+86 13800138000")).toBe("+86 13800138000");
    expect(composePhone("IT","02 36618 300")).toBe("+39 0236618300");
  });
  it("rejects mismatched calling codes and malformed input",()=>{
    expect(()=>composePhone("CN","+65 81234567")).toThrow();
    expect(()=>composePhone("CN","123")).toThrow();
    expect(()=>composePhone("CN","call 13800138000")).toThrow();
  });
});
