/*
  CONTROL DE 4 RELES DESDE EL CELULAR (Android y iPhone)
  Placa de reles: LC-WM-Relay-12V-4 (o compatible, comandos A0 xx xx xx a 9600)
  Controlador:    ESP8266 (NodeMCU / Wemos D1 mini) o ESP32

  CONEXION
    ESP8266 D1 (GPIO5)  o  ESP32 GPIO4  ->  RX de la placa de reles
    GND                                 ->  GND de la placa de reles
    El ESP se alimenta por su USB; la placa de reles con 12 V en IN+ / IN-.

  USO
    1. Conectar el celular a la red WiFi "Control-Reles".
    2. Abrir http://192.168.4.1
    No hace falta instalar ninguna libreria: todo viene con el soporte de placas.
*/

// ---------- LO QUE PODES CAMBIAR ----------
#define AP_NOMBRE  "Control-Reles"
#define AP_CLAVE   "reles1234"      // CAMBIALA. Minimo 8 caracteres.
#define ZONA       "<-03>3"         // Argentina, UTC-3
// ------------------------------------------

#include <Arduino.h>
#include <EEPROM.h>
#include <time.h>
#include <sys/time.h>
#if defined(ESP8266)
  #include <ESP8266WiFi.h>
  #include <ESP8266WebServer.h>
  #include <ESP8266mDNS.h>
  #include <SoftwareSerial.h>
  #define PIN_TX 5                  // D1
  ESP8266WebServer web(80);
  SoftwareSerial placa(-1, PIN_TX);
#else
  #include <WiFi.h>
  #include <WebServer.h>
  #include <ESPmDNS.h>
  #define PIN_TX 4
  WebServer web(80);
  #define placa Serial1
#endif

const int NRELES = 4;
const int NPROG = 16;
const int NESC = 8;
const uint32_t MARCA = 0x52454C33;

struct Programa {
  uint8_t usado, activo, rele, dias;  // dias: bit 0 = domingo ... bit 6 = sabado
  int16_t on, off;                    // minutos desde las 00:00, -1 = sin usar
};
struct Escena {
  uint8_t usado, mascara;             // bit 0 = rele 1
  char nombre[49];
};
struct Ajustes {
  uint32_t marca;
  char ssid[33];
  char clave[65];
  char nombre[NRELES][49];
  uint8_t color[NRELES];
  uint8_t nc;                         // 1 = normalmente encendido
  Escena esc[NESC];
  Programa prog[NPROG];
};

Ajustes cfg;
bool estado[NRELES];
long ultimoMin = 0;
unsigned long wifiDesde = 0, wifiPausa = 0;
bool wifiIntentando = false, mdnsListo = false;

const char PAGINA[] PROGMEM = R"HTML(<!DOCTYPE html>
<html lang="es"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<meta name="theme-color" content="#1b1d3a">
<title>Relés</title>
<link rel="apple-touch-icon" href="/icono.png"><link rel="icon" href="/icono.png">
<meta name="apple-mobile-web-app-capable" content="yes"><meta name="mobile-web-app-capable" content="yes"><meta name="apple-mobile-web-app-title" content="Relés"><meta name="apple-mobile-web-app-status-bar-style" content="black-translucent">
<style>
:root{--f:#1b1d3a;--c:#282b52;--c2:#363a68;--t:#f4f3ff;--s:#b3b5da;--e:#ff9aa8;color-scheme:dark}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
[hidden]{display:none!important}
body{margin:0;background:var(--f);color:var(--t);font:500 17px/1.35 ui-rounded,"SF Pro Rounded",Nunito,system-ui,sans-serif}
main{max-width:460px;margin:auto;padding:max(18px,env(safe-area-inset-top)) 20px 120px}
button,input,select{font:inherit;color:inherit}button{cursor:pointer;border:0;background:none}
header{display:flex;justify-content:space-between;align-items:center;min-height:44px}
h1{font-size:28px;font-weight:700;margin:0}
#hora{color:var(--s);font-variant-numeric:tabular-nums}
#est{color:var(--s);margin:2px 0 0;min-height:23px}#est.mal{color:var(--e)}
#rueda{position:relative;width:min(100%,340px);margin:14px auto 22px;aspect-ratio:1}
#rueda svg{width:100%;height:100%;display:block;overflow:visible}
.arco{fill:none;stroke-width:42;stroke:var(--c2);cursor:pointer;transition:stroke .25s,filter .25s}
.arco.on{stroke:var(--k);filter:drop-shadow(0 0 11px var(--k))}
.num{fill:var(--s);font-weight:700;font-size:19px;text-anchor:middle;dominant-baseline:central;pointer-events:none}.num.on{fill:#14152b}
.sin .arco.on{filter:none;opacity:.42}.sin .num.on{fill:var(--t)}
#centro{position:absolute;inset:25%;border-radius:50%;background:var(--c);display:flex;flex-direction:column;align-items:center;justify-content:center;gap:8px;font-weight:700;transition:transform .12s}
#centro:active{transform:scale(.95)}#centro svg{width:46px;height:46px;overflow:visible}
.lista{display:grid;gap:10px}
.fila{display:flex;align-items:center;gap:14px;background:var(--c);border-radius:18px;padding:12px 14px;min-height:68px}
.fila .n{flex:1;min-width:0;text-align:left;padding:4px 0;overflow-wrap:anywhere;font-weight:650}
.fila small{display:block;color:var(--s);font-size:15px;font-weight:500}
.punto{flex:none;width:14px;height:34px;border-radius:7px;background:var(--k)}.punto.no{background:var(--c2)}
.sw{flex:none;width:66px;height:38px;border-radius:19px;background:#777ba8;position:relative;transition:background .2s}
.sw::after{content:"";position:absolute;width:30px;height:30px;border-radius:50%;background:#fff;top:4px;left:4px;transition:left .18s}
.sw[aria-checked=true]{background:var(--k,#2fd6a3)}.sw[aria-checked=true]::after{left:32px}
.bt{min-height:50px;padding:10px 18px;border-radius:16px;background:var(--c2);font-weight:700}
.pri{background:var(--t);color:#1b1d3a}.bor{color:var(--e);background:none}
.ancho{width:100%;margin-top:14px}
.esc{display:grid;grid-template-columns:1fr 1fr;gap:12px}
.esc>div{background:var(--c);border-radius:22px;position:relative}
.esc .usar{width:100%;padding:20px 14px 18px;display:grid;gap:12px;justify-items:center;font-weight:650;overflow-wrap:anywhere}
.esc svg{width:74px;height:74px}.esc circle{fill:none;stroke-width:13;stroke:var(--c2)}.esc circle.on{stroke:var(--k)}
.esc .ed{position:absolute;right:4px;top:4px;width:44px;height:44px;border-radius:50%;color:var(--s);font-size:22px;line-height:1}
.nota{color:var(--s);font-size:15px;margin:12px 2px}
nav{position:fixed;inset:auto 0 0;background:var(--c);padding:8px 8px max(10px,env(safe-area-inset-bottom))}
nav div{max-width:460px;margin:auto;display:flex}
nav button{flex:1;min-height:56px;border-radius:16px;color:var(--s);font-size:14px;font-weight:650;display:grid;justify-items:center;align-content:center;gap:3px}
nav button[aria-selected=true]{color:var(--t);background:var(--c2)}
nav svg,.ic{width:24px;height:24px;fill:none;stroke:currentColor;stroke-width:2.2;stroke-linecap:round;stroke-linejoin:round}
section{padding-top:16px}
.lap{flex:none;width:44px;height:44px;margin:0 -8px;border-radius:50%;color:var(--s);display:grid;place-items:center}.lap svg{width:21px;height:21px}
#nombres .fila{padding:9px 14px;min-height:0}#nombres input{flex:1;min-width:0}.sub{margin:26px 2px 10px}
dialog{border:0;border-radius:26px;background:var(--c);color:var(--t);width:calc(100% - 32px);max-width:420px;padding:22px}
dialog::backdrop{background:#0c0d20c4}
h2{font-size:21px;margin:0 0 8px}
label,.lb{display:block;margin:16px 0 7px;font-weight:650}
input:not([type=checkbox]),select{width:100%;min-height:50px;padding:8px 14px;border:0;border-radius:14px;background:var(--f)}
.dos{display:flex;gap:10px;margin-top:20px}.dos .bt{flex:1}
.dias{display:flex;gap:6px}.dias button{flex:1;height:44px;padding:0;border-radius:14px;background:var(--f);font-weight:700}
.dias button[aria-pressed=true]{background:var(--t);color:#1b1d3a}
.cols{display:grid;grid-template-columns:repeat(8,1fr);gap:8px}
.cols button{aspect-ratio:1;border-radius:50%;background:var(--k);padding:0}.cols button[aria-pressed=true]{box-shadow:0 0 0 3px var(--c),0 0 0 6px var(--t)}
.err{color:var(--e);min-height:23px;margin:10px 0 0}
#toast{position:fixed;left:50%;bottom:104px;transform:translateX(-50%);background:var(--t);color:#1b1d3a;font-weight:650;padding:12px 18px;border-radius:16px;width:max-content;max-width:calc(100% - 40px)}
pre{font:13px/1.5 ui-monospace,Menlo,monospace;background:var(--c);border-radius:16px;padding:14px;max-height:220px;overflow:auto;white-space:pre-wrap;margin:8px 0 0}
summary{cursor:pointer;padding:14px 2px;font-weight:650}
:focus-visible{outline:3px solid #fff;outline-offset:3px}.arco:focus{outline:0}
@media(prefers-reduced-motion:reduce){*{transition:none!important}}
</style></head><body>
<main>
<header><h1 id="tit">Control</h1><span id="hora"></span></header>
<p id="est" role="status">Conectando…</p>

<section id="s0">
<div id="rueda"><svg viewBox="0 0 340 340" aria-hidden="true" id="arcos"></svg>
<button id="centro"><svg class="ic" viewBox="0 0 24 24" aria-hidden="true" id="cic"></svg><span id="ctx"></span></button></div>
<div class="lista" id="reles"></div>
</section>

<section id="s1" hidden>
<div class="esc" id="escenas"></div>
<button class="bt pri ancho" id="ne">Crear escena</button>
<p class="nota">Una escena guarda qué relés quedan encendidos y cuáles apagados. Tocala para aplicarla.</p>
</section>

<section id="s2" hidden>
<div class="lista" id="progs"></div>
<button class="bt pri ancho" id="np">Agregar horario</button>
<p class="nota">Los horarios funcionan solos, aunque cierres la app o apagues el celular.</p>
</section>

<section id="s3" hidden>
<h2 class="sub" style="margin-top:0">Nombres de los relés</h2>
<div class="lista" id="nombres"></div>
<p class="nota">Escribí el nombre que quieras. Se guarda al salir del campo.</p>
<h2 class="sub">Aparato</h2>
<div class="lista">
<div class="fila" id="finst" hidden><div class="n">Poner en la pantalla de inicio<small id="itx"></small></div></div>
<div class="fila"><div class="n">WiFi de tu casa<small id="cx"></small></div><button class="bt" id="con">Cambiar</button></div>
<div class="fila"><div class="n" id="ncl">Normalmente encendido<small>Cambialo si los botones hacen lo contrario.</small></div><button class="sw" role="switch" id="nc" aria-labelledby="ncl"></button></div>
</div>
</section>
</main>

<nav><div role="tablist">
<button role="tab" aria-controls="s0"><svg viewBox="0 0 24 24" aria-hidden="true"><path d="M12 3v8M6.3 6.8a8 8 0 1 0 11.4 0"/></svg>Control</button>
<button role="tab" aria-controls="s1"><svg viewBox="0 0 24 24" aria-hidden="true"><path d="M4 4h6v6H4zM14 4h6v6h-6zM4 14h6v6H4zM14 14h6v6h-6z"/></svg>Escenas</button>
<button role="tab" aria-controls="s2"><svg viewBox="0 0 24 24" aria-hidden="true"><circle cx="12" cy="12" r="9"/><path d="M12 7v5l3.5 2"/></svg>Horarios</button>
<button role="tab" aria-controls="s3"><svg viewBox="0 0 24 24" aria-hidden="true"><path d="M4 7h9M19 7h1M4 17h1M11 17h9"/><circle cx="16" cy="7" r="2.6"/><circle cx="8" cy="17" r="2.6"/></svg>Ajustes</button>
</div></nav>
<div id="toast" role="alert" hidden></div>

<dialog id="dr" aria-labelledby="hr"><form id="fr"><h2 id="hr">Editar relé</h2>
<label for="rn">Nombre</label><input id="rn" maxlength="24" autocomplete="off">
<div class="lb">Color en la app</div><div class="cols" id="cols"></div>
<div class="dos"><button type="button" class="bt x">Cancelar</button><button class="bt pri">Guardar</button></div></form></dialog>

<dialog id="de" aria-labelledby="he"><form id="fe"><h2 id="he">Escena</h2>
<label for="en">Nombre</label><input id="en" maxlength="24" autocomplete="off">
<div class="lb">Relés encendidos</div><div id="er"></div><p class="err" id="ee" role="alert"></p>
<div class="dos" style="margin-top:8px"><button type="button" class="bt x">Cancelar</button><button class="bt pri">Guardar</button></div>
<button type="button" class="bt bor ancho" id="bex">Borrar escena</button></form></dialog>

<dialog id="dp" aria-labelledby="hp"><form id="fp"><h2 id="hp">Horario</h2>
<label for="pr">Relé</label><select id="pr"></select>
<label for="off">Apagar a las</label><input type="time" id="off">
<label for="on">Volver a encender a las</label><input type="time" id="on">
<div class="lb">Días</div><div class="dias" id="dias"></div><p class="err" id="pe" role="alert"></p>
<div class="dos" style="margin-top:8px"><button type="button" class="bt x">Cancelar</button><button class="bt pri">Guardar</button></div>
<button type="button" class="bt bor ancho" id="bpx">Borrar horario</button></form></dialog>

<dialog id="dw" aria-labelledby="hw"><form id="fw"><h2 id="hw">WiFi de tu casa</h2>
<label for="ws">Nombre de la red (2,4 GHz)</label><input id="ws" maxlength="32" autocomplete="off" autocapitalize="off" autocorrect="off">
<label for="wp">Clave</label><input id="wp" type="password" maxlength="63" autocomplete="off">
<p class="nota">La conexión puede cortarse unos segundos al guardar. Para dejar de usar esta red, borrá el nombre.</p>
<div class="dos"><button type="button" class="bt x">Cancelar</button><button class="bt pri">Guardar</button></div></form></dialog>

<script>
const $=i=>document.getElementById(i),I=[0,1,2,3],N=['D','L','M','X','J','V','S'],DN=['domingo','lunes','martes','miércoles','jueves','viernes','sábado'];
const K=[['#ff6b81','Coral'],['#ff9548','Naranja'],['#ffc93c','Amarillo'],['#43dba0','Verde'],['#39d0e8','Celeste'],['#6aa5ff','Azul'],['#b48bff','Violeta'],['#ff86d3','Rosa']];
// ---- Comunicacion con el aparato ----
let G={nc:true,n:I.map(i=>'Relé '+(i+1)),k:[0,2,3,5],e:[],p:[],w:{ssid:'',ip:''}},est=I.map(()=>true),enviar=false,ocupado=0,previo='',tt=0;
const iOS=/iPhone|iPad|iPod/.test(navigator.userAgent)||(navigator.platform=='MacIntel'&&navigator.maxTouchPoints>1);
const col=i=>(K[G.k[i]]||K[0])[0],hm=m=>String(m/60|0).padStart(2,'0')+':'+String(m%60).padStart(2,'0'),mh=s=>s?+s.slice(0,2)*60+ +s.slice(3,5):-1;
const el=(t,c,x)=>{const e=document.createElement(t);if(c)e.className=c;if(x!=null)e.textContent=x;return e};
const sv=(t,a)=>{const e=document.createElementNS('http://www.w3.org/2000/svg',t);for(const k in a)e.setAttribute(k,a[k]);return e};
const aviso=(t,m)=>{if($('est').textContent!=t)$('est').textContent=t;$('est').className=m?'mal':''};
const toast=t=>{$('toast').textContent=t;$('toast').hidden=false;clearTimeout(tt);tt=setTimeout(()=>$('toast').hidden=true,2600)};
const orden=f=>enviar?f():toast('Sin conexión con el aparato');
const pedir=async(u,d)=>{const c=new AbortController(),k=setTimeout(()=>c.abort(),6000);
  try{const q=await fetch(u,d?{method:'POST',headers:{'X-Reles':'1','Content-Type':'application/x-www-form-urlencoded'},body:new URLSearchParams(d).toString(),signal:c.signal}:{cache:'no-store',signal:c.signal});
    if(!q.ok)throw Error(q.status);return await q.json()}finally{clearTimeout(k)}};
const recibe=e=>{enviar=true;$('hora').textContent=e.hora;aviso(e.hora?'Conectado':'Falta la hora: los horarios no van a funcionar.',!e.hora);
  const s=JSON.stringify([e.nc,e.reles,e.escenas,e.progs,e.wifi]);if(s==previo)return;previo=s;
  G={nc:!!e.nc,n:e.reles.map(x=>x.n),k:e.reles.map(x=>x.k),e:e.escenas.map(x=>({i:x.i,n:x.n,s:I.map(i=>x.m>>i&1)})),p:e.progs.map(x=>({...x,r:x.r-1})),w:e.wifi};est=e.reles.map(x=>!!x.s);pinta()};
const caido=()=>{enviar=false;previo='';aviso('Sin conexión. Revisá que el celular esté en la red del aparato.',1);pinta()};
const mandar=async(u,d)=>{ocupado++;try{recibe(await pedir(u,d));return true}
  catch(e){if(/^\d+$/.test(e.message))toast('No se pudo guardar el cambio');else caido();return false}finally{ocupado--}};
const poner=(i,v)=>mandar('/api/rele',{r:i+1,s:v?1:0}),masc=s=>s.reduce((a,x,i)=>a|(x?1<<i:0),0);
const refresca=async()=>{if(document.hidden||ocupado)return;try{const e=await pedir('/api/estado');if(!ocupado)recibe(e)}catch(e){if(!ocupado)caido()}};
const hora=()=>mandar('/api/hora',{t:Math.floor(Date.now()/1000)});
// ---- Pantalla ----
const llave=(v,n,f,k)=>{const b=el('button','sw');b.type='button';b.setAttribute('role','switch');b.setAttribute('aria-checked',!!v);b.setAttribute('aria-label',n);if(k)b.style.setProperty('--k',k);b.onclick=f;return b};
const R=130,punto=(a,r)=>{const x=a*Math.PI/180;return [170+r*Math.cos(x),170+r*Math.sin(x)]};
I.forEach(i=>{const a=-90+i*90+5,b=a+80,[x,y]=punto(a,R),[u,v]=punto(b,R),[c,d]=punto(a+40,R);
  const p=sv('path',{d:`M${x} ${y}A${R} ${R} 0 0 1 ${u} ${v}`}),t=sv('text',{x:c,y:d});t.textContent=i+1;p.onclick=()=>orden(()=>poner(i,!est[i]));$('arcos').append(p,t)});
const mini=s=>{const g=sv('svg',{viewBox:'0 0 80 80','aria-hidden':'true'}),L=2*Math.PI*31;
  I.forEach(i=>{const c=sv('circle',{cx:40,cy:40,r:31,'stroke-dasharray':`${L/4-5} ${L}`,transform:`rotate(${-90+i*90+5} 40 40)`});if(s[i])c.setAttribute('class','on');c.style.setProperty('--k',col(i));g.append(c)});return g};
const dtxt=d=>d==127?'Todos los días':d==62?'Lunes a viernes':d==65?'Sábado y domingo':(s=>s[0].toUpperCase()+s.slice(1))([1,2,3,4,5,6,0].filter(i=>d>>i&1).map(i=>DN[i]).join(', '));
const ptxt=p=>(p.off>=0?'Apaga '+hm(p.off):'')+(p.off>=0&&p.on>=0?', enciende ':p.on>=0?'Enciende ':'')+(p.on>=0?hm(p.on):'')+(p.off>=0&&p.on>=0&&p.on<p.off?' del día siguiente':'');
const poneLista=(id,h)=>{const L=$(id),k=[...L.querySelectorAll('button')].indexOf(document.activeElement);L.replaceChildren(...h);if(k>=0)L.querySelectorAll('button')[k]?.focus()};
I.forEach(i=>{const f=el('div','fila'),n=el('input');n.maxLength=24;n.autocomplete='off';n.placeholder='Relé '+(i+1);n.setAttribute('aria-label','Nombre del relé '+(i+1));
  n.onchange=()=>mandar('/api/nombre',{r:i+1,n:n.value.trim(),k:G.k[i]});n.onkeydown=e=>{if(e.key=='Enter')n.blur()};f.append(el('span','punto'),n);$('nombres').append(f)});
const pinta=()=>{
  const c=!!enviar,alg=est.some(x=>x);$('rueda').className=c?'':'sin';
  [...$('arcos').children].forEach((e,j)=>{const i=j>>1;e.setAttribute('class',(j%2?'num':'arco')+(est[i]?' on':''));e.style.setProperty('--k',col(i))});
  $('cic').replaceChildren(...(c?[sv('path',{d:'M12 3v8M6.3 6.8a8 8 0 1 0 11.4 0'})]:[sv('path',{d:'M20 11a8 8 0 1 0-2 6M20 5v6h-6'})]));
  $('ctx').textContent=!c?'Reintentar':alg?'Apagar todo':'Encender todo';
  poneLista('reles',I.map(i=>{const f=el('div','fila'),p=el('span','punto'+(est[i]?'':' no')),t=el('button','n',G.n[i]);f.style.setProperty('--k',col(i));
    t.append(el('small','',est[i]?'Encendido':'Apagado'));t.tabIndex=-1;t.setAttribute('aria-hidden','true');t.onclick=()=>editaRele(i);
    const l=el('button','lap');l.setAttribute('aria-label','Cambiar nombre y color de '+G.n[i]);l.onclick=()=>editaRele(i);const v=sv('svg',{viewBox:'0 0 24 24',class:'ic','aria-hidden':'true'});v.append(sv('path',{d:'M4 20l1-4L16 5l3 3L8 19z'}));l.append(v);
    f.append(p,t,l,llave(est[i],G.n[i],()=>orden(()=>poner(i,!est[i])),col(i)));return f}));
  poneLista('escenas',G.e.map((e,k)=>{const f=el('div'),u=el('button','usar'),d=el('button','ed','⋯');u.append(mini(e.s),el('span','',e.n));
    u.onclick=()=>orden(()=>{mandar('/api/todos',{m:masc(e.s)}).then(k=>k&&toast('Escena aplicada: '+e.n))});d.setAttribute('aria-label','Editar '+e.n);d.onclick=()=>editaEsc(k);f.append(u,d);return f}));
  poneLista('progs',G.p.length?G.p.map((p,k)=>{const f=el('div','fila'),t=el('button','n',G.n[p.r]);f.style.setProperty('--k',col(p.r));
    t.append(el('small','',ptxt(p)),el('small','',dtxt(p.d)));t.onclick=()=>editaProg(k);
    f.append(el('span','punto'+(p.a===0?' no':'')),t,llave(p.a!==0,'Horario activo de '+G.n[p.r],()=>orden(()=>mandar('/api/prog',{...p,r:p.r+1,a:p.a?0:1})),col(p.r)));return f})
    :[el('div','fila','Todavía no hay horarios. Agregá uno para que un relé se apague y vuelva a encender solo.')]);
  [...$('nombres').children].forEach((f,i)=>{f.style.setProperty('--k',col(i));const n=f.lastChild;if(n!=document.activeElement)n.value=G.n[i]});
  $('cx').textContent=G.w.ip?'Conectado a '+G.w.ssid+'. También entrás con http://'+G.w.ip:G.w.ssid?'Sin conexión con '+G.w.ssid+'. Revisá el nombre y la clave.':'Sin configurar. Sirve para tomar la hora de internet y usar la app desde tu red.';
  $('nc').setAttribute('aria-checked',G.nc)};
$('centro').onclick=()=>{if(!enviar)return hora();mandar('/api/todos',{m:est.some(x=>x)?0:15})};
$('con').onclick=()=>{$('ws').value=G.w.ssid;$('wp').value='';$('dw').showModal()};
$('fw').onsubmit=async e=>{e.preventDefault();if(await mandar('/api/wifi',{s:$('ws').value,p:$('wp').value}))$('dw').close()};
if(!navigator.standalone&&!matchMedia('(display-mode: standalone)').matches){$('finst').hidden=false;$('itx').textContent=iOS?'En Safari tocá Compartir y después Agregar a inicio.':'En el menú de Chrome tocá Agregar a la pantalla principal.'}
$('nc').onclick=()=>{orden(()=>mandar('/api/nc',{v:G.nc?0:1}))};
const tabs=[...document.querySelectorAll('nav button')],ver=k=>{tabs.forEach((b,i)=>{b.setAttribute('aria-selected',i==k);$('s'+i).hidden=i!=k});$('tit').textContent=tabs[k].textContent;scrollTo(0,0)};
tabs.forEach((b,i)=>b.onclick=()=>ver(i));
document.querySelectorAll('.x').forEach(b=>b.onclick=()=>b.closest('dialog').close());
// ---- Editar rele ----
let er=0,ek=-1,ei=-1,pa=1,pi=-1,es=[];
K.forEach(([k,n],j)=>{const b=el('button');b.type='button';b.style.setProperty('--k',k);b.setAttribute('aria-label',n);b.onclick=()=>marca(j);$('cols').append(b)});
const marca=j=>[...$('cols').children].forEach((b,i)=>b.setAttribute('aria-pressed',i==j));
const editaRele=i=>{er=i;$('rn').value=G.n[i];marca(G.k[i]);$('dr').showModal()};
$('fr').onsubmit=async e=>{e.preventDefault();if(await mandar('/api/nombre',{r:er+1,n:$('rn').value.trim(),k:[...$('cols').children].findIndex(b=>b.getAttribute('aria-pressed')=='true')}))$('dr').close()};
// ---- Escenas ----
const pintaEs=()=>poneLista('er',I.map(i=>{const f=el('div','fila');f.style.padding='8px 0';f.style.minHeight='0';f.append(el('div','n',G.n[i]),llave(es[i],G.n[i],()=>{es[i]=es[i]?0:1;pintaEs()},col(i)));return f}));
const editaEsc=k=>{ek=k;const e=G.e[k];ei=e?e.i:-1;$('he').textContent=e?'Editar escena':'Crear escena';$('en').value=e?e.n:'';es=e?[...e.s]:est.map(x=>x?1:0);$('ee').textContent='';$('bex').hidden=!e;pintaEs();$('de').showModal()};
$('ne').onclick=()=>editaEsc(-1);
$('fe').onsubmit=async e=>{e.preventDefault();const n=$('en').value.trim(),m=!n?'Poné un nombre para la escena.':ek<0&&G.e.length>=8?'Llegaste al máximo de 8 escenas.':'';$('ee').textContent=m;if(m)return;
  if(await mandar('/api/escena',{i:ei,n,m:masc(es)}))$('de').close();else $('ee').textContent='No se pudo guardar. Probá de nuevo.'};
$('bex').onclick=async()=>{if(await mandar('/api/escborrar',{i:ei}))$('de').close()};
// ---- Horarios ----
[1,2,3,4,5,6,0].forEach(i=>{const b=el('button','',N[i]);b.type='button';b.dataset.d=i;b.setAttribute('aria-label',DN[i]);b.onclick=()=>b.setAttribute('aria-pressed',b.getAttribute('aria-pressed')!='true');$('dias').append(b)});
const editaProg=k=>{const p=G.p[k];pi=p?p.i:-1;pa=p?p.a:1;$('hp').textContent=p?'Editar horario':'Agregar horario';
  $('pr').replaceChildren(...I.map(i=>{const o=el('option','',G.n[i]);o.value=i;return o}));$('pr').value=p?p.r:0;
  $('off').value=p&&p.off>=0?hm(p.off):'';$('on').value=p&&p.on>=0?hm(p.on):'';[...$('dias').children].forEach(b=>b.setAttribute('aria-pressed',!!((p?p.d:127)>>b.dataset.d&1)));
  $('pe').textContent='';$('bpx').hidden=!p;$('dp').showModal()};
$('np').onclick=()=>editaProg(-1);
$('fp').onsubmit=async e=>{e.preventDefault();const off=mh($('off').value),on=mh($('on').value),d=[...$('dias').children].reduce((a,b)=>a|(b.getAttribute('aria-pressed')=='true'?1<<b.dataset.d:0),0);
  const m=on<0&&off<0?'Poné al menos una hora.':on==off?'Las dos horas no pueden ser iguales.':!d?'Elegí al menos un día.':pi<0&&G.p.length>=16?'Llegaste al máximo de 16 horarios.':'';$('pe').textContent=m;if(m)return;
  if(await mandar('/api/prog',{i:pi,r:+$('pr').value+1,on,off,d,a:pa}))$('dp').close();else $('pe').textContent='No se pudo guardar. Probá de nuevo.'};
$('bpx').onclick=async()=>{if(await mandar('/api/borrar',{i:pi}))$('dp').close()};
document.addEventListener('visibilitychange',()=>{if(!document.hidden)hora()});
ver(0);pinta();hora();setInterval(refresca,3000);
</script></body></html>)HTML";

const uint8_t ICONO[] PROGMEM = {
137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82,0,0,0,180,0,0,0,180,4,3,0,0,0,207,227,27,
1,0,0,0,48,80,76,84,69,244,243,255,228,227,240,202,201,217,255,201,60,214,185,115,106,165,255,67,219,160,62,197,
148,255,107,129,108,136,151,127,78,97,36,47,73,28,29,58,27,29,58,27,29,57,26,29,58,96,142,49,93,0,0,6,
45,73,68,65,84,120,218,237,155,79,108,20,85,28,199,191,239,237,166,45,183,161,212,104,60,152,97,161,38,200,101,91,
229,226,159,4,200,138,26,137,145,24,175,90,72,193,152,152,182,98,4,235,65,65,46,194,197,10,158,8,49,168,39,162,
18,67,32,38,4,202,198,131,133,40,148,11,110,170,221,101,78,54,181,182,140,39,64,183,243,60,236,238,204,123,51,111,
222,188,55,179,220,102,78,243,231,237,103,126,239,247,239,253,126,111,119,73,29,15,234,160,200,209,57,58,71,231,232,28,
157,163,115,116,142,206,209,57,58,71,231,104,157,131,205,79,183,78,234,55,92,205,143,20,181,70,53,26,151,80,220,14,
0,88,113,234,165,254,245,221,66,179,250,169,208,139,86,54,88,93,65,123,23,171,145,89,56,79,218,93,208,245,74,155,
220,108,93,58,173,215,253,50,155,93,106,239,152,252,254,60,41,103,148,218,251,208,63,117,1,128,249,151,127,56,217,208,
222,69,196,161,113,221,205,130,102,17,11,114,104,239,178,155,1,61,199,147,35,10,240,46,167,71,55,79,39,168,107,54,
45,154,93,74,140,82,55,37,122,78,84,116,21,0,60,81,236,233,116,104,239,116,114,164,174,58,169,208,191,203,156,35,
172,129,235,105,208,17,27,74,209,222,205,20,104,185,13,35,118,171,155,163,189,170,94,194,143,23,187,168,171,233,74,169,
4,0,91,250,87,66,150,107,196,165,41,82,79,76,75,0,80,220,247,152,127,190,220,16,225,91,108,51,169,255,18,71,
141,6,100,172,235,23,99,126,214,16,45,104,176,231,19,113,166,91,4,182,231,90,38,102,108,242,70,44,238,15,63,126,
138,23,212,115,140,60,100,94,208,70,68,42,34,44,141,117,19,52,227,195,101,84,162,75,58,44,104,196,0,189,202,43,
90,106,165,66,89,149,201,21,104,78,31,197,61,242,233,110,228,93,219,0,205,137,81,137,113,45,178,93,186,170,37,161,
185,32,47,110,141,11,215,117,118,66,176,211,132,120,169,196,103,15,206,146,183,181,209,55,53,132,6,10,156,216,186,104,
22,232,163,160,74,122,182,218,253,164,232,224,116,183,240,224,194,78,81,219,106,247,147,161,255,141,241,233,230,88,77,72,
226,180,108,140,14,198,109,23,238,223,3,14,9,55,74,74,101,171,209,118,88,81,162,78,137,210,179,101,104,127,214,197,
132,250,156,218,134,82,123,250,197,119,89,158,223,53,208,35,73,232,130,97,205,215,212,213,7,175,17,71,11,237,72,158,
121,231,159,235,156,158,127,86,230,105,158,89,57,25,56,0,106,227,127,182,181,185,58,190,48,38,9,72,102,38,245,182,
64,166,49,223,165,239,1,181,64,236,126,51,93,87,163,94,93,115,124,151,102,173,23,133,39,166,165,16,38,9,152,49,
248,82,247,1,168,73,62,238,154,160,139,66,21,189,166,157,94,139,83,66,234,183,77,208,146,169,45,0,248,162,115,241,
18,128,113,141,18,86,229,33,193,163,217,64,232,150,216,203,233,246,67,104,37,178,178,76,1,27,132,133,235,126,88,33,
180,100,105,212,124,180,130,29,78,163,89,13,222,234,57,192,225,96,192,35,128,231,116,116,108,1,212,38,37,75,183,156,
164,165,18,118,56,148,211,62,151,245,65,45,23,62,154,110,232,183,77,187,2,90,226,63,210,203,7,41,191,30,20,134,
237,44,123,79,247,67,195,108,96,170,75,219,90,43,66,58,1,44,153,171,165,67,187,192,90,254,122,45,176,210,189,205,
56,43,38,35,118,1,237,182,145,86,124,245,152,10,221,17,185,47,40,22,72,151,208,29,221,22,143,111,218,218,46,30,
215,102,65,123,65,119,72,58,57,235,229,243,157,181,194,215,253,234,13,199,168,219,101,183,155,213,59,120,120,36,136,151,
251,161,148,50,225,251,252,167,32,7,116,3,221,107,76,51,183,237,206,129,212,142,45,52,115,22,103,95,118,20,32,7,
214,217,201,10,105,126,127,39,20,16,212,18,50,244,2,64,194,69,2,59,170,147,175,163,243,32,135,132,222,240,6,208,
103,101,243,16,191,212,193,54,224,174,191,24,55,39,128,1,255,209,105,105,80,197,160,37,46,187,6,192,59,157,139,31,
193,103,39,215,8,221,25,196,124,183,42,76,1,119,95,105,157,223,154,0,214,148,163,11,169,101,20,50,142,80,163,255,
118,5,0,230,223,0,191,154,49,89,66,143,71,111,141,182,108,155,0,176,209,157,151,127,189,240,130,11,224,115,255,193,
34,210,237,95,223,9,4,248,234,77,0,181,125,173,171,71,237,232,196,136,150,212,118,212,69,240,52,167,74,242,13,162,
14,162,135,246,71,5,118,4,61,19,60,63,25,8,189,234,114,41,76,3,93,140,22,150,192,198,115,157,179,205,92,91,
182,168,106,32,36,104,106,113,139,162,127,108,254,186,53,165,39,206,105,244,106,177,102,180,59,213,98,147,75,74,120,230,
218,205,163,56,56,192,111,177,120,126,232,244,90,134,104,86,229,231,57,80,169,196,214,203,68,51,135,172,135,76,35,146,
99,78,217,29,80,165,175,55,149,245,134,119,72,217,6,82,101,123,196,126,80,161,23,161,178,162,28,93,142,217,255,12,
29,31,67,101,69,121,122,26,146,237,186,68,119,236,92,53,69,122,115,64,88,82,226,142,107,193,233,187,218,232,32,104,
240,223,79,113,228,229,41,153,6,19,243,53,215,114,92,141,113,18,54,41,175,190,147,208,92,231,194,206,202,209,53,238,
149,251,13,208,5,206,226,127,59,9,62,45,119,189,56,52,225,52,194,190,147,168,132,93,229,187,17,163,173,113,254,43,
231,213,179,17,169,200,12,223,113,188,103,84,135,244,240,130,44,125,20,126,124,139,39,19,219,172,196,217,197,95,44,125,
41,232,132,205,8,123,114,113,165,84,28,122,64,24,191,116,146,179,229,242,91,159,9,67,15,27,22,102,84,236,166,217,
153,83,237,253,239,250,204,219,162,89,251,108,211,98,97,48,28,124,223,62,180,7,192,207,145,142,113,191,113,57,73,95,
77,222,150,0,128,222,178,121,165,58,152,220,229,41,60,79,137,142,136,77,101,232,120,161,85,229,228,160,37,17,56,140,
62,146,170,116,167,219,212,123,127,74,247,72,40,130,7,19,219,10,114,60,101,75,74,118,71,203,204,30,225,214,7,86,
218,110,183,103,23,148,169,179,119,40,125,35,61,168,252,13,72,239,137,12,61,58,121,222,138,55,35,57,98,101,105,255,
233,94,75,84,8,135,158,180,179,237,44,208,215,68,121,3,244,100,214,31,204,96,224,117,249,180,39,135,178,239,135,148,
246,14,69,147,72,239,177,161,110,108,181,208,23,119,113,35,71,0,224,224,9,27,93,249,181,150,247,248,251,243,87,220,
64,136,131,122,63,4,35,186,255,151,105,84,91,223,196,214,255,25,214,252,4,201,255,138,147,163,115,116,142,206,209,57,
58,71,231,232,28,157,163,115,116,142,126,80,199,255,109,56,159,191,31,120,233,164,0,0,0,0,73,69,78,68,174,66,
96,130,
};

// ---------- Reles ----------
void ponerRele(int i, bool on) {            // i = 0..3
  uint8_t c[4] = { 0xA0, (uint8_t)(i + 1), (uint8_t)(on != (cfg.nc != 0)), 0 };
  c[3] = c[0] + c[1] + c[2];
  placa.write(c, 4);
  placa.flush();
  delay(60);                                // tiempo para que la placa lo procese
  estado[i] = on;
}

// ---------- Configuracion ----------
void guardar() {
  EEPROM.put(0, cfg);
  EEPROM.commit();
}

void cargar() {
  EEPROM.begin(sizeof(Ajustes));
  EEPROM.get(0, cfg);
  if (cfg.marca == MARCA) return;
  memset(&cfg, 0, sizeof(cfg));
  cfg.marca = MARCA;
  const uint8_t col[NRELES] = { 0, 2, 3, 5 };
  for (int i = 0; i < NRELES; i++) {
    snprintf(cfg.nombre[i], sizeof(cfg.nombre[i]), "Relé %d", i + 1);
    cfg.color[i] = col[i];
  }
  cfg.nc = 1;
  cfg.esc[0].usado = cfg.esc[1].usado = 1;
  cfg.esc[0].mascara = 15;
  strcpy(cfg.esc[0].nombre, "Todo encendido");
  strcpy(cfg.esc[1].nombre, "Todo apagado");
  guardar();
}

// ---------- Horarios ----------
bool relojListo() { return time(nullptr) > 1700000000; }

// Cada horario apaga el rele a la hora "off" y lo vuelve a encender a la hora "on".
bool dentroDeCorte(const Programa &p, int min, int dia) {
  if (!p.usado || !p.activo || p.on < 0 || p.off < 0) return false;
  bool hoy = p.dias >> dia & 1, ayer = p.dias >> ((dia + 6) % 7) & 1;
  if (p.off < p.on) return hoy && min >= p.off && min < p.on;
  return (hoy && min >= p.off) || (ayer && min < p.on);
}

bool debeEstarApagado(int rele, int min, int dia) {
  for (int k = 0; k < NPROG; k++)
    if (cfg.prog[k].rele == rele && dentroDeCorte(cfg.prog[k], min, dia)) return true;
  return false;
}

void ejecutarMinuto(long m) {
  time_t t = (time_t)m * 60;
  struct tm h;
  localtime_r(&t, &h);
  int min = h.tm_hour * 60 + h.tm_min, dia = h.tm_wday;
  for (int k = 0; k < NPROG; k++) {
    const Programa &p = cfg.prog[k];
    if (!p.usado || !p.activo) continue;
    if (p.off == min && (p.dias >> dia & 1)) ponerRele(p.rele, false);
    if (p.on == min) {
      bool cruza = p.off >= 0 && p.on < p.off;       // enciende al dia siguiente
      int d = cruza ? (dia + 6) % 7 : dia;
      if ((p.dias >> d & 1) && !debeEstarApagado(p.rele, min, dia)) ponerRele(p.rele, true);
    }
  }
}

void revisarHorarios() {
  if (!relojListo()) return;
  long m = time(nullptr) / 60;
  long dif = m - ultimoMin;
  if (dif == 0 || (dif < 0 && dif >= -5)) return;
  if (ultimoMin == 0 || dif < 0 || dif > 10) {       // arranque o cambio grande de hora
    time_t t = (time_t)m * 60;
    struct tm h;
    localtime_r(&t, &h);
    for (int i = 0; i < NRELES; i++)
      if (estado[i] && debeEstarApagado(i, h.tm_hour * 60 + h.tm_min, h.tm_wday)) ponerRele(i, false);
    ultimoMin = m - 1;                               // y procesa el minuto actual
  }
  while (ultimoMin < m) ejecutarMinuto(++ultimoMin);
}

// ---------- WiFi ----------
void conectarWifi() {
  wifiIntentando = cfg.ssid[0] != 0;
  if (!wifiIntentando) { WiFi.disconnect(); return; }
  WiFi.begin(cfg.ssid, cfg.clave);
  wifiDesde = millis();
}

void revisarWifi() {
  if (!cfg.ssid[0]) return;
  if (WiFi.status() == WL_CONNECTED) {
    wifiIntentando = false;
    wifiPausa = millis();
    if (!mdnsListo) mdnsListo = MDNS.begin("reles");
    return;
  }
  // Si la red no aparece, se corta el intento para no molestar a la red propia.
  if (wifiIntentando && millis() - wifiDesde > 25000) {
    WiFi.disconnect();
    wifiIntentando = false;
    wifiPausa = millis();
  } else if (!wifiIntentando && millis() - wifiPausa > 120000) {
    conectarWifi();
  }
}

// ---------- Servidor ----------
String texto(const char *s) {                        // texto seguro para JSON
  String o = "\"";
  for (; *s; s++) {
    if (*s == '"' || *s == '\\') { o += '\\'; o += *s; }
    else if ((uint8_t)*s >= 32) o += *s;
  }
  return o + "\"";
}

void enviarEstado() {
  char hora[8] = "";
  if (relojListo()) {
    time_t t = time(nullptr);
    struct tm h;
    localtime_r(&t, &h);
    snprintf(hora, sizeof(hora), "%02d:%02d", h.tm_hour, h.tm_min);
  }
  String j = "{\"hora\":" + texto(hora) + ",\"nc\":" + String((int)cfg.nc) + ",\"reles\":[";
  for (int i = 0; i < NRELES; i++) {
    if (i) j += ',';
    j += "{\"n\":" + texto(cfg.nombre[i]) + ",\"k\":" + String((int)cfg.color[i]) + ",\"s\":" + String(estado[i] ? 1 : 0) + "}";
  }
  j += "],\"escenas\":[";
  bool primero = true;
  for (int k = 0; k < NESC; k++) {
    if (!cfg.esc[k].usado) continue;
    if (!primero) j += ',';
    primero = false;
    j += "{\"i\":" + String(k) + ",\"n\":" + texto(cfg.esc[k].nombre) + ",\"m\":" + String((int)cfg.esc[k].mascara) + "}";
  }
  j += "],\"progs\":[";
  primero = true;
  for (int k = 0; k < NPROG; k++) {
    const Programa &p = cfg.prog[k];
    if (!p.usado) continue;
    if (!primero) j += ',';
    primero = false;
    j += "{\"i\":" + String(k) + ",\"r\":" + String(p.rele + 1) + ",\"on\":" + String((int)p.on) +
         ",\"off\":" + String((int)p.off) + ",\"d\":" + String((int)p.dias) + ",\"a\":" + String((int)p.activo) + "}";
  }
  bool con = WiFi.status() == WL_CONNECTED;
  j += "],\"wifi\":{\"ssid\":" + texto(cfg.ssid) + ",\"ip\":" + texto(con ? WiFi.localIP().toString().c_str() : "") + "}}";
  web.sendHeader("Cache-Control", "no-store");
  web.send(200, "application/json", j);
}

// Solo acepta pedidos hechos por la propia pagina.
bool permitido() {
  if (web.header("X-Reles") == "1") return true;
  web.send(403, "text/plain", "No permitido");
  return false;
}
void malPedido() { web.send(400, "text/plain", "Datos no validos"); }
int num(const char *n, int falta) { return web.hasArg(n) ? (int)web.arg(n).toInt() : falta; }

void hRele() {
  if (!permitido()) return;
  int r = num("r", 0), s = num("s", -1);
  if (r < 1 || r > NRELES || s < 0 || s > 1) return malPedido();
  ponerRele(r - 1, s);
  enviarEstado();
}

void hTodos() {                                      // m = mascara: bit 0 = rele 1
  if (!permitido()) return;
  int m = num("m", -1);
  if (m < 0 || m > 15) return malPedido();
  for (int i = 0; i < NRELES; i++) ponerRele(i, m >> i & 1);
  enviarEstado();
}

void copiarNombre(char *d, const String &n) {        // 48 bytes, sin cortar acentos
  size_t largo = n.length() < 48 ? n.length() : 48;
  while (largo < n.length() && largo > 0 && ((uint8_t)n[largo] & 0xC0) == 0x80) largo--;
  memset(d, 0, 49);
  memcpy(d, n.c_str(), largo);
}

void hNombre() {
  if (!permitido()) return;
  int r = num("r", 0), k = num("k", 0);
  String n = web.arg("n");
  if (r < 1 || r > NRELES || k < 0 || k > 7) return malPedido();
  if (n.length() == 0) n = "Relé " + String(r);
  copiarNombre(cfg.nombre[r - 1], n);
  cfg.color[r - 1] = k;
  guardar();
  enviarEstado();
}

void hEscena() {
  if (!permitido()) return;
  int i = num("i", -1), m = num("m", -1);
  String n = web.arg("n");
  if (i < -1 || i >= NESC || m < 0 || m > 15 || n.length() == 0) return malPedido();
  for (int k = 0; i < 0 && k < NESC; k++) if (!cfg.esc[k].usado) i = k;
  if (i < 0) return malPedido();
  cfg.esc[i].usado = 1;
  cfg.esc[i].mascara = m;
  copiarNombre(cfg.esc[i].nombre, n);
  guardar();
  enviarEstado();
}

void hEscBorrar() {
  if (!permitido()) return;
  int i = num("i", -1);
  if (i < 0 || i >= NESC) return malPedido();
  memset(&cfg.esc[i], 0, sizeof(Escena));
  guardar();
  enviarEstado();
}

void hNc() {                                         // no mueve los reles, solo cambia el sentido
  if (!permitido()) return;
  int v = num("v", -1);
  if (v < 0 || v > 1) return malPedido();
  if (v != cfg.nc) {
    cfg.nc = v;
    for (int i = 0; i < NRELES; i++) estado[i] = !estado[i];
    guardar();
  }
  enviarEstado();
}

void hProg() {
  if (!permitido()) return;
  int i = num("i", -1), r = num("r", 0), on = num("on", -1), off = num("off", -1), d = num("d", 0);
  if (r < 1 || r > NRELES || on < -1 || on > 1439 || off < -1 || off > 1439 || on == off ||
      d < 1 || d > 127 || i < -1 || i >= NPROG) return malPedido();
  for (int k = 0; i < 0 && k < NPROG; k++) if (!cfg.prog[k].usado) i = k;
  if (i < 0) return malPedido();
  Programa &p = cfg.prog[i];
  p.usado = 1;
  p.activo = num("a", 1) ? 1 : 0;
  p.rele = r - 1;
  p.dias = d;
  p.on = on;
  p.off = off;
  guardar();
  enviarEstado();
}

void hBorrar() {
  if (!permitido()) return;
  int i = num("i", -1);
  if (i < 0 || i >= NPROG) return malPedido();
  memset(&cfg.prog[i], 0, sizeof(Programa));
  guardar();
  enviarEstado();
}

void hHora() {                                       // el celular le pasa la hora
  if (!permitido()) return;
  long t = web.arg("t").toInt();
  if (t < 1700000000) return malPedido();
  if (!relojListo() || WiFi.status() != WL_CONNECTED) {
    struct timeval tv;
    tv.tv_sec = t;
    tv.tv_usec = 0;
    settimeofday(&tv, nullptr);
  }
  enviarEstado();
}

void hWifi() {
  if (!permitido()) return;
  String s = web.arg("s"), c = web.arg("p");
  if (s.length() > 32 || c.length() > 63) return malPedido();
  memset(cfg.ssid, 0, sizeof(cfg.ssid));
  memset(cfg.clave, 0, sizeof(cfg.clave));
  memcpy(cfg.ssid, s.c_str(), s.length());
  memcpy(cfg.clave, c.c_str(), c.length());
  guardar();
  enviarEstado();
  delay(200);
  conectarWifi();
}

void hPagina() { web.send_P(200, "text/html; charset=utf-8", PAGINA); }

void hIcono() { web.send_P(200, "image/png", (PGM_P)ICONO, sizeof(ICONO)); }

void setup() {
#if defined(ESP8266)
  placa.begin(9600);
#else
  placa.begin(9600, SERIAL_8N1, -1, PIN_TX);
#endif
  delay(500);
  cargar();
  for (int i = 0; i < NRELES; i++) ponerRele(i, true);    // arranca con todo encendido

  WiFi.persistent(false);
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(AP_NOMBRE, AP_CLAVE);
#if defined(ESP8266)
  configTime(ZONA, "pool.ntp.org", "time.google.com");
#else
  configTzTime(ZONA, "pool.ntp.org", "time.google.com");
#endif
  conectarWifi();

  const char *cab[] = { "X-Reles" };
  web.collectHeaders(cab, (size_t)1);
  web.on("/", HTTP_GET, hPagina);
  web.on("/icono.png", HTTP_GET, hIcono);
  web.on("/api/escena", HTTP_POST, hEscena);
  web.on("/api/escborrar", HTTP_POST, hEscBorrar);
  web.on("/api/nc", HTTP_POST, hNc);
  web.on("/api/estado", HTTP_GET, enviarEstado);
  web.on("/api/rele", HTTP_POST, hRele);
  web.on("/api/todos", HTTP_POST, hTodos);
  web.on("/api/nombre", HTTP_POST, hNombre);
  web.on("/api/prog", HTTP_POST, hProg);
  web.on("/api/borrar", HTTP_POST, hBorrar);
  web.on("/api/hora", HTTP_POST, hHora);
  web.on("/api/wifi", HTTP_POST, hWifi);
  web.begin();
}

void loop() {
  web.handleClient();
  revisarHorarios();
  revisarWifi();
#if defined(ESP8266)
  if (mdnsListo) MDNS.update();
#endif
  delay(2);
}
