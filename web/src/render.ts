import {phoneLayout} from "./phone-layout";
import { qrPayload } from "./model";
import QRCode from "qrcode";
import type { Card, Item } from "./model";
import { fontMetrics, loadFonts } from "./fonts";
import { clockPixels, type ClockTime } from "./clock";

export function packPixels(
  rgba: Uint8ClampedArray,
  gray: boolean,
  threshold: number,
  dither: boolean,
): Uint8Array {
  const result = new Uint8Array(gray ? 60000 : 15000);
  const bayer = [0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5];
  for (let p = 0; p < 120000; p++) {
    const a = rgba[p * 4 + 3] / 255;
    const l =
      (rgba[p * 4] * 0.2126 +
        rgba[p * 4 + 1] * 0.7152 +
        rgba[p * 4 + 2] * 0.0722) *
        a +
      255 * (1 - a);
    if (gray) result[p >> 1] |= Math.round(l / 17) << (p & 1 ? 0 : 4);
    else {
      const offset = dither
        ? (bayer[(Math.floor(p / 400) % 4) * 4 + (p % 4)] - 7.5) * 12
        : 0;
      // Exact white/black (including QR modules) must remain exact under dithering.
      const white = l >= 254 || (l > 0 && l > threshold + offset);
      if (white) result[p >> 3] |= 0x80 >> (p & 7);
    }
  }
  return result;
}
export function unpackPixels(
  bytes: Uint8Array,
  gray: boolean,
): Uint8ClampedArray {
  const out = new Uint8ClampedArray(400 * 300 * 4);
  for (let p = 0; p < 120000; p++) {
    const v = gray
      ? ((bytes[p >> 1] >> (p & 1 ? 0 : 4)) & 15) * 17
      : ((bytes[p >> 3] >> (7 - (p & 7))) & 1) * 255;
    out.set([v, v, v, 255], p * 4);
  }
  return out;
}
export function toBase64(bytes: Uint8Array) {
  let text = "";
  for (let i = 0; i < bytes.length; i += 8192)
    text += String.fromCharCode(...bytes.subarray(i, i + 8192));
  return btoa(text);
}
export function fromBase64(text: string) {
  return Uint8Array.from(atob(text), (c) => c.charCodeAt(0));
}
export function qrLayout(text: string, w: number, h: number) {
  const qr = QRCode.create(text, { errorCorrectionLevel: "Q" });
  const modules = qr.modules.size + 8;
  const scale = Math.floor(Math.min(w, h) / modules);
  if (scale < 2)
    throw Error("二维码过密：请缩短内容或放大二维码，至少保留每模块 2 像素");
  return { qr, scale, size: scale * modules };
}
function image(src: string): Promise<HTMLImageElement> {
  return new Promise((resolve, reject) => {
    const i = new Image();
    i.onload = () => resolve(i);
    i.onerror = () => reject(Error("图片无法读取"));
    i.src = src;
  });
}
export async function render(
  card: Card,
  previewClock = true,
  timezoneMinutes = 480,
  clockTime?: Partial<ClockTime>,
): Promise<{ canvas: HTMLCanvasElement; bytes: Uint8Array; warnings:string[]; phoneSizes:Record<string,number> }> {
  await loadFonts();
  const warnings:string[]=[];
  const phoneSizes:Record<string,number>={};
  const canvas = document.createElement("canvas");
  canvas.width = 400;
  canvas.height = 300;
  const ctx = canvas.getContext("2d")!;
  ctx.fillStyle = "#fff";
  ctx.fillRect(0, 0, 400, 300);
  ctx.imageSmoothingEnabled = false;
  // Clock overlays always render last, matching firmware behavior.
  const items = [
    ...card.items.filter((i) => i.type !== "clock"),
    ...card.items.filter((i) => i.type === "clock"),
  ];
  for (const i of items) {
    ctx.save();
    ctx.beginPath();
    ctx.rect(i.x, i.y, i.w, i.h);
    ctx.clip();
    ctx.fillStyle = "#000";
    ctx.strokeStyle = "#000";
    if (i.type === "phone") {
      const layout=phoneLayout(i,(text,metrics)=>{
        ctx.font=`400 ${metrics.base}px "${metrics.family}"`;
        return Math.ceil(ctx.measureText(text).width*metrics.scale);
      });
      phoneSizes[i.id]=layout.metrics.size;
      if(!layout.fits) {
        const message=`手机号按 ${layout.metrics.size}px 显示，但文本框放不下完整号码；请加宽文本框，或将高度增加至 ${layout.requiredHeight}px，也可选择自动适配。`;
        if(!previewClock) throw Error(message);
        warnings.push(message);
      }
      const native=fontMetrics({...i,fontSize:layout.metrics.base});
      const glyphs=document.createElement("canvas");
      const ink=glyphs.getContext("2d")!;
      layout.lines.forEach((line,index)=>{
        if(!line)return;
        ctx.font=`400 ${native.size}px "${native.family}"`;
        glyphs.width=Math.max(1,Math.ceil(ctx.measureText(line).width));glyphs.height=native.size;
        ink.font=`400 ${native.size}px "${native.family}"`;ink.textBaseline="alphabetic";
        ink.fillStyle="#000";ink.fillText(line,0,native.baseline);
        // Threshold native coverage, then nearest-neighbor resize. Intermediate
        // sizes remain binary even on gray cards; browser smoothing is bypassed.
        const pixels=ink.getImageData(0,0,glyphs.width,glyphs.height);
        for(let p=0;p<pixels.data.length;p+=4) pixels.data[p+3]=pixels.data[p+3]>=128?255:0;
        ink.putImageData(pixels,0,0);
        const width=Math.ceil(glyphs.width*layout.metrics.scale);
        const y=i.y+index*layout.lineHeight;
        ctx.drawImage(glyphs,i.x,y,width,layout.metrics.size);
        if(i.bold)ctx.drawImage(glyphs,i.x+1,y,width,layout.metrics.size);
      });
    } else if (i.type === "text") {
      const metrics = fontMetrics(i), size = metrics.size;
      ctx.font = `400 ${size}px "${metrics.family}"`;
      ctx.textBaseline = "alphabetic";
      let y = i.y;
      for (const line of (i.text ?? "").split("\n")) {
        let run = "";
        for (const c of line) {
          if (ctx.measureText(run + c).width > i.w && run) {
            ctx.fillText(run, i.x, y + metrics.baseline);
            if (i.bold) ctx.fillText(run, i.x + 1, y + metrics.baseline);
            y += Math.ceil(size * 1.2);
            run = "";
          }
          run += c;
        }
        ctx.fillText(run, i.x, y + metrics.baseline);
            if (i.bold) ctx.fillText(run, i.x + 1, y + metrics.baseline);
        y += Math.ceil(size * 1.2);
      }
    } else if (i.type === "qr") {
      const { qr, scale, size } = qrLayout(qrPayload(card, i), i.w, i.h);
      const x = i.x + Math.floor((i.w - size) / 2),
        y = i.y + Math.floor((i.h - size) / 2);
      ctx.fillStyle = "#fff";
      ctx.fillRect(i.x, i.y, i.w, i.h);
      ctx.fillStyle = "#000";
      for (let row = 0; row < qr.modules.size; row++)
        for (let col = 0; col < qr.modules.size; col++)
          if (qr.modules.get(row, col))
            ctx.fillRect(
              x + (col + 4) * scale,
              y + (row + 4) * scale,
              scale,
              scale,
            );
    } else if (i.type === "image") {
      const bitmap = await image(i.src ?? "");
      ctx.drawImage(bitmap, i.x, i.y, i.w, i.h);
    } else if (i.type === "rect") {
      if (i.fill) ctx.fillRect(i.x, i.y, i.w, i.h);
      else {
        ctx.lineWidth = 2;
        ctx.strokeRect(i.x + 1, i.y + 1, i.w - 2, i.h - 2);
      }
    } else if (i.type === "line") {
      ctx.fillRect(i.x, i.y, i.w, i.h);
    } else if (i.type === "clock") {
      ctx.fillStyle = "#fff";
      ctx.fillRect(i.x, i.y, i.w, i.h);
      ctx.fillStyle = "#000";
      if (previewClock) {
        const pixels=clockPixels(i,{now:Math.floor(Date.now()/1000),parked:0,updated:0,timezone:timezoneMinutes,...clockTime});
        for(let y=0;y<i.h;y++)for(let x=0;x<i.w;x++)if(pixels[y*i.w+x])ctx.fillRect(i.x+x,i.y+y,1,1);
      }
    }
    ctx.restore();
  }
  const pixels = ctx.getImageData(0, 0, 400, 300);
  const bytes = packPixels(
    pixels.data,
    card.mode === "gray",
    card.threshold ?? 160,
    !!card.dither,
  );
  ctx.putImageData(
    new ImageData(
      unpackPixels(
        bytes,
        card.mode === "gray",
      ) as Uint8ClampedArray<ArrayBuffer>,
      400,
      300,
    ),
    0,
    0,
  );
  return { canvas, bytes, warnings, phoneSizes };
}
