#pragma once
#include <cmath>
#include <mmsystem.h>
HWND glow{},frameGlow{};
struct GlowSettings{
 int strength=52;
 bool enabled=true;
 int effective()const{return enabled?strength:0;}
} halos[2];
void paintGlow(HWND& layer,int x,int y,int width,int height,double scale,bool top){
 if(!layer)layer=CreateWindowEx(WS_EX_LAYERED|WS_EX_TRANSPARENT|WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW|(top?WS_EX_TOPMOST:0),
   L"STATIC",L"",WS_POPUP,0,0,1,1,nullptr,nullptr,GetModuleHandle(nullptr),nullptr);
 const int pad=int(30*scale);
 SIZE sz{width+2*pad,height+2*pad};
 BITMAPINFO bi{};bi.bmiHeader={sizeof(BITMAPINFOHEADER),sz.cx,-sz.cy,1,32,BI_RGB};
 HDC dc=CreateCompatibleDC(nullptr);void* pixels=nullptr;
 auto bmp=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,&pixels,nullptr,0);
 if(!bmp){DeleteDC(dc);return;}
 auto prev=SelectObject(dc,bmp);
 auto out=static_cast<DWORD*>(pixels);
 const auto rgb=windowRgb();
 const DWORD red=rgb>>16,green=(rgb>>8)&255,blue=rgb&255;
 for(int j=0;j<sz.cy;j++)for(int i=0;i<sz.cx;i++){
  if(i==pad*3&&j>=pad*3&&j<sz.cy-pad*3&&sz.cx>6*pad){
   auto skip=sz.cx-6*pad;memset(out,0,skip*sizeof(DWORD));out+=skip;i+=skip;
  }
  double dx=max(0.,(abs(i+.5-sz.cx*.5)-width*.5)/scale+32);
  double dy=max(0.,(abs(j+.5-sz.cy*.5)-height*.5)/scale+32);
  double d=max(0.,sqrt(dx*dx+dy*dy)-32);
  DWORD a=DWORD(255*exp(-d*d/166.));
  *out++=(a<<24)|((a*red/255)<<16)|((a*green/255)<<8)|(a*blue/255);
 }
 POINT dest{x-pad,y-pad},src{};
 BLENDFUNCTION blend{AC_SRC_OVER,0,BYTE(halos[top].effective()*255/100),AC_SRC_ALPHA};
 BOOL updated=UpdateLayeredWindow(layer,nullptr,&dest,&sz,dc,&src,0,&blend,ULW_ALPHA);
 if(testing){
  DWORD sample=static_cast<DWORD*>(pixels)[(sz.cy/2)*sz.cx+pad];
  ofstream(root/"glow-test.log",ios::app)<<(top?"toast ":"window ")<<updated<<" "<<hex<<sample<<endl;
 }
 SelectObject(dc,prev);DeleteObject(bmp);DeleteDC(dc);
}
void syncFrameGlow(HWND h){
 static bool busy=false;
 if(busy||h!=win)return;
 busy=true;
 if(!halos[0].effective()||!IsWindowVisible(h)||IsIconic(h)||IsZoomed(h)){
  if(frameGlow)ShowWindow(frameGlow,SW_HIDE);
 }else{
  RECT r;GetWindowRect(h,&r);
  int width=r.right-r.left,height=r.bottom-r.top,dpi=GetDpiForWindow(h);
  static int lastW=0,lastH=0,lastDpi=0;
  static DWORD lastColor=0xffffffff;
  static int lastStrength=-1;
  if(width!=lastW||height!=lastH||dpi!=lastDpi||!frameGlow||lastColor!=windowRgb()||lastStrength!=halos[0].effective()){
   lastStrength=halos[0].effective();
   lastColor=windowRgb();
   paintGlow(frameGlow,r.left,r.top,width,height,dpi/96.,false);
   lastW=width;lastH=height;lastDpi=dpi;
  }
  int pad=30*dpi/96;
  SetWindowPos(frameGlow,h,r.left-pad,r.top-pad,0,0,SWP_NOSIZE|SWP_NOACTIVATE|SWP_SHOWWINDOW|SWP_NOOWNERZORDER);
 }
 busy=false;
}
HWND toast{};
POINT anchor{};
int slideDistance,toastPad;
ULONGLONG motionStart;
bool leaving=false;
void moveToast(){
 if(testing)ofstream(root/"motion.log",ios::app)<<GetTickCount64()<<" "<<leaving<<" "<<motionStart<<endl;
 double t=min(1.,(GetTickCount64()-motionStart)/(leaving?230.:330.));
 double progress=leaving?t*t*t:pow(1.-t,3);
 int x=anchor.x+int(round(slideDistance*progress));
 auto batch=BeginDeferWindowPos(2);
 constexpr auto flags=SWP_NOACTIVATE|SWP_NOSIZE|SWP_SHOWWINDOW;
 batch=DeferWindowPos(batch,toast,HWND_TOPMOST,x,anchor.y,0,0,flags);
 if(glow&&halos[1].effective())batch=DeferWindowPos(batch,glow,toast,x-toastPad,anchor.y-toastPad,0,0,flags);
 EndDeferWindowPos(batch);
 if(t>=1){
  KillTimer(toast,2);
  if(leaving)ShowWindow(toast,SW_HIDE);
  else SetTimer(toast,1,6500,nullptr);
 }
}
bool alerts=true;
wstring senderName,previewText,chatNode;
wstring chatUrl(){
 return L"https://funpay.com/chat/"+(chatNode.empty()?wstring():L"?node="+chatNode);
}
LRESULT CALLBACK toastProc(HWND h,UINT m,WPARAM w,LPARAM l){
 switch(m){
 case WM_SHOWWINDOW:if(!w){KillTimer(h,1);KillTimer(h,2);if(glow)ShowWindow(glow,SW_HIDE);}break;
 case WM_MOUSEACTIVATE:return MA_NOACTIVATE;
 case WM_TIMER:if(w==2){moveToast();return 0;}if(w!=1)break;
 case WM_RBUTTONUP:{
  KillTimer(h,1);
  if(!leaving){
   RECT r;GetWindowRect(h,&r);
   double pos=clamp(double(r.left-anchor.x)/slideDistance,0.,1.);
   leaving=true;motionStart=GetTickCount64()-ULONGLONG(230*cbrt(pos));
   SetTimer(h,2,15,nullptr);
  }
  return 0;
 }
 case WM_LBUTTONUP:
  if(testing){ofstream(root/"motion.log",ios::app)<<"click"<<endl;return 0;}
  ShowWindow(h,SW_HIDE);
  if(IsIconic(win))ShowWindow(win,SW_RESTORE);
  SetForegroundWindow(win);
  ui->ExecuteScript(L"go(0)",nullptr);
  site->Navigate(chatUrl().c_str());return 0;
 case WM_PAINT:{
  PAINTSTRUCT ps;HDC dc=BeginPaint(h,&ps);
  RECT r;GetClientRect(h,&r);
  auto px=[&](int n){return MulDiv(n,r.right,354);};
  auto fill=[&](RECT box,COLORREF color){
   auto brush=CreateSolidBrush(color);FillRect(dc,&box,brush);DeleteObject(brush);
  };
  fill(r,RGB(25,30,42));
  fill({0,0,px(5),r.bottom},RGB(101,132,255));
  SetBkMode(dc,TRANSPARENT);
  auto line=[&](int y,int size,int weight,COLORREF color,LPCWSTR text){
   auto font=CreateFont(-px(size),0,0,0,weight,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
   auto old=SelectObject(dc,font);SetTextColor(dc,color);
   RECT box{px(22),px(y),r.right-px(16),px(y+size+7)};
   DrawText(dc,text,-1,&box,DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);
   SelectObject(dc,old);DeleteObject(font);
  };
  bool en=prefs[0]=='1';
  line(12,14,600,RGB(144,170,255),L"FunPay Desktop");
  line(34,19,600,RGB(250,251,255),senderName.empty()?(en?L"New message":L"Новое сообщение"):senderName.c_str());
  line(64,15,400,RGB(212,220,239),previewText.empty()?(en?L"Open chats  →":L"Открыть чаты  →"):previewText.c_str());
  EndPaint(h,&ps);return 0;
 }
 }
 return DefWindowProc(h,m,w,l);
}
ComPtr<ICoreWebView2Controller> popupController;
ComPtr<ICoreWebView2> popup;
wstring picture,toastData;
void initToast(ICoreWebView2Environment* env){
 WNDCLASS wc{};wc.hInstance=GetModuleHandle(nullptr);wc.lpfnWndProc=toastProc;
 wc.lpszClassName=L"FunPayMessage";wc.hCursor=LoadCursor(nullptr,IDC_HAND);RegisterClass(&wc);
 toast=CreateWindowEx(WS_EX_TOPMOST|WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,wc.lpszClassName,L"FunPay",WS_POPUP,
   0,0,317,95,nullptr,nullptr,wc.hInstance,nullptr);
 env->CreateCoreWebView2Controller(toast,Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
 [](HRESULT,ICoreWebView2Controller* ctrl){
  if(!ctrl)return S_OK;
  popupController=ctrl;ctrl->get_CoreWebView2(&popup);
  RECT r;GetClientRect(toast,&r);ctrl->put_Bounds(r);
  ComPtr<ICoreWebView2Settings> settings;popup->get_Settings(&settings);
  settings->put_AreDefaultContextMenusEnabled(FALSE);settings->put_IsZoomControlEnabled(FALSE);
  EventRegistrationToken token{};
  popup->add_WebMessageReceived(Callback<ICoreWebView2WebMessageReceivedEventHandler>(
   [](ICoreWebView2*,ICoreWebView2WebMessageReceivedEventArgs* a){
    LPWSTR raw=nullptr;
    if(SUCCEEDED(a->TryGetWebMessageAsString(&raw))){
     wstring s(raw);CoTaskMemFree(raw);
     if(s==L"ready"){
      popup->PostWebMessageAsString((L"#"+windowHex()).c_str());
      if(!toastData.empty())popup->PostWebMessageAsString(toastData.c_str());
     }
     if(s==L"close")PostMessage(toast,WM_RBUTTONUP,0,0);
     if(s==L"open:"+chatNode&&site&&ui&&IsWindowVisible(toast))SendMessage(toast,WM_LBUTTONUP,0,0);
     if(testing&&s==L"rendered")ofstream(root/"test.log",ios::app)<<"rendered"<<endl;
    }
    return S_OK;
   }).Get(),&token);
  popup->NavigateToString(LR"HTML(<!doctype html><meta charset=utf-8><meta name=referrer content=no-referrer>
<style>
body{background:#4886cf;color:#000;margin:0;height:100vh;display:flex;align-items:center;gap:8px;padding:0 10px 0 19px;font:20px "Segoe UI",sans-serif;cursor:pointer;user-select:none;overflow:hidden}
aside{flex:none;width:64px;height:64px;position:relative}img,svg{position:absolute;width:100%;height:100%;object-fit:cover}img{background:#dcecff;border-radius:50%}img:not([hidden])+svg{display:none}
main{min-width:0;flex:1}b,span{display:block;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}b{font:700 29px/35px Arial,sans-serif;letter-spacing:5.5px;margin:0 0 4px 5px}span{line-height:26px}
</style><aside><svg viewBox="0 0 64 64"><path d="M1 63Q1 40 20 33Q32 43 44 33Q63 40 63 63Z"/><circle cx="32" cy="17" r="17"/></svg></aside>
<main><b></b><span></span></main>
<script>
const send=s=>chrome.webview.postMessage(s);let node='';
chrome.webview.addEventListener('message',e=>{
 if(/^#[0-9a-f]{6}$/i.test(e.data)){
  const [r,g,b]=e.data.slice(1).match(/../g).map(v=>parseInt(v,16));
  document.body.style.backgroundColor=e.data;
  document.body.style.color=r*.299+g*.587+b*.114<115?'white':'black';
  document.querySelector('svg').style.fill='currentColor';
  return;
 }
 const [id,name,text,url]=e.data.split('\n');node=id;
 const nick=document.querySelector('b'),body=document.querySelector('span');
 nick.textContent=name;body.textContent=text;
 nick.style.letterSpacing=name.length>9?'1px':'5.5px';nick.style.fontSize=name.length>11?'21px':'29px';
 body.style.fontSize='20px';body.style.letterSpacing='-.15px';if(body.scrollWidth>body.clientWidth)body.style.fontSize='19px';
 document.querySelector('img')?.remove();
 if(url){const img=new Image();img.draggable=false;img.hidden=true;img.onload=()=>img.hidden=false;img.src=url;document.querySelector('aside').prepend(img)}
 send('rendered')
});
onpointerup=e=>send(e.button===0?'open:'+node:'close');send('ready')
</script>)HTML");
  return S_OK;
 }).Get());
}
bool playChime(){
 if(!soundEnabled||!volume)return false;
 auto resource=FindResourceW(nullptr,MAKEINTRESOURCEW(2),L"WAVE");
 if(!resource)return false;
 auto bytes=(const BYTE*)LockResource(LoadResource(nullptr,resource));
 size_t size=SizeofResource(nullptr,resource);
 if(!bytes||size<44)return false;
 // SND_MEMORY needs the samples to remain valid until playback ends.
 static vector<BYTE> audio;
 PlaySoundW(nullptr,nullptr,0);
 audio.assign(bytes,bytes+size);
 for(size_t pos=12;pos+8<=size;){
  DWORD length;memcpy(&length,bytes+pos+4,4);
  if(length>size-pos-8)return false;
  if(!memcmp(bytes+pos,"data",4)){
   for(size_t i=pos+8;i+1<pos+8+length;i+=2){
    short sample;memcpy(&sample,bytes+i,2);
    sample=short(sample*volume/100);memcpy(audio.data()+i,&sample,2);
   }
   return PlaySoundW((LPCWSTR)audio.data(),nullptr,SND_MEMORY|SND_ASYNC|SND_NODEFAULT);
  }
  pos+=8+length+(length&1);
 }
 return false;
}
void notifyChat(wstring node={},wstring name=L"UserName",wstring body={},wstring avatar={}){
 if(!testing||name==L"UserName"){
  BOOL played=playChime();
  if(testing)ofstream(root/"motion.log",ios::app)<<"sound "<<played<<endl;
 }
 if(testing)ofstream(root/"motion.log",ios::app)<<"notify "<<GetTickCount64()<<endl;
 chatNode=node;senderName=name;previewText=body;
 if(node.empty()&&name==L"UserName"&&body.empty())previewText=prefs[0]=='1'?L"hi, can I buy this?":L"привет, могу купить?";
 bool en=prefs[0]=='1';
 toastData=node+L"\n"+(name.empty()?(en?L"New message":L"Новое сообщение"):name)+L"\n"+
   (previewText.empty()?(en?L"Open chat":L"Открыть чат"):previewText)+L"\n"+avatar;
 if(popup){
  popup->PostWebMessageAsString((L"#"+windowHex()).c_str());
  popup->PostWebMessageAsString(toastData.c_str());
 }
 MONITORINFO info{sizeof(info)};GetMonitorInfo(MonitorFromWindow(win,MONITOR_DEFAULTTONEAREST),&info);
 auto px=[](int n){return MulDiv(n,GetDpiForWindow(win),96);};
 int x=info.rcWork.right-px(347),y=info.rcWork.bottom-px(125);
 bool visible=IsWindowVisible(toast);
 KillTimer(toast,1);KillTimer(toast,2);
 anchor={x,y};toastPad=30*GetDpiForWindow(win)/96;
 slideDistance=info.rcMonitor.right-x+toastPad;
 leaving=false;
 if(halos[1].effective())paintGlow(glow,x,y,px(317),px(95),GetDpiForWindow(win)/96.,true);
 SetWindowRgn(toast,CreateRoundRectRgn(0,0,px(317)+1,px(95)+1,px(64),px(64)),TRUE);
 if(popupController){popupController->put_Bounds({0,0,px(317),px(95)});popupController->put_IsVisible(TRUE);}
 SetWindowPos(toast,HWND_TOPMOST,x,y,px(317),px(95),SWP_NOACTIVATE|SWP_NOMOVE);
 motionStart=GetTickCount64()-(visible?330:0);
 SetTimer(toast,2,15,nullptr);moveToast();
 InvalidateRect(toast,nullptr,TRUE);
 if(testing)ofstream(root/"test.log",ios::app)<<"overlay "<<IsWindowVisible(toast)<<" focus "<<(GetForegroundWindow()==toast)<<endl;
}
void watchChat(){
 SetTimer(win,42,10000,[](HWND,UINT,UINT_PTR,DWORD){
  if(site&&alerts)site->ExecuteScript(L"if(location.origin==='https://funpay.com')window.fpDesktopCheck?.()",nullptr);
 });
 EventRegistrationToken token{};
 site->add_WebMessageReceived(Callback<ICoreWebView2WebMessageReceivedEventHandler>(
 [](ICoreWebView2*,ICoreWebView2WebMessageReceivedEventArgs* a){
  LPWSTR src=nullptr,msg=nullptr;a->get_Source(&src);a->TryGetWebMessageAsString(&msg);
  if(alerts&&src&&wstring_view(src).starts_with(L"https://funpay.com/")&&msg){
   wstring data(msg);
   if(data.starts_with(L"status:")&&data.size()<100&&data.find_first_not_of(L"0123456789: ",7)==wstring::npos)
    wofstream(root/"monitor.txt")<<data<<L" "<<GetTickCount64();
   auto a=data.find(L'\n'),b=data.find(L'\n',a+1);
   if(data.starts_with(L"fp:")&&a>=3&&a<=23&&b!=wstring::npos&&data.size()<3000){
    auto node=data.substr(3,a-3);
    if(node.find_first_not_of(L"0123456789")==wstring::npos){
     auto split=data.find(L'\n',b+1);
     auto avatar=split==wstring::npos?wstring():data.substr(split+1);
     if(!avatar.starts_with(L"https://sfunpay.com/")&&!avatar.starts_with(L"https://funpay.com/"))avatar.clear();
     notifyChat(node,data.substr(a+1,b-a-1),data.substr(b+1,split-b-1),avatar);
     if(testing)ofstream(root/"test.log",ios::app)<<"matched "<<(senderName==L"Demo"&&previewText==L"Hello"&&chatUrl()==L"https://funpay.com/chat/?node=987")<<endl;
    }
   }
  }
  CoTaskMemFree(src);CoTaskMemFree(msg);return S_OK;
 }).Get(),&token);
 auto script=LR"JS(
 (()=>{
 if(top!==window||location.origin!=='https://funpay.com')return;
 function watch(){
   const signal=document.querySelector('#chat-notification');
   // Keep the site's incoming-message events, but play only the desktop chime.
   signal?.querySelectorAll('audio').forEach(audio=>audio.muted=true);
   const badge=document.querySelector('ul.nav .badge-chat');
   const id=()=>Number(signal?.getAttribute('data-message'))||0;
   const count=()=>Number(badge?.textContent)||0;
   let last=id(), unread=count(), sequence=0;
   const seen=new Set();
   function show(hit){
     const [node='',name='',body='',key='',avatar='']=hit||[];
     const unique=String(key).replace(/^message-/,'');
     if(unique&&seen.has(unique))return;
     if(unique)seen.add(unique);
     if(seen.size>500)seen.delete(seen.values().next().value);
     chrome.webview.postMessage('fp:'+node+'\n'+name+'\n'+body+'\n'+avatar);
   }
   const clean=s=>(s||'').replace(/\s+/g,' ').trim();
   function find(doc,mid,quiet){
     const rows=[...doc.querySelectorAll('.contact-item[data-id]')];
     const item=mid?doc.querySelector('#message-'+mid):null;
     const chat=item?.closest('.chat') || (quiet?doc.querySelector('.chat[data-id]'):null);
     const row=rows.find(r=>mid&&Number(r.dataset.nodeMsg)===mid)
       || (chat&&rows.find(r=>r.dataset.id===chat.dataset.id))
       || (!mid&&!quiet&&rows.filter(r=>r.classList.contains('unread')).length===1&&rows.find(r=>r.classList.contains('unread')));
     const node=row?.dataset?.id||chat?.dataset.id;
     if(!node||!/^\d+$/.test(node))return;
     const msg=item||(quiet?chat?.querySelector('.chat-msg-item:last-child'):null);
     const name=clean(row?.querySelector?.('.media-user-name,.contact-item-name')?.textContent||msg?.querySelector('.chat-msg-author-link')?.textContent||chat?.querySelector('.chat-header .media-user-name')?.textContent);
     const body=clean(msg?.querySelector('.chat-msg-text')?.textContent||row?.querySelector?.('.contact-item-message')?.textContent);
     let avatar='';
     try{
       const pic=row?.querySelector?.('.avatar-photo,.avatar img,img.avatar,.media-left [style*="url"],.media-left img');
       const src=pic?.getAttribute('src')||pic?.style.backgroundImage.match(/url\(["']?([^"')]+)["']?\)/)?.[1];
       if(src)avatar=new URL(src,location.origin).href;
     }catch{}
     if(name)return [node,name.slice(0,90),body.slice(0,800),mid||msg?.id||row?.dataset?.nodeMsg,avatar];
   }
   async function notify(mid,quiet=false){
     const current=++sequence;
     await new Promise(resolve=>setTimeout(resolve,150));
     if(current!==sequence)return;
     let hit=find(document,mid,quiet);
     if(!hit){
       try{
         const res=await fetch('/chat/',{cache:'no-store',mode:'same-origin',signal:AbortSignal.timeout(4500)});
         if(res.ok)hit=find(new DOMParser().parseFromString(await res.text(),'text/html'),mid,false);
       }catch{}
     }
     if(current!==sequence)return;
     show(hit);
   }
   let baseline=null,busy=false,retry=0;
   const status=(code,rows=[])=>chrome.webview.postMessage('status:'+[
     +!!signal,+!!badge,+!!document.querySelector('#live-counters'),code,rows.length,
     rows.filter(r=>r.dataset.nodeMsg).length,rows.filter(r=>r.querySelector('.media-user-name')).length,
     rows.filter(r=>r.classList.contains('unread')).length,
     rows.filter(r=>r.querySelector('.avatar-photo,.avatar img,img.avatar,.media-left [style*="url"],.media-left img')).length,
     rows.filter(r=>r.innerHTML.includes('sfunpay.com')).length].join(' '));
   function scan(doc){
     const rows=[...doc.querySelectorAll('.contact-item[data-id]')];
     status(200,rows);
     if(!rows.length&&!doc.querySelector('.chat-contacts'))return;
     const latest=new Map();
     for(const row of rows.reverse()){
       const node=row.dataset.id,key=row.dataset.nodeMsg;
       if(!/^\d+$/.test(node)||!key)continue;
       latest.set(node,key);
       if(!baseline||!row.classList.contains('unread')||baseline.get(node)===key)continue;
       const hit=find(doc,Number(key),false);
       if(hit)show(hit);
     }
     baseline=latest;
   }
   window.fpDesktopCheck=async()=>{
     if(busy||Date.now()<retry)return;
     busy=true;
     try{
       const res=await fetch('/chat/',{cache:'no-store',mode:'same-origin',signal:AbortSignal.timeout(8000)});
       if(!res.ok){status(res.status);retry=Date.now()+60000;return}
       scan(new DOMParser().parseFromString(await res.text(),'text/html'));
     }catch{status(0);retry=Date.now()+20000}
     finally{busy=false}
   };
   status(1);
   if(TEST_MODE){
     const fixture=document.querySelector('#chat-notification');
     scan(fixture);
     fixture.querySelectorAll('a')[1].dataset.nodeMsg='44';
     scan(fixture);
     fixture.querySelectorAll('a')[1].dataset.nodeMsg='43';
   }else window.fpDesktopCheck();
   function update(){
     const next=id(), n=count();
     if(next>last || n>unread)notify(next>last?next:0);
     last=Math.max(last,next);unread=n;
   }
   const observer=new MutationObserver(update);
   if(signal){
     observer.observe(signal,{attributes:true,attributeFilter:['data-message']});
     signal.addEventListener('play',e=>{if(e.target.matches('.quiet'))notify(0,true)},true);
   }
   if(badge)observer.observe(badge,{childList:true,characterData:true,subtree:true});
   return update;
 }
 window.addEventListener('DOMContentLoaded',()=>{
   if(TEST_MODE){
     const fixture=document.createElement('div');
     fixture.id='chat-notification';fixture.dataset.message='42';
     fixture.innerHTML='<a class="contact-item unread" data-id="123" data-node-msg="41"></a><a class="contact-item unread" data-id="987" data-node-msg="43"><span class="media-user-name">Demo</span><div class="contact-item-message">Hello</div></a>';
     document.body.prepend(fixture);watch();
     setTimeout(()=>fixture.dataset.message='43',250);
   }else watch();
 },{once:true});
 })();
 )JS";
 wstring code=script;while(code.find(L"TEST_MODE")!=wstring::npos)code.replace(code.find(L"TEST_MODE"),9,testing?L"true":L"false");
 site->AddScriptToExecuteOnDocumentCreated(code.c_str(),
 Callback<ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler>([](HRESULT,LPCWSTR){
  site->Navigate(L"https://funpay.com/");return S_OK;
 }).Get());
}




