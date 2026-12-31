"use strict";
const canvas=document.getElementById('canvas'), frame=document.getElementById('godot');
const button=document.getElementById('switch'), pause=document.getElementById('pause'), status=document.getElementById('status');
let engine, ready=false, ack=null;
const call=(name,result,types=[],values=[])=>engine.ccall(name,result,types,values);
const snapshot=()=>call('dl_snapshot','string');
const get=()=>JSON.parse(snapshot());
function render(){
    if(!engine || !call('dl_ready','number')) return;
    const s=get();
    button.disabled=!ready; pause.disabled=false;
    button.textContent=s.view?'Switch to SDL3 2D (F10)':'Switch to Godot 3D (F10)';
    pause.textContent=s.paused?'Resume (F6)':'Pause (F6)';
    status.textContent=(s.view?'Godot 3D':'SDL3 2D')+' · Tick '+s.tick+' · Unit '+s.selected+(s.paused?' · Paused':'');
}
function change(){
    if(!ready)return;
    const view=1-get().view;
    if(!call('dl_switch','number',['number'],[view]))return;
    canvas.style.opacity=view?'0':'1';
    canvas.style.pointerEvents=view?'none':'auto';
    frame.style.opacity=view?'1':'0';
    frame.style.pointerEvents=view?'auto':'none';
    if(view)frame.contentWindow.focus(); else canvas.focus();
    render();
}
function togglePause(){
    if(!engine)return;
    const s=get();call('dl_pause','number',['number','number'],[s.view,+!s.paused]);render();
}
window.DoonWeb={
    snapshot,
    ack(tick,digest,selected){ack={tick,digest,selected};},
    godotReady(){ready=true;render();},
    select(id){return call('dl_select','number',['number','number'],[1,id]);},
    move(id,x,z){return call('dl_order','number',['number','number','number','number'],[1,id,x,z]);},
    key(key){if(key==='F10')change();if(key==='F6')togglePause();},
    inspect(){return {state:engine?get():null,ack,ready};}
};
button.addEventListener('click',change);pause.addEventListener('click',togglePause);
window.addEventListener('keydown',e=>{if(e.repeat)return;if(['F10','F6'].includes(e.key)){e.preventDefault();window.DoonWeb.key(e.key);}},true);
canvas.addEventListener('contextmenu',e=>e.preventDefault());
createSDLModule({canvas}).then(m=>{engine=m;frame.src='godot/index.html';setInterval(render,100);canvas.focus();}).catch(e=>{status.textContent=String(e);});
