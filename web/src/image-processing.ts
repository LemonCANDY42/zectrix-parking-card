/** Local, deterministic NOTE4 image pipeline. No device schema or remote service. */
export type ImageStyle = "photo" | "ordered" | "ink" | "outline" | "gray";
export const imageStyles: Record<ImageStyle,string> = {
  photo:"照片点阵", ordered:"复古网点", ink:"黑白版画", outline:"轮廓线稿", gray:"细腻灰阶",
};
export interface ImageAdjustments {
  style: ImageStyle;
  brightness: number;
  contrast: number;
  threshold: number;
  invert: boolean;
  autoLevels: boolean;
}
export const defaultAdjustments = (): ImageAdjustments => ({style:"photo",brightness:0,contrast:0,threshold:128,invert:false,autoLevels:false});
const clamp=(v:number)=>Math.max(0,Math.min(255,v));
export function placement(sw:number,sh:number,w:number,h:number,cover:boolean,zoom:number,x:number,y:number) {
  const scale=(cover?Math.max(w/sw,h/sh):Math.min(w/sw,h/sh))*zoom;
  const dw=sw*scale,dh=sh*scale;
  return {x:(w-dw)*x,y:(h-dh)*y,w:dw,h:dh};
}
export function processImage(rgba:Uint8ClampedArray,w:number,h:number,a:ImageAdjustments):Uint8ClampedArray {
  if(!Number.isInteger(w)||!Number.isInteger(h)||w<1||h<1||w>400||h>300||rgba.length!==w*h*4)throw Error("图片尺寸不正确");
  const values=new Float32Array(w*h),hist=new Uint32Array(256);
  for(let p=0;p<values.length;p++){
    const alpha=rgba[p*4+3]/255;
    const v=(rgba[p*4]*.2126+rgba[p*4+1]*.7152+rgba[p*4+2]*.0722)*alpha+255*(1-alpha);
    values[p]=v;hist[Math.round(v)]++;
  }
  let lo=0,hi=255;
  if(a.autoLevels){
    const tail=values.length*.01;let n=0;
    while(lo<254 && n+hist[lo]<=tail)n+=hist[lo++];
    n=0;while(hi>lo && n+hist[hi]<=tail)n+=hist[hi--];
    if(hi-lo<16){lo=0;hi=255;}
  }
  const c=a.contrast*2.55,factor=(259*(c+255))/(255*(259-c));
  for(let p=0;p<values.length;p++)values[p]=clamp(factor*((values[p]-lo)*255/(hi-lo)-128)+128+a.brightness*2.55);
  if(a.style==="outline") {
    const source=values.slice();
    const at=(x:number,y:number)=>source[Math.max(0,Math.min(h-1,y))*w+Math.max(0,Math.min(w-1,x))];
    for(let y=0;y<h;y++)for(let x=0;x<w;x++){
      const gx=-at(x-1,y-1)+at(x+1,y-1)-2*at(x-1,y)+2*at(x+1,y)-at(x-1,y+1)+at(x+1,y+1);
      const gy=-at(x-1,y-1)-2*at(x,y-1)-at(x+1,y-1)+at(x-1,y+1)+2*at(x,y+1)+at(x+1,y+1);
      values[y*w+x]=255-clamp(Math.hypot(gx,gy));
    }
  }
  const result=new Uint8ClampedArray(w*h*4),bayer=[0,8,2,10,12,4,14,6,3,11,1,9,15,7,13,5];
  for(let y=0;y<h;y++)for(let ix=0;ix<w;ix++) {
    // Serpentine error diffusion avoids a persistent one-sided directional bias.
    const dir=y%2?-1:1,x=dir===1?ix:w-1-ix,p=y*w+x,v=clamp(values[p]);
    const threshold=a.style==="ordered"?a.threshold+(bayer[(y%4)*4+x%4]-7.5)*16:a.threshold;
    let q=a.style==="gray"?Math.round(v/17)*17:v>=254?255:v<=0?0:v>threshold?255:0;
    if(a.style==="photo") {
      const error=v-q;
      const spread=(dx:number,dy:number,weight:number)=>{const nx=x+dx,ny=y+dy;if(nx>=0&&nx<w&&ny<h)values[ny*w+nx]+=error*weight/16;};
      spread(dir,0,7);spread(-dir,1,3);spread(0,1,5);spread(dir,1,1);
    }
    if(a.invert)q=255-q;
    result.set([q,q,q,255],p*4);
  }
  return result;
}

/** PNG grayscale depth 1/4; stored DEFLATE keeps even worst-case data under 81 KB base64. */
export function encodeImagePng(rgba:Uint8ClampedArray,w:number,h:number,gray:boolean):Uint8Array {
  if(w<1||w>400||h<1||h>300||!Number.isInteger(w)||!Number.isInteger(h)||rgba.length!==w*h*4)throw Error("图片尺寸不正确");
  const depth=gray?4:1,stride=Math.ceil(w*depth/8),raw=new Uint8Array((stride+1)*h);
  for(let y=0;y<h;y++)for(let x=0;x<w;x++){
    const v=rgba[(y*w+x)*4],sample=gray?Math.round(v/17):v>=128?1:0;
    raw[y*(stride+1)+1+Math.floor(x*depth/8)]|=sample<<(8-depth-(x*depth%8));
  }
  const be=(v:number)=>new Uint8Array([v>>>24,v>>>16,v>>>8,v]);
  const join=(parts:Uint8Array[])=>{const out=new Uint8Array(parts.reduce((n,p)=>n+p.length,0));let at=0;for(const p of parts){out.set(p,at);at+=p.length;}return out;};
  let aa=1,bb=0;for(const v of raw){aa=(aa+v)%65521;bb=(bb+aa)%65521;}
  // NOTE4's largest grayscale row stream is 60300 bytes: one stored block.
  const n=raw.length,z=join([new Uint8Array([0x78,0x01,1,n&255,n>>>8,(~n)&255,((~n)>>>8)&255]),raw,be((bb<<16)|aa)]);
  const chunk=(name:string,data:Uint8Array)=>{
    const payload=join([new TextEncoder().encode(name),data]);let crc=0xffffffff;
    for(const byte of payload){crc^=byte;for(let b=0;b<8;b++)crc=(crc>>>1)^((crc&1)?0xedb88320:0);}
    return join([be(data.length),payload,be((crc^0xffffffff)>>>0)]);
  };
  return join([new Uint8Array([137,80,78,71,13,10,26,10]),chunk("IHDR",join([be(w),be(h),new Uint8Array([depth,0,0,0,0])])),chunk("IDAT",z),chunk("IEND",new Uint8Array())]);
}
