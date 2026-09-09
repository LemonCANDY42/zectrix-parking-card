import { afterEach, beforeEach, describe, expect, it, vi } from "vitest";
import { request } from "../web/src/transport";

describe("HTTP authorization errors", () => {
  beforeEach(() => vi.stubGlobal("window", {}));
  afterEach(() => vi.unstubAllGlobals());
  it.each([
    [403, "访问来源被拒绝"],
    [431, "浏览器请求头过大"],
    [503, "设备管理窗口已关闭"],
    [500, "HTTP 500"],
  ])("identifies HTTP %i instead of claiming a lost Wi-Fi connection", async (status, message) => {
    vi.stubGlobal("fetch", vi.fn().mockResolvedValue(new Response("rejected", { status })));
    await expect(request("claim.begin", {code: "123456"})).rejects.toThrow(message);
  });
  it("shows the rejected request metadata without calling it a dropped connection", async () => {
    vi.stubGlobal("fetch", vi.fn().mockResolvedValue(Response.json({error: "origin_rejected", host: "192.168.4.1", origin: "null"}, {status: 403})));
    await expect(request("claim.begin", {code: "123456"})).rejects.toThrow("来源：null");
  });
  it("passes a successful authorization request and preserves the matching response", async () => {
    vi.stubGlobal("fetch", vi.fn().mockImplementation(async (_url, options) => {
      const envelope = JSON.parse(options.body);
      return Response.json({v: 1, id: envelope.id, ok: true, data: {claimId: "example"}});
    }));
    await expect(request("claim.begin", {code: "123456"})).resolves.toEqual({claimId: "example"});
  });
});
