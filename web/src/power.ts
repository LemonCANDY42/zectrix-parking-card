export type ChargeState = 0 | 1 | 2 | 3 | 4 | 5 | 6;
export interface PowerSample {
  id: number; at: number; boot: number; uptime: number; mv: number; percent: number;
  charge: ChargeState; context: number; reason: number;
}
export interface PowerHistory { revision: number; healthy: boolean; capacity: number; samples: PowerSample[]; }
export const chargeNames: Record<ChargeState,string> = {
  0: "电池供电", 1: "低电压充电中", 2: "充电中", 3: "充电中 · 接近充满",
  4: "已充满", 5: "未检测到电池", 6: "充电状态异常",
};
export function parsePowerHistory(value: unknown): PowerHistory {
  const v=value as {schema?:number;revision?:number;healthy?:boolean;capacity?:number;samples?:unknown[]};
  if (!v || v.schema!==1 || !Number.isSafeInteger(v.revision) || (v.revision??-1)<0 || typeof v.healthy!=="boolean" || v.capacity!==512 || !Array.isArray(v.samples) || v.samples.length>512) throw Error("电量记录格式不正确");
  let previous=0;
  const low=[1,0,0,0,0,-1,0,0,0],high=[4294967295,4102444800,4294967295,4294967295,6000,100,6,3,3];
  const samples=v.samples.map(row=>{
    if(!Array.isArray(row)||row.length!==9||row.some((n,i)=>!Number.isSafeInteger(n)||n<low[i]||n>high[i])||row[0]<=previous||row[0]>v.revision!) throw Error("电量观测记录损坏");
    previous=row[0];
    const [id,at,boot,uptime,mv,percent,charge,context,reason]=row as number[];
    return {id,at,boot,uptime,mv,percent,charge:charge as ChargeState,context,reason};
  });
  return {revision:v.revision!,healthy:v.healthy,capacity:v.capacity,samples};
}
export interface ChargeSession {
  start: number; end?: number; fullAt?: number; startPercent: number; endPercent: number;
  partial: boolean; interrupted: boolean; samples: PowerSample[];
}
const validTime=(s:PowerSample,now:number)=>s.at>=1700000000 && s.at<=now+300;
const onPower=(s:PowerSample)=>s.charge>=1 && s.charge<=4;
export function chargingSessions(samples:PowerSample[],now:number):ChargeSession[] {
  const sessions:ChargeSession[]=[];
  let current:ChargeSession|undefined,previous:PowerSample|undefined;
  for(const s of samples){
    const boundary=!validTime(s,now)||s.reason===2||s.reason===3 || (previous && (s.at<=previous.at || s.at-previous.at>25200));
    if(boundary && current){current.interrupted=true;current=undefined;}
    if(!validTime(s,now)){previous=undefined;continue;}
    if(onPower(s)){
      if(!current){
        current={start:s.at,startPercent:s.percent,endPercent:s.percent,partial:!!boundary||!previous||previous.charge!==0||s.charge===4,interrupted:false,samples:[]};
        sessions.push(current);
      }
      current.samples.push(s);current.endPercent=s.percent;
      if(s.charge===4 && !current.fullAt)current.fullAt=s.at;
    }else if(current){
      if(s.charge===0){current.end=s.at;current.endPercent=s.percent;}
      else current.interrupted=true;
      current=undefined;
    }
    previous=s;
  }
  return sessions;
}
const quantile=(values:number[],q:number)=>{
  const s=[...values].sort((a,b)=>a-b),at=(s.length-1)*q,lo=Math.floor(at);
  return s[lo]+(s[Math.min(lo+1,s.length-1)]-s[lo])*(at-lo);
};
export type Estimate = {available:false;reason:string} | {available:true;lowHours:number;highHours:number;spanHours:number;points:number;context:number};
export function runtimeEstimate(samples:PowerSample[],percent:number,now:number):Estimate {
  if(percent<0 || percent>100) return {available:false,reason:"电量读数不可用"};
  if(percent<=5)return {available:false,reason:"电量偏低，建议充电"};
  let segment:PowerSample[]=[],segments:PowerSample[][]=[],previous:PowerSample|undefined;
  for(const s of samples){
    const usable=validTime(s,now)&&s.percent>=0&&s.charge===0;
    const split=s.reason===2||s.reason===3 || (previous && (s.at<=previous.at || s.at-previous.at>10800 || s.context!==previous.context || s.percent-previous.percent>4));
    if(!usable||split){if(segment.length)segments.push(segment);segment=[];}
    if(usable)segment.push(s);
    previous=s;
  }
  if(segment.length)segments.push(segment);
  for(const group of segments.reverse()){
    if(group.length<6 || now-group.at(-1)!.at>7*86400)continue;
    // Discard the first hour: a recently unplugged battery can settle noticeably.
    const data=group.filter(s=>s.at>=group[0].at+3600);
    if(data.length<6)continue;
    const span=(data.at(-1)!.at-data[0].at)/3600;
    if(span<6)continue;
    const first=quantile(data.slice(0,3).map(s=>s.percent),.5),last=quantile(data.slice(-3).map(s=>s.percent),.5);
    if(first-last<3)continue;
    const slopes:number[]=[];
    for(let a=0;a<data.length;a++)for(let b=a+1;b<data.length;b++){
      const hours=(data[b].at-data[a].at)/3600;
      if(hours<span/2)continue;
      const rate=(data[a].percent-data[b].percent)/hours;
      if(rate>0)slopes.push(rate);
    }
    if(slopes.length<3)continue;
    const rate=quantile(slopes,.5);
    const low=Math.max(rate*.35,quantile(slopes,.2)-2/span),high=Math.max(rate*1.3,quantile(slopes,.8)+2/span);
    if(!Number.isFinite(high)||low<=0||high/low>8)continue;
    return {available:true,lowHours:(percent-5)/high,highHours:(percent-5)/low,spanHours:span,points:data.length,context:data.at(-1)!.context};
  }
  return {available:false,reason:"积累数据中：需要至少 6 小时的稳定放电观测和可辨认的电量下降"};
}
export function timeToFull(sessions:ChargeSession[],percent:number):Estimate {
  if(percent<0)return {available:false,reason:"电量读数不可用"};
  if(percent>=99)return {available:false,reason:"正在充电收尾，等待设备确认充满"};
  const durations:number[]=[];
  for(const session of sessions){
    if(session.partial||session.interrupted||!session.fullAt||session.samples.length<3)continue;
    const data=session.samples.filter(s=>s.percent>=0&&s.at<=session.fullAt!);
    for(let n=1;n<data.length;n++){
      const a=data[n-1],b=data[n];
      if(a.percent<=percent&&b.percent>percent&&b.percent>a.percent){
        const at=a.at+(b.at-a.at)*(percent-a.percent)/(b.percent-a.percent);
        const hours=(session.fullAt-at)/3600;
        if(hours>0)durations.push(hours);
        break;
      }
    }
  }
  if(durations.length<2)return {available:false,reason:"积累充电记录中：有两次完整观测后再估算充满时间"};
  return {available:true,lowHours:quantile(durations,.2)*.8,highHours:quantile(durations,.8)*1.25,spanHours:0,points:durations.length,context:0};
}
export function durationRange(low:number,high:number):string {
  if(high<2)return `约 ${Math.max(1,Math.floor(low*60/5)*5)}–${Math.max(5,Math.ceil(high*60/5)*5)} 分钟`;
  if(low<1)return `约 ${Math.max(1,Math.floor(low*60/5)*5)} 分钟–${Math.ceil(high)} 小时`;
  if(high<48)return `约 ${Math.max(1,Math.floor(low))}–${Math.ceil(high)} 小时`;
  return `约 ${Math.max(.5,Math.floor(low/12)/2)}–${Math.ceil(high/12)/2} 天`;
}
