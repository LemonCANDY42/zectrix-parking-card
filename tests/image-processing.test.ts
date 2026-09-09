import {describe,it,expect} from "vitest";
import {inflateSync} from "node:zlib";
import {processImage,defaultAdjustments,placement,encodeImagePng,type ImageStyle} from "../web/src/image-processing";
const pixels=(w:number,h:number,value:number,alpha=255)=>new Uint8ClampedArray(Array.from({length:w*h},()=>[value,value,value,alpha]).flat());
describe("local image preparation",()=>{
  it("composites transparency onto white and quantizes gray to the panel palette",()=>{
    expect([...processImage(pixels(2,2,0,0),2,2,defaultAdjustments())]).toEqual([...pixels(2,2,255)]);
    const out=processImage(pixels(4,3,125),4,3,{...defaultAdjustments(),style:"gray"});
    expect(out[0]).toBe(119);expect(out[3]).toBe(255);
  });
  it("error diffusion retains midtone coverage and all binary presets emit exact endpoints",()=>{
    const input=pixels(100,100,128),photo=processImage(input,100,100,defaultAdjustments());
    let white=0;for(let i=0;i<photo.length;i+=4)white+=photo[i]/255;
    expect(white/10000).toBeGreaterThan(.48);expect(white/10000).toBeLessThan(.52);
    for(const style of ["photo","ordered","ink","outline"] as ImageStyle[]){const out=processImage(input,100,100,{...defaultAdjustments(),style});for(let p=0;p<out.length;p+=4)expect([0,255]).toContain(out[p]);}
  });
  it("outline keeps flat areas blank and finds a high-contrast boundary",()=>{
    const input=pixels(12,10,255);for(let y=0;y<10;y++)for(let x=0;x<6;x++)input.set([0,0,0,255],(y*12+x)*4);
    const out=processImage(input,12,10,{...defaultAdjustments(),style:"outline"});
    expect(out[(5*12+2)*4]).toBe(255);expect(out[(5*12+5)*4]).toBe(0);expect(out[(5*12+9)*4]).toBe(255);
  });
  it("level adjustment is stable for flat input and inversion swaps endpoints",()=>{
    const a={...defaultAdjustments(),autoLevels:true};
    expect(processImage(pixels(8,8,255),8,8,a)[0]).toBe(255);
    expect(processImage(pixels(8,8,255),8,8,{...a,invert:true})[0]).toBe(0);
  });
  it("preserves aspect ratio in contain and bounds focal crop in cover",()=>{
    expect(placement(600,300,400,300,false,1,.5,.5)).toEqual({x:0,y:50,w:400,h:200});
    expect(placement(600,300,400,300,true,1,1,.5)).toEqual({x:-200,y:0,w:600,h:300});
  });
  it("encodes a bounded standards-shaped PNG whose zlib data passes an independent inflater",()=>{
    for(const gray of [false,true]){
      const w=399,h=299,input=pixels(w,h,gray?119:255),png=encodeImagePng(input,w,h,gray),buffer=Buffer.from(png);
      expect([...png.slice(0,8)]).toEqual([137,80,78,71,13,10,26,10]);
      expect(buffer.readUInt32BE(16)).toBe(w);expect(buffer.readUInt32BE(20)).toBe(h);expect(png[24]).toBe(gray?4:1);
      const idatLength=buffer.readUInt32BE(33),raw=inflateSync(png.slice(41,41+idatLength));
      const stride=Math.ceil(w*(gray?4:1)/8);expect(raw.length).toBe((stride+1)*h);expect(raw[0]).toBe(0);expect(raw[1]).toBe(gray?0x77:0xff);
      expect(raw[stride]).toBe(gray?0x70:0xfe);expect(png.length*4/3+22).toBeLessThan(81000);
    }
  });
});
