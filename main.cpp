#include <windows.h>
#include <wrl.h>
#include <WebView2.h>
#include <WebView2EnvironmentOptions.h>
#include <thread>
#include <algorithm>
#include "plugins.h"
using namespace Microsoft::WRL;
HWND win;
HWND siteHost;
fs::path root,folder[2];
ComPtr<ICoreWebView2Controller> c[2];
ComPtr<ICoreWebView2> ui,site;
ComPtr<ICoreWebView2Profile7> profile;
ComPtr<ICoreWebView2BrowserExtension> ext[2];
int tab=0,state[]={-1,-1};
bool testing;
bool intro=true;
bool introEnabled=true;
int introVolume=100;
wstring prefs=L"0102";
wstring customColor=L"4987d0";
int volume=100;
bool soundEnabled=true;
void saveOptions(){
 wofstream(root/"appearance.txt")<<customColor<<L' '<<volume<<L' '<<soundEnabled;
}
bool validColor(const wstring& value){
 return value.size()==6&&value.find_first_not_of(L"0123456789abcdefABCDEF")==wstring::npos;
}
wstring windowHex(){
 static const wchar_t* presets[]={L"365b85",L"967ad9",L"46afa6",L"ed896a"};
 return prefs[2]=='4'?customColor:wstring(presets[prefs[2]-'0']);
}
DWORD windowRgb(){return wcstoul(windowHex().c_str(),nullptr,16);}
#include "overlay.h"
void refreshTheme(){
 InvalidateRect(win,nullptr,TRUE);
 syncFrameGlow(win);
 if(popup)popup->PostWebMessageAsString((L"#"+windowHex()).c_str());
 if(!halos[1].effective()){
  if(glow)ShowWindow(glow,SW_HIDE);
 }else if(IsWindowVisible(toast)){
  RECT r;GetWindowRect(toast,&r);
  paintGlow(glow,r.left,r.top,r.right-r.left,r.bottom-r.top,GetDpiForWindow(win)/96.,true);
  SetWindowPos(glow,toast,0,0,0,0,SWP_NOACTIVATE|SWP_SHOWWINDOW|SWP_NOMOVE|SWP_NOSIZE);
 }
}
void layout(){
 RECT r;GetClientRect(win,&r);
 if(IsIconic(win)||r.bottom<=0)return;
 const LONG bar=MulDiv(92,GetDpiForWindow(win),96);
 const LONG pad=MulDiv(12,GetDpiForWindow(win),96);
 RECT shell=r;
 if(!intro&&tab==0&&c[1])shell.right=bar;
 if(c[0]){c[0]->put_Bounds(shell);c[0]->put_IsVisible(TRUE);}
 if(c[1]){
  int width=r.right-bar-pad,height=r.bottom-2*pad;
  SetWindowPos(siteHost,nullptr,bar,pad,width,height,SWP_NOZORDER|SWP_NOACTIVATE);
  int radius=MulDiv(36,GetDpiForWindow(win),96);
  SetWindowRgn(siteHost,CreateRoundRectRgn(0,0,width+1,height+1,radius,radius),TRUE);
  c[1]->put_Bounds({0,0,width,height});c[1]->put_IsVisible(!intro&&tab==0);
  ShowWindow(siteHost,!intro&&tab==0?SW_SHOWNOACTIVATE:SW_HIDE);
 }
}
void syncUI(){
 wstring extra;
 for(auto& h:halos)extra+=L","+to_wstring(h.strength)+(h.enabled?L",1":L",0");
 extra+=(introEnabled?L",1":L",0")+wstring(L",")+to_wstring(introVolume);
 if(ui)ui->PostWebMessageAsString((prefs+L","+to_wstring(state[0])+L","+to_wstring(state[1])+(alerts?L",1":L",0")+L","+customColor+L","+to_wstring(volume)+(soundEnabled?L",1":L",0")+extra).c_str());
}
void mark(int i,int code){
 state[i]=code;syncUI();
 if(testing)ofstream(root/"test.log",ios::app)<<i<<" "<<code<<endl;
}
void install(int i){
 mark(i,1);
 auto path=root/ids[i];if(!testing)path/=to_wstring(GetTickCount64());
 folder[i]=path;
 thread([path,i](){PostMessage(win,WM_APP,i,prepare(path,i,testing));}).detach();
}
void add(int i){
 auto hr=profile->AddBrowserExtension((folder[i]/"extension").c_str(),
 Callback<ICoreWebView2ProfileAddBrowserExtensionCompletedHandler>([i](HRESULT hr,ICoreWebView2BrowserExtension* e){
  if(FAILED(hr)||!e)mark(i,6);
  else{ext[i]=e;mark(i,2);site->Reload();}
  return S_OK;
 }).Get());
 if(FAILED(hr))mark(i,6);
}
void zoom(){if(c[1])c[1]->put_ZoomFactor((8+prefs[3]-'0')/10.);}
void startIntro(){
 if(!introEnabled){intro=false;layout();ui->ExecuteScript(L"finishIntro('disabled')",nullptr);return;}
 auto res=FindResourceW(nullptr,MAKEINTRESOURCEW(3),RT_RCDATA);
 auto bytes=static_cast<const BYTE*>(LockResource(LoadResource(nullptr,res)));
 DWORD size=SizeofResource(nullptr,res),chars=0;
 constexpr DWORD flags=CRYPT_STRING_BASE64|CRYPT_STRING_NOCRLF;
 if(bytes&&CryptBinaryToStringW(bytes,size,flags,nullptr,&chars)){
  wstring data=L"data:video/mp4;base64,";
  auto offset=data.size();data.resize(offset+chars);
  if(CryptBinaryToStringW(bytes,size,flags,data.data()+offset,&chars)&&
     SUCCEEDED(ui->PostWebMessageAsString(data.c_str())))return;
 }
 ui->ExecuteScript(L"finishIntro('error')",nullptr);
}
void message(wstring s){
 if(s==L"startup0"||s==L"startup1"){
  introEnabled=s.back()=='1';
  ofstream(root/"startup.txt")<<introEnabled<<" "<<introVolume;
  return;
 }
 if(s.starts_with(L"introvol")&&s.size()>8&&s.size()<=11&&s.find_first_not_of(L"0123456789",8)==wstring::npos){
  introVolume=clamp(stoi(s.substr(8)),0,100);
  ofstream(root/"startup.txt")<<introEnabled<<" "<<introVolume;
  return;
 }
 if(s.starts_with(L"intro:")){
  if(s!=L"intro:playing"){
   intro=false;layout();InvalidateRect(win,nullptr,TRUE);
  }
  if(testing)wofstream(root/"intro.log",ios::app)<<GetTickCount64()<<L" "<<s<<L" "<<intro<<endl;
  return;
 }
 if(s.starts_with(L"glow")&&s.size()>=7&&s.size()<=9&&s[4]>='0'&&s[4]<='1'&&
    (s[5]=='0'||s[5]=='1')&&s.find_first_not_of(L"0123456789",6)==wstring::npos){
  auto& h=halos[s[4]-'0'];
  h.enabled=s[5]=='1';h.strength=min(100,stoi(s.substr(6)));
  ofstream out(root/"glow.txt");
  for(auto& item:halos)out<<item.strength<<" "<<item.enabled<<"\n";
  refreshTheme();return;
 }
 if(s.starts_with(L"color")&&validColor(s.substr(5))){
  customColor=s.substr(5);prefs[2]='4';wofstream(root/"settings.txt")<<prefs;
  saveOptions();refreshTheme();return;
 }
 if(s.starts_with(L"vol")&&s.size()>3&&s.size()<=6&&s.find_first_not_of(L"0123456789",3)==wstring::npos){
  volume=min(100,stoi(s.substr(3)));saveOptions();
  if(!volume)PlaySoundW(nullptr,nullptr,0);
  return;
 }
 if(s==L"sound0"||s==L"sound1"){
  soundEnabled=s.back()=='1';saveOptions();
  if(!soundEnabled)PlaySoundW(nullptr,nullptr,0);
  return;
 }
 if(s==L"drag"||s==L"resize"){
  if(!IsZoomed(win))PostMessage(win,WM_SYSCOMMAND,s==L"drag"?SC_MOVE+HTCAPTION:SC_SIZE+WMSZ_BOTTOMRIGHT,0);
  return;
 }
 if(s==L"min"){ShowWindow(win,SW_MINIMIZE);return;}
 if(s==L"max"){ShowWindow(win,IsZoomed(win)?SW_RESTORE:SW_MAXIMIZE);return;}
 if(s==L"close"){PostMessage(win,WM_CLOSE,0,0);return;}
 if(s==L"preview"&&site){notifyChat();return;}
 if(s==L"alerts0"||s==L"alerts1"){
  alerts=s.back()=='1';ofstream(root/"alerts.txt")<<alerts;
  if(!alerts&&toast)ShowWindow(toast,SW_HIDE);
  syncUI();return;
 }
 if(s==L"ready"){
  syncUI();
  startIntro();
  if(testing){
   SetTimer(win,75,3000,[](HWND,UINT,UINT_PTR,DWORD){
    ui->ExecuteScript(L"JSON.stringify([introVideo.src.length,introVideo.currentTime,introVideo.readyState,introVideo.error?.message,introVideo.paused,document.visibilityState])",
     Callback<ICoreWebView2ExecuteScriptCompletedHandler>([](HRESULT,LPCWSTR result){
      if(result)wofstream(root/"intro.log",ios::app)<<result<<endl;
      return S_OK;
     }).Get());
   });
   ofstream(root/"options.log",ios::app)<<volume<<" "<<soundEnabled<<" "<<(prefs[2]=='4'&&customColor==L"000000")<<endl;
   ui->ExecuteScript(LR"(go(1);go(2);
    const picker=document.querySelector('input[type=color]'),slider=document.querySelector('input[type=range]');
    picker.value='#ff0033';picker.oninput();
    picker.value='#000000';picker.oninput();
    slider.value=32;slider.oninput();slider.onchange();
    document.querySelectorAll('button.switch')[1].click();
    const sliders=document.querySelectorAll('input[type=range]');
    if(!sliders[1].disabled){sliders[1].value=28;sliders[1].oninput();}
    if(!sliders[2].disabled){sliders[2].value=86;sliders[2].oninput();}
    document.querySelectorAll('button.switch')[2].click();
    document.querySelectorAll('button.switch')[3].click();
    go(0);send('ui-ok'))",nullptr);
  }
  return;
 }
 if(testing)wofstream(root/"ui.log",ios::app)<<s<<endl;
 if(s.size()==2&&s[0]=='t'&&s[1]>='0'&&s[1]<='2'){tab=s[1]-'0';layout();return;}
 if(s.size()==5&&s[0]=='p'&&s.find_first_not_of(L"01234",1)==wstring::npos){
  prefs=s.substr(1);wofstream(root/"settings.txt")<<prefs;zoom();refreshTheme();return;
 }
 if(!site)return;
 if(s==L"back")site->GoBack();
 if(s==L"forward")site->GoForward();
 if(s==L"reload")site->Reload();
 if(s==L"home")site->Navigate(L"https://funpay.com/");
 for(int i=0;i<2;i++){
  if(s==L"open"+to_wstring(i)&&ext[i]){
   auto url=i?wstring(L"https://funpay.com/lite"):L"chrome-extension://"+ids[i]+L"/popup/popup.html";
   site->Navigate(url.c_str());
  }
  if(s==L"store"+to_wstring(i)){
   auto url=L"https://chromewebstore.google.com/detail/"+ids[i];
   ShellExecute(win,L"open",url.c_str(),nullptr,nullptr,SW_SHOW);
  }
  if(s!=L"plugin"+to_wstring(i)||!profile||state[i]<0||state[i]==1)continue;
  if(!ext[i])install(i);
  else{
   mark(i,1);
   auto hr=ext[i]->Remove(Callback<ICoreWebView2BrowserExtensionRemoveCompletedHandler>([i](HRESULT hr){
    if(SUCCEEDED(hr)){ext[i].Reset();mark(i,0);site->Reload();}
    else mark(i,7);
    return S_OK;
   }).Get());
   if(FAILED(hr))mark(i,7);
  }
 }
}
void initSite(){
 if(testing){
  EventRegistrationToken token{};
  site->add_NavigationCompleted(Callback<ICoreWebView2NavigationCompletedEventHandler>(
   [](ICoreWebView2*,ICoreWebView2NavigationCompletedEventArgs* a){
    BOOL ok=FALSE;a->get_IsSuccess(&ok);
    RECT top{},web{};BOOL visible=FALSE;
    c[0]->get_Bounds(&top);c[1]->get_Bounds(&web);c[1]->get_IsVisible(&visible);
    ofstream(root/"test.log",ios::app)<<"navigation "<<ok<<" visible "<<visible<<" header end "<<top.bottom<<" web "<<web.top<<"-"<<web.bottom<<endl;
    site->ExecuteScript(L"JSON.stringify([location.hostname,document.title,document.body.innerText.length])",
     Callback<ICoreWebView2ExecuteScriptCompletedHandler>([](HRESULT,LPCWSTR result){
      if(result)wofstream(root/"page.log")<<result;
      return S_OK;
     }).Get());
    return S_OK;
   }).Get(),&token);
 }
 zoom();watchChat();
 ComPtr<ICoreWebView2_13> v;ComPtr<ICoreWebView2Profile> p;
 if(FAILED(site.As(&v))||FAILED(v->get_Profile(&p))||FAILED(p.As(&profile))){
  mark(0,-2);mark(1,-2);return;
 }
 auto hr=profile->GetBrowserExtensions(Callback<ICoreWebView2ProfileGetBrowserExtensionsCompletedHandler>(
 [](HRESULT hr,ICoreWebView2BrowserExtensionList* list){
  if(!list||FAILED(hr)){mark(0,-2);mark(1,-2);return S_OK;}
  UINT count=0;list->get_Count(&count);
  for(UINT j=0;j<count;j++){
   ComPtr<ICoreWebView2BrowserExtension> e;LPWSTR id=nullptr;
   if(SUCCEEDED(list->GetValueAtIndex(j,&e))&&SUCCEEDED(e->get_Id(&id))){
    for(int i=0;i<2;i++)if(ids[i]==id)ext[i]=e;
    CoTaskMemFree(id);
   }
  }
  for(int i=0;i<2;i++){mark(i,ext[i]?2:0);if(testing&&!ext[i])install(i);}
  return S_OK;
 }).Get());
 if(FAILED(hr)){mark(0,-2);mark(1,-2);}
}
void initShell(){
 EventRegistrationToken token{};
 ui->add_WebMessageReceived(Callback<ICoreWebView2WebMessageReceivedEventHandler>(
 [](ICoreWebView2*,ICoreWebView2WebMessageReceivedEventArgs* a){
  LPWSTR s=nullptr;if(SUCCEEDED(a->TryGetWebMessageAsString(&s))){message(s);CoTaskMemFree(s);}return S_OK;
 }).Get(),&token);
 ui->add_NavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>(
 [](ICoreWebView2*,ICoreWebView2NavigationStartingEventArgs* a){
  LPWSTR url=nullptr;a->get_Uri(&url);
  if(testing&&url)wofstream(root/"ui.log",ios::app)<<wstring(url).substr(0,40)<<endl;
  static bool loaded=false;
  if(loaded||!url||!wstring_view(url).starts_with(L"data:text/html;charset=utf-8;base64,"))a->put_Cancel(TRUE);
  else loaded=true;
  CoTaskMemFree(url);return S_OK;
 }).Get(),&token);
 ComPtr<ICoreWebView2Settings> settings;ui->get_Settings(&settings);
 ComPtr<ICoreWebView2Settings9> regions;
 if(SUCCEEDED(settings.As(&regions)))regions->put_IsNonClientRegionSupportEnabled(TRUE);
 ComPtr<ICoreWebView2Controller2> shellController;
 if(SUCCEEDED(c[0].As(&shellController)))shellController->put_DefaultBackgroundColor({255,0,0,0});
 settings->put_IsZoomControlEnabled(FALSE);settings->put_AreDefaultContextMenusEnabled(FALSE);
 auto res=FindResource(nullptr,MAKEINTRESOURCE(1),RT_RCDATA);
 auto data=(char*)LockResource(LoadResource(nullptr,res));int n=SizeofResource(nullptr,res);
 wstring html(n,0);MultiByteToWideChar(CP_UTF8,0,data,n,html.data(),n);
 ui->NavigateToString(html.c_str());
}
HRESULT error(){
 MessageBox(win,L"Не удалось запустить WebView2. Установите или обновите Microsoft Edge WebView2 Runtime.",L"FunPay Desktop",MB_ICONERROR);
 PostQuitMessage(1);return S_OK;
}
bool runtimeAttempted=false;
void start(int i);
bool installRuntime(){
 if(runtimeAttempted)return false;
 runtimeAttempted=true;
 SetWindowText(win,L"FunPay Desktop — установка WebView2, подождите…");
 thread([](){
  bool ok=false;
  try{
   auto res=FindResourceW(nullptr,MAKEINTRESOURCEW(4),RT_RCDATA);
   auto bytes=LockResource(LoadResource(nullptr,res));auto size=SizeofResource(nullptr,res);
   auto dir=root/L"RuntimeSetup";fs::create_directories(dir);
   auto path=dir/L"MicrosoftEdgeWebview2Setup.exe";
   requireOk(!!ofstream(path,ios::binary).write((const char*)bytes,size));
   wstring command=L"\""+path.wstring()+L"\" /silent /install";
   STARTUPINFO si{sizeof(si)};PROCESS_INFORMATION pi{};
   requireOk(CreateProcessW(path.c_str(),command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,dir.c_str(),&si,&pi));
   CloseHandle(pi.hThread);WaitForSingleObject(pi.hProcess,INFINITE);CloseHandle(pi.hProcess);
   LPWSTR version=nullptr;
   ok=SUCCEEDED(GetAvailableCoreWebView2BrowserVersionString(nullptr,&version))&&version;
   CoTaskMemFree(version);
  }catch(...){}
  PostMessage(win,WM_APP+10,ok,0);
 }).detach();
 return true;
}
void start(int i){
 if(!i&&!runtimeAttempted){
  LPWSTR version=nullptr;
  HRESULT status=GetAvailableCoreWebView2BrowserVersionString(nullptr,&version);
  bool missing=FAILED(status)||!version;CoTaskMemFree(version);
  if(missing&&installRuntime())return;
 }
 auto opts=Make<CoreWebView2EnvironmentOptions>();
 opts->put_AreBrowserExtensionsEnabled(i);
 if(!i)opts->put_AdditionalBrowserArguments(L"--autoplay-policy=no-user-gesture-required");
 auto hr=CreateCoreWebView2EnvironmentWithOptions(nullptr,(root/(i?"Browser":"Interface")).c_str(),opts.Get(),
 Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>([i](HRESULT hr,ICoreWebView2Environment* env){
  if(!env)return error();
  if(!i)initToast(env);
  if(i)siteHost=CreateWindowEx(0,L"STATIC",L"",WS_CHILD|WS_CLIPCHILDREN,0,0,1,1,win,nullptr,GetModuleHandle(nullptr),nullptr);
  auto result=env->CreateCoreWebView2Controller(i?siteHost:win,Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
  [i](HRESULT hr,ICoreWebView2Controller* ctrl){
   if(!ctrl)return error();
   c[i]=ctrl;layout();
   if(i){ctrl->get_CoreWebView2(&site);initSite();}
   else{ctrl->get_CoreWebView2(&ui);initShell();start(1);}return S_OK;
  }).Get());
  if(FAILED(result))return error();return S_OK;
 }).Get());
 if(FAILED(hr))error();
}
LRESULT CALLBACK proc(HWND h,UINT m,WPARAM w,LPARAM l){
 switch(m){
 case WM_APP+10:
  SetWindowText(win,L"FunPay Desktop");
  if(w)start(0);
  else{MessageBox(win,L"Не удалось установить WebView2. Проверьте подключение к интернету и запустите приложение снова.",L"FunPay Desktop",MB_ICONERROR);PostMessage(win,WM_CLOSE,0,0);}
  return 0;
 case WM_WINDOWPOSCHANGED:{
  auto result=DefWindowProc(h,m,w,l);syncFrameGlow(h);return result;
 }
 case WM_NCLBUTTONDBLCLK:if(w==HTCAPTION){ShowWindow(h,IsZoomed(h)?SW_RESTORE:SW_MAXIMIZE);return 0;}break;
 case WM_ERASEBKGND:{
  auto rgb=intro?0:windowRgb();
  RECT r;GetClientRect(h,&r);auto brush=CreateSolidBrush(RGB(rgb>>16,rgb>>8,rgb));
  auto dc=(HDC)w;
  FillRect(dc,&r,brush);DeleteObject(brush);return 1;
 }
 case WM_APP:if(l)mark((int)w,(int)l+2);else add((int)w);return 0;
 case WM_SIZE:{
  if(w==SIZE_MINIMIZED)return 0;
  int d=MulDiv(64,GetDpiForWindow(h),96);
  SetWindowRgn(h,w==SIZE_MAXIMIZED?nullptr:CreateRoundRectRgn(0,0,LOWORD(l)+1,HIWORD(l)+1,d,d),TRUE);
  if(win)layout();return 0;
 }
 case WM_NCHITTEST:{
  POINT pt{(short)LOWORD(l),(short)HIWORD(l)};ScreenToClient(h,&pt);
  RECT r;GetClientRect(h,&r);
  if(!IsZoomed(h)){
   if(pt.x>r.right-28&&pt.y>r.bottom-28)return HTBOTTOMRIGHT;
   if(pt.x<7)return HTLEFT;
   if(pt.x>=r.right-7)return HTRIGHT;
   if(pt.y>=r.bottom-7)return HTBOTTOM;
  }
  return HTCLIENT;
 }
 case WM_DPICHANGED:{auto r=(RECT*)l;SetWindowPos(h,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER);return 0;}
 case WM_GETMINMAXINFO:{
  auto mm=(MINMAXINFO*)l;MONITORINFO info{sizeof(info)};
  GetMonitorInfo(MonitorFromWindow(h,MONITOR_DEFAULTTONEAREST),&info);
  auto r=info.rcWork;
  mm->ptMaxPosition={r.left-info.rcMonitor.left,r.top-info.rcMonitor.top};
  mm->ptMaxSize={r.right-r.left,r.bottom-r.top};
  mm->ptMinTrackSize={MulDiv(800,GetDpiForWindow(h),96),MulDiv(540,GetDpiForWindow(h),96)};return 0;
 }
 case WM_DESTROY:if(frameGlow)DestroyWindow(frameGlow);for(auto& ctrl:c)if(ctrl)ctrl->Close();PostQuitMessage(0);return 0;
 }
 return DefWindowProc(h,m,w,l);
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,LPWSTR args,int show){
 SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
 CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
 testing=wstring(args)==L"--test";
 root=testing?fs::current_path()/"test-profile":fs::path(_wgetenv(L"LOCALAPPDATA"))/"FunPay Desktop";
 fs::create_directories(root);
 ifstream(root/"alerts.txt")>>alerts;
 {bool on;int value;if(ifstream(root/"startup.txt")>>on>>value){introEnabled=on;introVolume=clamp(value,0,100);intro=on;}}
 {ifstream glowConfig(root/"glow.txt");
 for(auto& h:halos){
  int strength;bool on;
  if(glowConfig>>strength>>on)h={clamp(strength,0,100),on};
 }}
 wstring saved;wifstream(root/"settings.txt")>>saved;
 if(saved.size()==4&&saved.find_first_not_of(L"01234")==wstring::npos&&saved[0]<='1'&&saved[1]<='2')prefs=saved;
 wstring color;int level;bool enabled;
 if(wifstream(root/"appearance.txt")>>color>>level>>enabled&&validColor(color)){
  customColor=color;volume=clamp(level,0,100);soundEnabled=enabled;
 }
 WNDCLASSEX wc{sizeof(wc)};wc.hInstance=instance;wc.lpfnWndProc=proc;wc.lpszClassName=L"FunPayDesktop";wc.hCursor=LoadCursor(nullptr,IDC_ARROW);
 auto appIcon=[instance](int x,int y){
  return (HICON)LoadImage(instance,MAKEINTRESOURCE(101),IMAGE_ICON,GetSystemMetrics(x),GetSystemMetrics(y),LR_SHARED);
 };
 wc.hIcon=appIcon(SM_CXICON,SM_CYICON);
 wc.hIconSm=appIcon(SM_CXSMICON,SM_CYSMICON);
 RegisterClassEx(&wc);
 RECT work;SystemParametersInfo(SPI_GETWORKAREA,0,&work,0);
 int width=min(1220L,work.right-work.left),height=min(820L,work.bottom-work.top);
 win=CreateWindow(wc.lpszClassName,L"FunPay Desktop",WS_POPUP|WS_SYSMENU|WS_MINIMIZEBOX|WS_MAXIMIZEBOX|WS_CLIPCHILDREN,
  (work.left+work.right-width)/2,(work.top+work.bottom-height)/2,width,height,nullptr,nullptr,instance,nullptr);
 if(testing)SetTimer(win,1,15000,[](HWND h,UINT,UINT_PTR,DWORD){PostMessage(h,WM_CLOSE,0,0);});
 SendMessage(win,WM_SETICON,ICON_BIG,(LPARAM)wc.hIcon);
 SendMessage(win,WM_SETICON,ICON_SMALL,(LPARAM)wc.hIconSm);
 if(testing)SetTimer(win,2,4500,[](HWND h,UINT,UINT_PTR,DWORD){KillTimer(h,2);if(popup){prefs[0]='0';notifyChat();}});
 ShowWindow(win,testing?SW_SHOWNOACTIVATE:show);start(0);
 MSG msg;while(GetMessage(&msg,nullptr,0,0)>0){TranslateMessage(&msg);DispatchMessage(&msg);}
 return (int)msg.wParam;
}

