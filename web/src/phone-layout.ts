import type {Item} from "./model";
import {fontMetrics} from "./fonts";
type Metrics = ReturnType<typeof fontMetrics>;

// Keep native pixel-font scales. Never drop the wrapped tail of a phone number.
export function phoneLayout(item: Item, measure:(text:string,metrics:Metrics)=>number) {
  const requested=fontMetrics(item);
  const width=item.w-(item.bold?1:0);
  for(let scale=requested.scale;scale>=1;scale--) {
    const metrics=fontMetrics({...item,fontSize:requested.base*scale});
    const lineHeight=Math.ceil(metrics.size*1.2);
    const lines:string[]=[];
    let fits=true;
    for(const paragraph of (item.text??"").split("\n")) {
      let run="";
      for(const char of paragraph) {
        if(measure(char,metrics)>width) {fits=false;break;}
        if(run && measure(run+char,metrics)>width) {lines.push(run);run="";}
        run+=char;
      }
      lines.push(run);
      if(!fits)break;
    }
    if(fits && metrics.size+(lines.length-1)*lineHeight<=item.h)
      return {metrics,lineHeight,lines};
  }
  throw Error("手机号框太小，无法完整显示；请加宽或加高号码框");
}
