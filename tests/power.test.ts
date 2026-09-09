import {it,expect} from "vitest";
import {parsePowerHistory,runtimeEstimate,chargingSessions,timeToFull,type PowerSample} from "../web/src/power";
const start=1788941100;
function sample(n:number,percent:number,charge:PowerSample["charge"]=0,context=0):PowerSample{
  return {id:n+1,at:start+n*3600,boot:1,uptime:n*3600,mv:3900,percent,charge,context,reason:0};
}
it("rejects corrupt history and preserves observation sequence",()=>{
 const parsed=parsePowerHistory({schema:1,revision:1,capacity:512,healthy:true,samples:[[1,start,1,0,3900,60,0,0,0]]});
 expect(parsed.samples[0].percent).toBe(60);
 expect(()=>parsePowerHistory({schema:1,revision:0,capacity:512,healthy:true,samples:[[1,start,1,0,3900,60,0,0,0]]})).toThrow();
});
it("refuses sparse, flat, charging and invalid-time observations",()=>{
 const steady=Array.from({length:12},(_,n)=>sample(n,80));
 expect(runtimeEstimate(steady,80,start+12*3600).available).toBe(false);
 expect(runtimeEstimate([sample(0,80),sample(1,70)],70,start+3600).available).toBe(false);
 expect(runtimeEstimate(steady.map(s=>({...s,charge:2 as const})),80,start+12*3600).available).toBe(false);
 expect(runtimeEstimate(steady.map(s=>({...s,at:0})),80,start+12*3600).available).toBe(false);
});
it("estimates a bounded range from adequate real discharge samples",()=>{
 const rows=Array.from({length:14},(_,n)=>sample(n,90-n));
 const result=runtimeEstimate(rows,77,start+14*3600);
 expect(result.available).toBe(true);
 if(result.available){expect(result.lowHours).toBeLessThan(72);expect(result.highHours).toBeGreaterThan(72);expect(result.spanHours).toBe(12);}
});
it("does not join opposite sides of a clock reset, cold start or usage change",()=>{
 for(const key of ["reason","context"] as const){
  const rows=Array.from({length:12},(_,n)=>({...sample(n,90-n),[key]:n>=6?(key==="reason"?3:1):0}));
  expect(runtimeEstimate(rows,79,start+12*3600).available).toBe(false);
 }
 const rows=Array.from({length:12},(_,n)=>({...sample(n,90-n),reason:n===6?2:0}));
 expect(runtimeEstimate(rows,79,start+12*3600).available).toBe(false);
});
it("marks a full-only or interrupted charge as incomplete",()=>{
 const sessions=chargingSessions([sample(0,100,4),sample(1,99,0),{...sample(2,50,2),reason:2},sample(3,80,2),{...sample(4,95,2),reason:3}],start+5*3600);
 expect(sessions[0].partial).toBe(true);expect(sessions[0].fullAt).toBe(start);
 expect(sessions[1].interrupted).toBe(true);
 expect(timeToFull(sessions,60).available).toBe(false);
});
it("derives completed charging records and predicts from two observed curves",()=>{
 const rows=[sample(0,40),sample(1,40,2),sample(2,60,2),sample(3,80,3),sample(4,100,4),sample(5,100),sample(6,40,2),sample(7,60,2),sample(8,80,3),sample(9,100,4),sample(10,100)];
 const sessions=chargingSessions(rows,start+11*3600);
 expect(sessions).toHaveLength(2);expect(sessions.every(s=>!s.partial&&!s.interrupted&&s.fullAt)).toBe(true);
 const result=timeToFull(sessions,60);expect(result.available).toBe(true);
 if(result.available){expect(result.lowHours).toBe(1.6);expect(result.highHours).toBe(2.5);}
 expect(timeToFull(sessions.slice(0,1),60).available).toBe(false);
 expect(timeToFull(sessions,100).available).toBe(false);
});

import estimateFixtures from "./fixtures/power-estimates.json";
it("keeps device and browser forecast fixtures aligned",()=>{
 for(const fixture of estimateFixtures){
  const rows=fixture.samples as PowerSample[];
  const result=fixture.kind==="runtime"?runtimeEstimate(rows,fixture.percent,fixture.now):timeToFull(chargingSessions(rows,fixture.now),fixture.percent);
  expect(result.available,fixture.name).toBe(fixture.available);
  if(result.available){expect(result.lowHours).toBeCloseTo(fixture.low!,9);expect(result.highHours).toBeCloseTo(fixture.high!,9);}
 }
});
