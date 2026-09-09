import { describe, it, expect } from "vitest";
import { profilePayload, type NetworkProfiles } from "../web/src/network";
const profiles: NetworkProfiles = { revision: 7, mobile: {ssid: "Travel", hasPassword: true}, home: {ssid: "", hasPassword: false} };
describe("network credentials", () => {
  it("preserves a password without returning or re-entering it", () => {
    expect(profilePayload(profiles,"mobile","Travel","",false)).toEqual({expectedRevision:7,profile:"mobile",ssid:"Travel"});
  });
  it("never reuses another SSID's password and requires explicit open-network selection", () => {
    expect(() => profilePayload(profiles,"mobile","Different","",false)).toThrow();
    expect(profilePayload(profiles,"mobile","Different","",true).password).toBe("");
  });
  it("checks UTF-8 byte limits rather than JavaScript character counts", () => {
    expect(() => profilePayload(profiles,"home","家".repeat(11),"example-pass",false)).toThrow();
    expect(() => profilePayload(profiles,"home","House","密".repeat(22),false)).toThrow();
    expect(profilePayload(profiles,"home","House","密".repeat(3),false).password).toBe("密密密");
  });
});
