import {beforeAll,expect,it} from "vitest";
import {execFileSync} from "node:child_process";
import {readFileSync} from "node:fs";
import {clockLines,clockPixels} from "../web/src/clock";
import type {Item} from "../web/src/model";
import fixtures from "./clock/fixtures.json";
beforeAll(()=>{execFileSync("bash",["scripts/render-clock-fixtures.sh"],{stdio:"pipe"});},30000);
it.each(fixtures)("matches production device pixels: $name", f=>{
 const item={...f,id:f.name,type:"clock",x:0,y:0} as Item;
 expect(clockPixels(item,f)).toEqual(new Uint8Array(readFileSync(`.tmp/tests/clock-${f.name}.bin`)));
});
it("keeps elapsed time nonnegative and requires a recorded parking timestamp",()=>{
 const item={format:"elapsed"} as Item;
 expect(clockLines(item,{now:100,parked:200,updated:0,timezone:480})).toEqual(["0:00"]);
 expect(clockLines(item,{now:100,parked:0,updated:0,timezone:480})).toEqual(["--:--"]);
 expect(clockLines(item,{now:100000,parked:60,updated:0,timezone:480})).toEqual(["27:45"]);
});
