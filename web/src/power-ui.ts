import type {DeviceStatus} from "./model";
import {chargeNames,chargingSessions,durationRange,runtimeEstimate,timeToFull,type ChargeState,type PowerHistory} from "./power";
export const powerMarkup=`<section id="power-view" class="view power-view" aria-labelledby="power-title" hidden>
  <div class="view-heading"><div><p class="eyebrow">电池与充电</p><h1 id="power-title">电量、记录与续航</h1><p class="subtle">电池状态来自设备，预测在当前 App 或浏览器内计算。</p></div><button id="power-read">更新记录</button></div>
  <p id="power-connection" class="hint" role="status">设备未连接</p>
  <div class="power-cards"><section class="management-section"><h2>当前电量</h2><strong id="power-level" class="power-number">—</strong><p id="power-state">连接设备后读取</p><p id="power-voltage" class="hint"></p><p id="power-freshness" class="hint">—</p></section>
  <section class="management-section"><h2>预计可用时长</h2><strong id="power-runtime" class="power-estimate">积累数据中</strong><p id="power-runtime-detail" class="hint">依据历史放电变化估算，到约 5% 电量为止。</p><p id="power-full" class="hint"></p></section></div>
  <section class="management-section"><div class="section-title"><h2>电量趋势</h2><span id="power-count" class="hint"></span></div><div id="power-chart" class="power-chart" role="img" aria-label="电量变化趋势"></div><p class="hint">电量是根据电压估算，接入电源和用电负载变化会影响读数。预测范围供参考，不能代表电池健康度。</p><p id="power-history-status" class="hint" role="status"></p></section>
  <section class="management-section"><h2>最近充电记录</h2><p class="hint">按设备实际观测整理，断电、时间调整或记录缺口会标记为不完整。</p><div id="power-sessions"></div></section>
  <section class="management-section"><h2>指示灯</h2><div class="led-guide"><p><strong>充电中</strong><span>缓慢呼吸</span></p><p><strong>已充满</strong><span>常亮，按任意键熄灭</span></p><p><strong>电池供电</strong><span>熄灭</span></p></div><p class="hint">连接成功短闪两次，授权成功短亮一次；提示结束后恢复充电灯态；已手动熄灭的满电灯保持关闭。</p><button id="identify">确认这台设备 · 闪灯三次</button><p id="identify-result" class="hint" role="status"></p></section>
</section>`;
const el=(id:string)=>document.getElementById(id)!;
const text=(id:string,value:string)=>{el(id).textContent=value;};
function observedAt(at:number,timezone:number){
  if(!at)return "时间未同步";
  return new Date((at+timezone*60)*1000).toISOString().slice(5,16).replace("T"," ");
}
export function updatePowerView(status:DeviceStatus|undefined,history:PowerHistory|undefined,timezone:number,error=""){
  if(!status)return;
  const now=status.epoch || Math.floor(Date.now()/1000);
  const charge=status.chargeState ?? (status.charging?2:status.externalPower?4:0);
  text("power-level",status.batteryValid?`${status.batteryPercent}%`:status.batteryAbsent?"无电池":"读数未知");
  text("power-state",chargeNames[charge as ChargeState]??"状态未知");
  text("power-voltage",status.batteryValid?`电池电压 ${(status.batteryMv/1000).toFixed(3)} V · 估算电量`:"等待有效电池读数");
  text("power-freshness",`最近读取：${observedAt(status.epoch,timezone)}（设备时区）`);
  const usable=!!history?.healthy && status.powerHistoryHealthy!==false && status.batteryValid && charge!==5 && charge!==6;
  const runtime=usable?runtimeEstimate(history!.samples,status.batteryPercent,now):{available:false as const,reason:history?"暂无可用的电量历史":"连接后读取历史记录"};
  text("power-runtime",runtime.available?durationRange(runtime.lowHours,runtime.highHours):"暂不能估算");
  text("power-runtime-detail",runtime.available?`根据最近 ${Math.round(runtime.spanHours)} 小时、${runtime.points} 次放电观测估算到约 5% 电量；参考用法：${runtime.context===0?"无线关闭":runtime.context===1?"Wi-Fi 开启":runtime.context===2?"蓝牙开启":"Wi-Fi 与蓝牙开启"}。`:runtime.reason);
  const sessions=chargingSessions(history?.samples??[],now);
  if(status.charging){
    const full=timeToFull(sessions,status.batteryValid?status.batteryPercent:-1);
    text("power-full",full.available?`预计充满还需 ${durationRange(full.lowHours,full.highHours)}，参考 ${full.points} 次历史充电观测。`:full.reason);
  }else text("power-full",status.chargeFull?"设备已确认充满。":"续航预测随实际记录逐步更新。");
  text("power-count",history?`${history.samples.length} / ${history.capacity} 次观测`:"尚无记录");
  text("power-history-status",error||(!history?"正在等待设备记录。":!history.healthy||status.powerHistoryHealthy===false?"设备暂时无法保存电量记录，卡片功能不受影响。":"记录保存在设备；电池供电每小时采样，充电每 15 分钟采样，状态变化会额外记录。"));
  const samples=(history?.samples??[]).filter(s=>s.at>=1700000000&&s.at<=now+300&&s.percent>=0);
  const chart=el("power-chart");
  if(samples.length<2){chart.textContent="记录还不够，下一次观测后会显示趋势。";}
  else{
    const start=Math.min(...samples.map(s=>s.at)),end=Math.max(...samples.map(s=>s.at)),width=640,height=180;
    const x=(t:number)=>40+560*(t-start)/Math.max(1,end-start),y=(p:number)=>18+(100-p)*1.2;
    const paths:string[]=[];let path="";
    samples.forEach((s,i)=>{const prev=samples[i-1];if(i&& (s.reason===2||s.reason===3||s.at<=prev.at||s.at-prev.at>25200)){if(path)paths.push(path);path="";}path+=`${path?"L":"M"}${x(s.at).toFixed(1)} ${y(s.percent).toFixed(1)} `;});if(path)paths.push(path);
    chart.innerHTML=`<svg viewBox="0 0 ${width} ${height}" aria-hidden="true"><path d="M40 18H600 M40 78H600 M40 138H600" fill="none" stroke="#e5e2dc"/><g fill="#68645d" font-size="13"><text x="0" y="23">100%</text><text x="8" y="83">50%</text><text x="16" y="143">0%</text><text x="40" y="169">${observedAt(start,timezone)}</text><text x="600" y="169" text-anchor="end">${observedAt(end,timezone)}</text></g>${paths.map(d=>`<path d="${d}" fill="none" stroke="#374238" stroke-width="2"/>`).join("")}${samples.filter(s=>s.charge>0&&s.charge<=4).map(s=>`<circle cx="${x(s.at).toFixed(1)}" cy="${y(s.percent).toFixed(1)}" r="3" fill="#bf542d"/>`).join("")}</svg>`;
    chart.setAttribute("aria-label",`${observedAt(start,timezone)} 至 ${observedAt(end,timezone)}，${samples.length} 次电量观测，橙色点表示充电或充满。`);
  }
  const container=el("power-sessions");container.replaceChildren();
  if(!sessions.length){container.textContent="还没有充电记录。下一次接入电源后会开始记录。";return;}
  for(const session of sessions.slice(-12).reverse()){
    const article=document.createElement("article");article.className="charge-session";
    const title=document.createElement("strong");title.textContent=`${observedAt(session.start,timezone)} 起`;
    const state=document.createElement("span");state.textContent=session.interrupted?"记录中断":session.fullAt?(session.end?"已充满后断开":"已充满 · 仍接电"):session.end?"已断开，未观测到充满":"充电观测中";
    const detail=document.createElement("p");detail.className="hint";
    const from=session.startPercent<0?"未知":`${session.startPercent}%`,to=session.endPercent<0?"未知":`${session.endPercent}%`;
    detail.textContent=`${from} → ${to}${session.fullAt?` · 观测到充满：${observedAt(session.fullAt,timezone)}`:""}${session.partial?" · 起始记录不完整":""}`;
    article.append(title,state,detail);container.append(article);
  }
}

export function setPowerConnection(connected:boolean) {
  text("power-connection",connected?"设备已连接":"设备未连接，以下为上次读取的记录。");
  (el("identify") as HTMLButtonElement).disabled=!connected;
  (el("power-read") as HTMLButtonElement).disabled=!connected;
}
