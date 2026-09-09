import {defaultAdjustments,imageStyles,processImage,encodeImagePng,placement,type ImageStyle} from "./image-processing";
import {toBase64} from "./render";
export interface PreparedImage {src:string;width:number;height:number;gray:boolean}
export function editImage(options:{src?:string;width?:number;height?:number;allowGray:boolean}):Promise<PreparedImage|undefined> {
  return new Promise(resolve=>{
    const dialog=document.createElement("dialog");dialog.className="image-editor";
    dialog.setAttribute("aria-labelledby","image-editor-title");
    dialog.innerHTML=`<div class="image-editor-head"><div><p class="eyebrow">图片工作台</p><h2 id="image-editor-title">把图片变成墨水屏卡片</h2></div><button type="button" id="image-close" aria-label="关闭图片工作台">关闭</button></div>
    <p class="hint">本地处理，不上传原图。先调整构图，再选择喜欢的效果。</p>
    <div class="image-upload"><button type="button" id="image-choose">选择图片</button><span id="image-source-info">PNG、JPEG、WebP · 最大 20 MB / 4000 万像素</span><input id="image-file" type="file" accept="image/png,image/jpeg,image/webp" hidden></div>
    <p id="image-error" role="alert"></p>
    <div class="image-comparison"><figure><figcaption>构图预览</figcaption><canvas id="image-original" width="400" height="300" aria-label="原图构图预览"></canvas></figure><figure><figcaption>墨水屏效果</figcaption><canvas id="image-result" width="400" height="300" aria-label="处理后的墨水屏预览"></canvas></figure></div>
    <fieldset id="image-controls" disabled><legend class="sr-only">图片处理选项</legend>
    <div class="image-styles" role="group" aria-label="风格">${Object.entries(imageStyles).map(([id,name])=>`<button type="button" data-image-style="${id}" aria-pressed="${id==="photo"}" ${id==="gray"&&!options.allowGray?"disabled":""}><canvas width="72" height="54" aria-hidden="true"></canvas><span>${name}</span></button>`).join("")}</div>
    ${!options.allowGray?'<p class="hint">此卡片含时钟，仅支持黑白效果。</p>':""}
    <div class="image-settings-grid"><section><h3>构图</h3>${!options.src?'<label>图片大小<select id="image-size"><option value="full">整张卡片 · 400 × 300</option><option value="small">小图组件 · 200 × 150</option></select></label>':""}<label>适配方式<select id="image-fit"><option value="contain">完整保留 · 留白</option><option value="cover">铺满画面 · 裁切</option></select></label>
    <div class="image-button-row"><button type="button" id="image-rotate">旋转 90°</button><button type="button" id="image-flip" aria-pressed="false">左右翻转</button></div>
    ${slider("zoom","缩放",100,300,100)}${slider("x","水平位置",0,100,50)}${slider("y","垂直位置",0,100,50)}</section>
    <section><h3>明暗与细节</h3>${slider("brightness","亮度",-60,60,0)}${slider("contrast","对比度",-80,80,0)}${slider("threshold","黑白分界",1,254,128)}<label><input id="image-levels" type="checkbox"> 自动拉开明暗</label><label><input id="image-invert" type="checkbox"> 黑白反转</label><button type="button" id="image-reset">重置处理参数</button></section></div></fieldset>
    <p id="image-output-info" class="hint" aria-live="polite">选择图片后可预览。</p><p class="hint">应用后仅保存处理结果。再次编辑以保存的图片为起点；要重新调色，请重新选择原图。</p>
    <div class="image-editor-actions"><button type="button" id="image-cancel">取消</button><button type="button" id="image-apply" class="primary" disabled>${options.src?"应用到图片":"加入卡片"}</button></div>`;
    document.body.append(dialog);
    const el=<T extends HTMLElement>(id:string)=>dialog.querySelector<T>(`#image-${id}`)!;
    let source:HTMLCanvasElement|undefined,result:PreparedImage|undefined,adjust=defaultAdjustments(),rotation=0,flip=false,closed=false,generation=0,frame=0;
    let width=options.width??400,height=options.height??300;
    const input=(id:string)=>el<HTMLInputElement>(id);
    const finish=(value?:PreparedImage)=>{if(closed)return;closed=true;generation++;cancelAnimationFrame(frame);dialog.close();dialog.remove();source=undefined;resolve(value);};
    const draw=()=>{
      if(!source||closed)return;
      const original=el<HTMLCanvasElement>("original"),output=el<HTMLCanvasElement>("result");
      original.width=output.width=width;original.height=output.height=height;
      const ctx=original.getContext("2d",{willReadFrequently:true})!;
      ctx.fillStyle="#fff";ctx.fillRect(0,0,width,height);ctx.imageSmoothingEnabled=true;ctx.imageSmoothingQuality="high";
      const sw=rotation%2?source.height:source.width,sh=rotation%2?source.width:source.height;
      const box=placement(sw,sh,width,height,el<HTMLSelectElement>("fit").value==="cover",Number(input("zoom").value)/100,Number(input("x").value)/100,Number(input("y").value)/100);
      ctx.save();ctx.translate(box.x+box.w/2,box.y+box.h/2);ctx.scale(flip?-1:1,1);ctx.rotate(rotation*Math.PI/2);
      const scale=box.w/sw;ctx.drawImage(source,-source.width*scale/2,-source.height*scale/2,source.width*scale,source.height*scale);ctx.restore();
      adjust={...adjust,brightness:Number(input("brightness").value),contrast:Number(input("contrast").value),threshold:Number(input("threshold").value),autoLevels:input("levels").checked,invert:input("invert").checked};
      input("threshold").disabled=adjust.style==="gray";
      const rgba=ctx.getImageData(0,0,width,height).data,pixels=processImage(rgba,width,height,adjust);
      output.getContext("2d")!.putImageData(new ImageData(pixels as Uint8ClampedArray<ArrayBuffer>,width,height),0,0);
      const bytes=encodeImagePng(pixels,width,height,adjust.style==="gray");
      result={src:"data:image/png;base64,"+toBase64(bytes),width,height,gray:adjust.style==="gray"};
      el("output-info").textContent=`${width} × ${height} · ${imageStyles[adjust.style]} · ${Math.ceil(bytes.length/1024)} KB${result.gray?" · 应用时将卡片设为 16 灰阶":""}。预览为处理后的像素，实屏明暗会略有差异。`;
      dialog.querySelectorAll<HTMLButtonElement>("[data-image-style]").forEach(button=>{
        const style=button.dataset.imageStyle as ImageStyle;button.setAttribute("aria-pressed",String(style===adjust.style));
        const canvas=button.querySelector("canvas")!,c=canvas.getContext("2d",{willReadFrequently:true})!;c.drawImage(original,0,0,72,54);
        c.putImageData(new ImageData(processImage(c.getImageData(0,0,72,54).data,72,54,{...adjust,style}) as Uint8ClampedArray<ArrayBuffer>,72,54),0,0);
      });
      el<HTMLButtonElement>("apply").disabled=false;
    };
    const schedule=()=>{cancelAnimationFrame(frame);frame=requestAnimationFrame(()=>{try{draw();}catch(error){el("error").textContent=error instanceof Error?error.message:"图片处理失败";el<HTMLButtonElement>("apply").disabled=true;}});};
    const load=async(blob:Blob)=>{
      if(closed)return;
      const current=++generation;el<HTMLButtonElement>("apply").disabled=true;el<HTMLFieldSetElement>("controls").disabled=true;el("error").textContent="";el("source-info").textContent="正在读取图片…";
      try{
        if(blob.size>20*1024*1024)throw Error("图片超过 20 MB，请先缩小或导出为 JPEG。");
        const bitmap=await createImageBitmap(blob,{imageOrientation:"from-image"});
        try{
          if(closed||current!==generation)return;
          if(bitmap.width*bitmap.height>40_000_000)throw Error("图片超过 4000 万像素，请先缩小后再选择。");
          const originalSize=`${bitmap.width} × ${bitmap.height}`;
          const scale=Math.min(1,1600/Math.max(bitmap.width,bitmap.height));source=document.createElement("canvas");source.width=Math.max(1,Math.round(bitmap.width*scale));source.height=Math.max(1,Math.round(bitmap.height*scale));
          source.getContext("2d")!.drawImage(bitmap,0,0,source.width,source.height);
          el("source-info").textContent=`原图 ${originalSize} · 仅在本次面板中保留`;
        }finally{bitmap.close();}
        el<HTMLFieldSetElement>("controls").disabled=false;reset();
      }catch(error){if(!closed&&current===generation){el("source-info").textContent="请选择其他图片";el("error").textContent=error instanceof Error&&error.message.includes("图片超过")?error.message:"无法读取图片，请使用 PNG、JPEG 或 WebP。";}}
    };
    const reset=()=>{
      adjust=defaultAdjustments();rotation=0;flip=false;el("flip").setAttribute("aria-pressed","false");
      for(const [id,value]of Object.entries({zoom:100,x:50,y:50,brightness:0,contrast:0,threshold:128})) {input(id).value=String(value);dialog.querySelector(`output[for="image-${id}"]`)!.textContent=String(value);}
      input("levels").checked=input("invert").checked=false;el<HTMLSelectElement>("fit").value="contain";schedule();
    };
    el("close").onclick=()=>finish();el("cancel").onclick=()=>finish();dialog.oncancel=e=>{e.preventDefault();finish();};
    el("choose").onclick=()=>input("file").click();
    input("file").onchange=()=>{const file=input("file").files?.[0];input("file").value="";if(file)void load(file);};
    dialog.querySelectorAll<HTMLButtonElement>("[data-image-style]").forEach(button=>button.onclick=()=>{adjust.style=button.dataset.imageStyle as ImageStyle;schedule();});
    dialog.querySelectorAll<HTMLInputElement>('input[type="range"],input[type="checkbox"]').forEach(control=>control.oninput=()=>{const label=dialog.querySelector(`output[for="${control.id}"]`);if(label)label.textContent=control.value;schedule();});
    el("fit").onchange=schedule;el("rotate").onclick=()=>{rotation=(rotation+1)%4;schedule();};el("flip").onclick=()=>{flip=!flip;el("flip").setAttribute("aria-pressed",String(flip));schedule();};el("reset").onclick=reset;
    if(!options.src)el("size").onchange=()=>{width=el<HTMLSelectElement>("size").value==="full"?400:200;height=width*3/4;schedule();};
    el("apply").onclick=()=>{try{draw();if(result)finish(result);}catch(error){el("error").textContent=error instanceof Error?error.message:"图片处理失败";}};
    dialog.showModal();
    if(options.src){const initial=generation;void fetch(options.src).then(r=>r.blob()).then(blob=>{if(!closed&&generation===initial)return load(blob);}).catch(()=>{if(!closed&&generation===initial)el("error").textContent="保存的图片无法读取，请选择原图。";});}
  });
}
function slider(id:string,label:string,min:number,max:number,value:number){return `<label>${label}<output for="image-${id}">${value}</output><input id="image-${id}" type="range" min="${min}" max="${max}" value="${value}"></label>`;}
