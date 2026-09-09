import "./fonts.css";
import type { Item } from "./model";
export const fontNames = {unifont: "GNU Unifont · 清晰点阵", fusion: "缝合像素 · 标题点阵"};
export function fontMetrics(item: Pick<Item,"font"|"fontSize">) {
  const fusion = item.font === "fusion", base = fusion ? 12 : 16;
  const scale = Math.max(1, Math.round((item.fontSize ?? 16) / base));
  return {base, scale, size:base*scale, baseline:(fusion?10:14)*scale, family:fusion?"NOTE4 Heading":"NOTE4 Body"};
}
// Phone pixels may be resized to every integer size; clocks retain native steps.
export function phoneFontMetrics(item: Pick<Item,"font"|"fontSize">) {
  const native=fontMetrics({...item,fontSize:item.font==="fusion"?12:16});
  const size=Math.min(100,Math.max(8,Math.round(item.fontSize??16)));
  return {...native,size,scale:size/native.base,baseline:Math.round(native.baseline*size/native.base)};
}
export const fontSizes = (font?: Item["font"]) => { const base=font==="fusion"?12:16; return Array.from({length:Math.floor(100/base)},(_,i)=>(i+1)*base); };
let loaded: Promise<unknown> | undefined;
export function loadFonts() { return loaded ??= Promise.all([document.fonts.load('16px "NOTE4 Body"'),document.fonts.load('12px "NOTE4 Heading"')]); }
