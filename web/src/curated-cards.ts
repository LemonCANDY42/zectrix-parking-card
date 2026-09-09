import {uuid,type Card,type Item} from "./model";
import lighthouse from "./artwork/lighthouse.png?inline";
import mountain from "./artwork/mountain.png?inline";
export const curatedNames={daily:"今日 · 日期与清单",focus:"专注 · 三件小事",lighthouse:"海岸灯塔 · 黑白版画",mountain:"远山 · 灰阶山水"};
export function curatedCard(kind:keyof typeof curatedNames):Card {
  const text=(x:number,y:number,w:number,h:number,value:string,size=16,font:Item["font"]="unifont"):Item=>({id:uuid(),type:"text",x,y,w,h,text:value,fontSize:size,font});
  const items:Item[]=kind==="lighthouse"||kind==="mountain" ? [
    {id:uuid(),type:"image",x:0,y:0,w:400,h:300,src:kind==="lighthouse"?lighthouse:mountain}
  ] : kind==="daily" ? [
    text(24,14,352,30,"今日 / TODAY",24,"fusion"),
    {id:uuid(),type:"line",x:24,y:52,w:352,h:1},
    {id:uuid(),type:"clock",x:24,y:68,w:352,h:80,format:"date",showWeekday:true,font:"unifont",fontSize:32},
    text(24,172,352,104,"01  今天最重要的一件事\n\n02  留一点时间给自己",16)
  ] : [
    text(24,18,352,30,"专注 / FOCUS",24,"fusion"),
    text(24,62,352,46,"把今天留给重要的事",16),
    ...[124,176,228].flatMap((y,n):Item[]=>[
      {id:uuid(),type:"rect",x:24,y:y+3,w:16,h:16},
      text(56,y,320,32,["写下第一件事","写下第二件事","写下第三件事"][n]),
      {id:uuid(),type:"line",x:56,y:y+30,w:320,h:1}
    ])
  ];
  return {id:uuid(),name:curatedNames[kind],mode:kind==="mountain"?"gray":"bw",threshold:160,dither:false,frame:"",items};
}
