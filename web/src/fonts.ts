import "./fonts.css";
import type { Item } from "./model";
export const fontNames = {unifont: "GNU Unifont · 清晰点阵", fusion: "缝合像素 · 标题点阵"};
export function fontMetrics(item: Pick<Item,"font"|"fontSize">) {
  const fusion = item.font === "fusion", base = fusion ? 12 : 16;
  const scale = Math.max(1, Math.round((item.fontSize ?? 16) / base));
  return {base, scale, size:base*scale, baseline:(fusion?10:14)*scale, family:fusion?"NOTE4 Heading":"NOTE4 Body"};
}
export const fontSizes = (font?: Item["font"]) => { const base=font==="fusion"?12:16; return Array.from({length:Math.floor(100/base)},(_,i)=>(i+1)*base); };
let loaded: Promise<unknown> | undefined;
export function loadFonts() { return loaded ??= Promise.all([document.fonts.load('16px "NOTE4 Body"'),document.fonts.load('12px "NOTE4 Heading"')]); }
