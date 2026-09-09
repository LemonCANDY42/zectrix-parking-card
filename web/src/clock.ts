import type { Item } from "./model";
import fonts from "./pixel-fonts.json";
import trig from "./clock-trig.json";
export interface ClockTime { now: number; parked: number; updated: number; timezone: number; }
export function clockLines(i: Item, t: ClockTime): string[] {
  const kind=i.format??"time", timestamp=kind==="parked"?t.parked:kind==="updated"?t.updated:t.now;
  if (kind==="elapsed") {
    if (!t.now || !t.parked) return ["--:--"];
    const minutes=Math.floor(Math.max(0,t.now-t.parked)/60);
    return [`${Math.floor(minutes/60)}:${String(minutes%60).padStart(2,"0")}`];
  }
  if (!timestamp) return ["--:--"];
  const d=new Date((timestamp+t.timezone*60)*1000), iso=d.toISOString();
  const weekday=["星期日","星期一","星期二","星期三","星期四","星期五","星期六"][d.getUTCDay()];
  const hour=d.getUTCHours();
  const time=i.hour12?`${String(hour%12||12).padStart(2,"0")}:${iso.slice(14,16)} ${hour<12?"AM":"PM"}`:iso.slice(11,16);
  if (kind==="weekday") return [weekday];
  if (kind==="date") return [iso.slice(0,10),...(i.showWeekday?[weekday]:[])];
  const lines=[time];
  if (kind==="datetime" || i.showDate) lines.push(iso.slice(0,10));
  if (i.showWeekday) lines.push(weekday);
  return lines;
}
// Integer raster operations mirror clock_screen.cc, including 1-bit glyph cells.
export function clockPixels(i: Item, t: ClockTime): Uint8Array {
  const w=i.w,h=i.h,pixels=new Uint8Array(w*h);
  const pixel=(x:number,y:number) => {if(x>=0&&x<w&&y>=0&&y<h)pixels[y*w+x]=1;};
  const rect=(x:number,y:number,rw:number,rh:number) => {for(let yy=y;yy<y+rh;yy++)for(let xx=x;xx<x+rw;xx++)pixel(xx,yy);};
  const line=(x0:number,y0:number,x1:number,y1:number,thick=1) => {
    const dx=Math.abs(x1-x0),sx=x0<x1?1:-1,dy=-Math.abs(y1-y0),sy=y0<y1?1:-1;let err=dx+dy;
    while(true){rect(x0-Math.floor(thick/2),y0-Math.floor(thick/2),thick,thick);if(x0===x1&&y0===y1)break;const e=2*err;if(e>=dy){err+=dy;x0+=sx;}if(e<=dx){err+=dx;y0+=sy;}}
  };
  const font=i.font==="fusion"?fonts.menu:fonts.body,scale=Math.max(1,Math.round((i.fontSize??16)/font.height));
  const glyphs=font.glyphs as Record<string,{width:number;rows:number[]}>;
  const text=(s:string,y:number) => {let x=0;for(const c of s){const g=glyphs[String(c.codePointAt(0))]??glyphs["63"];for(let yy=0;yy<font.height;yy++)for(let xx=0;xx<g.width;xx++)if(g.rows[yy]&(1<<(15-xx)))rect(x+xx*scale,y+yy*scale,scale,scale);x+=g.width*scale;}};
  const lines=clockLines(i,t),analog=i.clockStyle==="analog" && (i.format==="time" || i.format==="datetime" || !i.format);
  const rowHeight=font.height*scale+4;
  let y=0;
  if(analog && t.now){
    const labels=lines.slice(1),size=Math.min(w,h-labels.length*rowHeight),r=Math.floor(size/2)-3,cx=Math.floor(w/2),cy=Math.floor(size/2);
    if(r>=8){
      const point=(degrees:number,length:number):[number,number] => [cx+Math.floor((trig[degrees][0]*length+500000)/1000000),cy-Math.floor((trig[degrees][1]*length+500000)/1000000)];
      for(let degrees=0;degrees<360;degrees++)line(...point(degrees,r),...point((degrees+1)%360,r));
      for(let tick=0;tick<60;tick++){const a=point(tick*6,r-2),b=point(tick*6,r-(tick%5===0?7:4));line(...a,...b);}
      const d=new Date((t.now+t.timezone*60)*1000),minute=d.getUTCMinutes(),hour=d.getUTCHours()%12;
      line(cx,cy,...point(minute*6,Math.floor(r*0.78)),1);
      line(cx,cy,...point(hour*30+Math.floor(minute/2),Math.floor(r*0.53)),3);
      rect(cx-2,cy-2,5,5);
    }
    y=size;for(const s of labels){text(s,y);y+=rowHeight;}
  }else for(const s of lines){text(s,y);y+=rowHeight;}
  return pixels;
}
