'use strict';

const LANG = {
  fa:{
    dashboard:'داشبورد', sensors:'سنسورها', control:'کنترل',
    automation:'خودکارسازی', settings:'تنظیمات',
    on:'روشن', off:'خاموش', save:'ذخیره', cancel:'انصراف',
    logout:'خروج', restart:'ری‌استارت', lang:'EN',
    heap:'حافظه آزاد', uptime:'آپتایم', wifi:'WiFi',
    temp:'دما', hum:'رطوبت', dist:'فاصله', light:'نور',
    servo:'سروو موتور', effects:'جلوه‌های نوری', speed:'سرعت',
    quickOff:'خاموش همه', quickOn:'روشن همه',
    deviceNames:'نام دستگاه‌ها', changePass:'تغییر رمز',
    newPass:'رمز جدید', repeatPass:'تکرار رمز', sysInfo:'اطلاعات سیستم',
    saved:'ذخیره شد ✓', errConn:'خطا در اتصال',
    errShort:'رمز کوتاه است', errMatch:'رمزها مطابقت ندارند',
    automation:'خودکارسازی', rules:'قوانین',
  },
  en:{
    dashboard:'Dashboard', sensors:'Sensors', control:'Control',
    automation:'Automation', settings:'Settings',
    on:'On', off:'Off', save:'Save', cancel:'Cancel',
    logout:'Logout', restart:'Restart', lang:'فا',
    heap:'Free RAM', uptime:'Uptime', wifi:'WiFi',
    temp:'Temperature', hum:'Humidity', dist:'Distance', light:'Light',
    servo:'Servo Motor', effects:'Light Effects', speed:'Speed',
    quickOff:'All Off', quickOn:'All On',
    deviceNames:'Device Names', changePass:'Change Password',
    newPass:'New Password', repeatPass:'Confirm', sysInfo:'System Info',
    saved:'Saved ✓', errConn:'Connection error',
    errShort:'Password too short', errMatch:'Passwords do not match',
    automation:'Automation', rules:'Rules',
  }
};

let currentLang = localStorage.getItem('rb_lang') || 'fa';
function t(k){ return LANG[currentLang][k] || k; }

function applyLang(){
  document.body.setAttribute('lang', currentLang);
  document.documentElement.dir = currentLang==='fa'?'rtl':'ltr';
  document.querySelectorAll('[data-t]').forEach(el=>{ el.textContent=t(el.dataset.t); });
  document.querySelectorAll('[data-t-ph]').forEach(el=>{ el.placeholder=t(el.dataset.tPh); });
  const lb=document.getElementById('langBtn');
  if(lb) lb.textContent=t('lang');
}

function toggleLang(){
  currentLang=currentLang==='fa'?'en':'fa';
  localStorage.setItem('rb_lang',currentLang);
  applyLang();
  if(typeof onLangChange==='function') onLangChange();
}

let ws=null, wsRetry=null;
const wsListeners=[];
let wsLastData={};

function wsConnect(){
  if(ws&&ws.readyState<2) return;
  ws=new WebSocket(`ws://${location.hostname}:81`);
  ws.onopen =()=>{ clearTimeout(wsRetry); setWsLed(true); };
  ws.onclose=()=>{ setWsLed(false); wsRetry=setTimeout(wsConnect,4000); };
  ws.onerror=()=>ws.close();
  ws.onmessage=e=>{
    try{
      const d=JSON.parse(e.data);
      if(d.t==='s') Object.assign(wsLastData,d);
      wsListeners.forEach(fn=>fn(d));
    }catch(_){}
  };
}

function wsSend(obj){ if(ws&&ws.readyState===1) ws.send(JSON.stringify(obj)); }
function wsOn(fn){ wsListeners.push(fn); }

function setWsLed(ok){
  const el=document.getElementById('wsLed');
  if(el){ el.textContent=ok?'●':'○'; el.style.color=ok?'var(--ok)':'var(--danger)'; el.title=ok?'Connected':'Reconnecting…'; }
}

async function authGuard(){
  try{
    const r=await fetch('/api/auth-check',{credentials:'same-origin'});
    if(!r.ok){ location.replace('/login.html'); return false; }
    return true;
  }catch(e){ location.replace('/login.html'); return false; }
}

async function doLogout(){
  await fetch('/api/logout',{method:'POST',credentials:'same-origin'});
  location.replace('/login.html');
}

function cmdRelay(id,on)      { wsSend({a:'relay',id,v:on}); }
function cmdTimer(id,seconds) { wsSend({a:'timer',id,s:seconds}); }
function cmdTimerAdj(id,delta){ wsSend({a:'timer_adj',id,delta}); }
function cmdEffect(e,s)       { wsSend({a:'effect',e,s}); }
function cmdServoSet(us)      { wsSend({a:'servo_set',us}); }
function cmdServoStep(d)      { wsSend({a:'servo_step',d}); }

function fmtTimer(sec){
  if(!sec) return '--:--';
  const h=Math.floor(sec/3600),m=Math.floor((sec%3600)/60),s=sec%60;
  if(h) return `${String(h).padStart(2,'0')}:${String(m).padStart(2,'0')}:${String(s).padStart(2,'0')}`;
  return `${String(m).padStart(2,'0')}:${String(s).padStart(2,'0')}`;
}
function fmtUptime(sec){
  const d=Math.floor(sec/86400),h=Math.floor((sec%86400)/3600),m=Math.floor((sec%3600)/60);
  if(d) return `${d}d ${h}h`;
  if(h) return `${h}h ${m}m`;
  return `${m}m`;
}
function wifiQuality(rssi){
  if(rssi>=-55) return {label:'Excellent',color:'var(--ok)',bars:4};
  if(rssi>=-67) return {label:'Good',     color:'var(--ok)',bars:3};
  if(rssi>=-78) return {label:'Fair',     color:'var(--warn)',bars:2};
  return               {label:'Weak',     color:'var(--danger)',bars:1};
}

function showToast(msg){
  let el=document.getElementById('_toast');
  if(!el){el=document.createElement('div');el.className='toast';el.id='_toast';document.body.appendChild(el);}
  el.textContent=msg; el.classList.add('show');
  clearTimeout(el._t); el._t=setTimeout(()=>el.classList.remove('show'),2600);
}

function drawSparkline(id,data,color){
  const c=document.getElementById(id);
  if(!c||data.length<2) return;
  const dpr=window.devicePixelRatio||1;
  c.width=c.offsetWidth*dpr; c.height=c.offsetHeight*dpr;
  const ctx=c.getContext('2d'); ctx.scale(dpr,dpr);
  const w=c.offsetWidth,h=c.offsetHeight;
  const mn=Math.min(...data)-1,mx=Math.max(...data)+1;
  const xS=w/(data.length-1), yOf=v=>h-((v-mn)/(mx-mn))*h;
  ctx.clearRect(0,0,w,h);
  const grd=ctx.createLinearGradient(0,0,0,h);
  grd.addColorStop(0,color+'44'); grd.addColorStop(1,'transparent');
  ctx.beginPath(); ctx.moveTo(0,yOf(data[0]));
  data.forEach((v,i)=>ctx.lineTo(i*xS,yOf(v)));
  ctx.lineTo(w,h); ctx.lineTo(0,h); ctx.closePath();
  ctx.fillStyle=grd; ctx.fill();
  ctx.beginPath(); ctx.moveTo(0,yOf(data[0]));
  data.forEach((v,i)=>ctx.lineTo(i*xS,yOf(v)));
  ctx.strokeStyle=color; ctx.lineWidth=2; ctx.lineJoin='round'; ctx.stroke();
}

(async()=>{
  const ok=await authGuard();
  if(!ok) return;
  applyLang();
  wsConnect();
})();
