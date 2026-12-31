#define UNICODE
#define _UNICODE
#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <initguid.h>
#include <uiautomation.h>
#include <string>
#include <vector>
#include <algorithm>
#include <cstdio>
using namespace std;
constexpr UINT TRAY=WM_APP+1, MENU=WM_APP+2;
const wchar_t cls[]=L"PacificBeijingClock.Controller.1", runKey[]=L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
HWND mainWin;
IUIAutomation* automation;
DYNAMIC_TIME_ZONE_INFORMATION zones[2];
SYSTEMTIME timesNow[2];
NOTIFYICONDATAW tray{};
UINT taskbarCreated;
bool preferDates=true,paused=false,light=false,testing=false;
struct Panel{HWND bar,win; RECT box;};
vector<Panel> panels;
wstring command;
constexpr wchar_t settingsKey[]=L"Software\\PacificBeijingClock";
bool readDates(const wchar_t* key=settingsKey){
 DWORD value=1,size=sizeof(value);
 return RegGetValueW(HKEY_CURRENT_USER,key,L"ShowDate",RRF_RT_REG_DWORD,nullptr,&value,&size)!=ERROR_SUCCESS||value!=0;
}
bool saveDates(bool show,const wchar_t* key=settingsKey){
 DWORD value=show;
 return RegSetKeyValueW(HKEY_CURRENT_USER,key,L"ShowDate",REG_DWORD,&value,sizeof(value))==ERROR_SUCCESS;
}
// Timer 5 is only armed if Explorer is unavailable.
bool trayReady=false;
unsigned trayDelay=1000;
void refreshTray(){
 if(testing)return;
 bool wasReady=trayReady;
 trayReady=Shell_NotifyIconW(wasReady?NIM_MODIFY:NIM_ADD,&tray)!=FALSE;
 if(!trayReady)trayReady=Shell_NotifyIconW(wasReady?NIM_ADD:NIM_MODIFY,&tray)!=FALSE;
 if(trayReady){KillTimer(mainWin,5);trayDelay=1000;}
 else{SetTimer(mainWin,5,trayDelay,nullptr);trayDelay=min(30000u,trayDelay*2);}
}
bool setupZones(){
 for(int j=0;j<2;j++){
  for(DWORD i=0;;i++){
   if(EnumDynamicTimeZoneInformation(i,&zones[j])!=ERROR_SUCCESS)return false;
   if(!wcscmp(zones[j].TimeZoneKeyName,j?L"China Standard Time":L"Pacific Standard Time"))break;
  }
  zones[j].DynamicDaylightTimeDisabled=FALSE;
 }
 return true;
}
bool convertTime(SYSTEMTIME utc){
 for(int i=0;i<2;i++)if(!SystemTimeToTzSpecificLocalTimeEx(&zones[i],&utc,&timesNow[i]))return false;
 return true;
}
void update(){
 SYSTEMTIME utc;GetSystemTime(&utc);
 if(!convertTime(utc)){SetTimer(mainWin,2,1000,nullptr);return;}
 DWORD n=0,size=4;
 RegGetValueW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",L"SystemUsesLightTheme",RRF_RT_REG_DWORD,nullptr,&n,&size);
 light=n!=0;
 auto a=timesNow[0],b=timesNow[1];
 swprintf_s(tray.szTip,L"美西  %04d/%02d/%02d  %02d:%02d\n北京  %04d/%02d/%02d  %02d:%02d",a.wYear,a.wMonth,a.wDay,a.wHour,a.wMinute,b.wYear,b.wMonth,b.wDay,b.wHour,b.wMinute);
 refreshTray();
 for(auto p:panels)InvalidateRect(p.win,nullptr,FALSE);
 SetTimer(mainWin,2,60050-utc.wSecond*1000-utc.wMilliseconds,nullptr);
}
// Read only the empty gutter next to the clock, with a theme fallback.
COLORREF clockBackground(HWND w){
 RECT r;GetWindowRect(w,&r);
 COLORREF fallback=light?RGB(225,235,246):RGB(33,35,40);
 HDC desktop=GetDC(nullptr);
 if(!desktop)return fallback;
 COLORREF sample=GetPixel(desktop,r.left-2,r.top+5);
 ReleaseDC(nullptr,desktop);
 if(sample==CLR_INVALID)return fallback;
 int luminance=(3*GetRValue(sample)+6*GetGValue(sample)+GetBValue(sample))/10;
 if(light?luminance<160:luminance>105)return fallback;
 return sample;
}
void paint(HWND w){
 PAINTSTRUCT ps;HDC screen=BeginPaint(w,&ps);
 RECT rc;GetClientRect(w,&rc);
 int width=rc.right,height=rc.bottom;
 HDC dc=CreateCompatibleDC(screen);
 HBITMAP bitmap=CreateCompatibleBitmap(screen,width,height);
 auto oldBmp=SelectObject(dc,bitmap);
 HBRUSH bg=CreateSolidBrush(clockBackground(w));
 FillRect(dc,&rc,bg);DeleteObject(bg);SetBkMode(dc,TRANSPARENT);
 int dpi=GetDpiForWindow(w);
 auto px=[dpi](int x){return MulDiv(x,dpi,96);};
 auto font=[](int size,const wchar_t* face){
  return CreateFontW(-size,0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,face);
 };
 auto t=timesNow[1];
 wchar_t date[32],time[16];
 swprintf_s(date,L"%d/%d/%d",t.wYear,t.wMonth,t.wDay);
 swprintf_s(time,L"%d:%02d",t.wHour,t.wMinute);
 int step=min(px(16),height/2);
 int center=height/2-px(1),top=center-(preferDates?step/2:0);
 SetTextColor(dc,light?RGB(26,26,26):RGB(248,248,248));
 HFONT digits=font(px(12),L"Segoe UI"),city=font(px(12),L"Microsoft YaHei UI");
 auto orig=SelectObject(dc,digits);
 auto line=[&](const wchar_t* text,int y,int right){
  RECT r={0,y-step/2,right,y+step/2};
  DrawTextW(dc,text,-1,&r,DT_RIGHT|DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|DT_NOCLIP);
 };
 SIZE sz{};GetTextExtentPoint32W(dc,time,lstrlenW(time),&sz);
 int edge=width-px(3);
 line(time,top,edge);
 if(preferDates)line(date,center+step/2,edge);
 SelectObject(dc,city);
 line(L"北京",top,edge-sz.cx-px(4));
 SelectObject(dc,orig);DeleteObject(city);DeleteObject(digits);
 BitBlt(screen,0,0,width,height,dc,0,0,SRCCOPY);
 SelectObject(dc,oldBmp);DeleteObject(bitmap);DeleteDC(dc);EndPaint(w,&ps);
}
LRESULT CALLBACK panelProc(HWND w,UINT m,WPARAM a,LPARAM b){
 if(m==WM_PAINT){paint(w);return 0;}
 if(m==WM_NCHITTEST)return HTCLIENT;
 if(m==WM_MOUSEACTIVATE)return MA_NOACTIVATE;
 if(m==WM_ERASEBKGND)return 1;
 if(m==WM_RBUTTONUP||m==WM_CONTEXTMENU){PostMessageW(mainWin,MENU,0,0);return 0;}
 if(m==WM_CLOSE){PostMessageW(mainWin,WM_CLOSE,0,0);return 0;}
 return DefWindowProcW(w,m,a,b);
}
// Choose the first free strip on the main taskbar.
bool clockBox(HWND bar,RECT& box,bool& noSpace){
 RECT br{};if(!GetWindowRect(bar,&br))return false;
 int dpi=GetDpiForWindow(bar);
 auto px=[dpi](int n){return MulDiv(n,dpi,96);};
 int width=px(70);
 LONG x=br.left+px(10);
 IUIAutomationElement* root=nullptr;
 if(FAILED(automation->ElementFromHandle(bar,&root))||!root)return false;
 IUIAutomationCondition* all=nullptr;
 automation->CreateTrueCondition(&all);
 IUIAutomationElementArray* list=nullptr;
 // Fetch geometry in one UI Automation request instead of two calls per item.
 IUIAutomationCacheRequest* cache=nullptr;
 if(all&&SUCCEEDED(automation->CreateCacheRequest(&cache))&&cache){
  cache->AddProperty(UIA_BoundingRectanglePropertyId);
  cache->AddProperty(UIA_IsOffscreenPropertyId);
  root->FindAllBuildCache(TreeScope_Descendants,all,cache,&list);
  cache->Release();
 }
 if(all)all->Release();
 root->Release();
 if(!list)return false;
 vector<RECT> occupied;
 int n=0;list->get_Length(&n);
 bool valid=n>0;
 for(int i=0;i<n;i++){
  IUIAutomationElement* e=nullptr;list->GetElement(i,&e);if(!e){valid=false;break;}
  RECT r{};BOOL hidden=FALSE;
  e->get_CachedIsOffscreen(&hidden);
  if(!hidden&&SUCCEEDED(e->get_CachedBoundingRectangle(&r))&&r.right>r.left&&r.right-r.left<(br.right-br.left)/2&&r.bottom>br.top&&r.top<br.bottom)
   occupied.push_back(r);
  e->Release();
 }
 list->Release();
 if(!valid)return false;
 sort(occupied.begin(),occupied.end(),[](RECT a,RECT b){return a.left<b.left;});
 for(auto r:occupied){
  if(r.left>=x+width+px(4))break;
  if(r.right>x)x=r.right+px(6);
 }
 if(x+width>br.right-px(20)){noSpace=true;return false;}
 box={x,br.top+px(3),x+width,br.bottom-px(3)};
 return box.bottom>box.top;
}
// Keep the last good panel during transient Explorer/UIA failures.
unsigned misses=0;
HWND trackedBar=nullptr;
HWINEVENTHOOK layoutHook=nullptr;
void CALLBACK layoutChange(HWINEVENTHOOK,DWORD event,HWND source,LONG object,LONG,DWORD,DWORD){
 if(source!=trackedBar||object!=OBJID_WINDOW)return;
 if(event!=EVENT_OBJECT_LOCATIONCHANGE&&event!=EVENT_OBJECT_DESTROY&&event!=EVENT_OBJECT_SHOW&&event!=EVENT_OBJECT_HIDE)return;
 SetTimer(mainWin,3,event==EVENT_OBJECT_DESTROY?500:250,nullptr);
}
void scan(bool simulateFailure=false){
 HWND bar=FindWindowW(L"Shell_TrayWnd",nullptr);
 if(!testing&&bar!=trackedBar){
  if(layoutHook)UnhookWinEvent(layoutHook);
  layoutHook=nullptr;trackedBar=bar;
  DWORD pid=0;
  if(bar&&GetWindowThreadProcessId(bar,&pid)&&pid)
   layoutHook=SetWinEventHook(EVENT_OBJECT_DESTROY,EVENT_OBJECT_LOCATIONCHANGE,nullptr,layoutChange,pid,0,WINEVENT_OUTOFCONTEXT);
 }
 RECT r{};bool noSpace=false;
 bool ok=bar&&!simulateFailure&&clockBox(bar,r,noSpace);
 HWND w=panels.empty()?nullptr:panels.front().win;
 if(!ok){
  ++misses;
  if(w&&(noSpace||bar!=panels.front().bar||misses>=4)){
   DestroyWindow(w);panels.clear();
  }
  SetTimer(mainWin,3,misses==1?750:misses<4?2000:10000,nullptr);
  return;
 }
 if(!w||!IsWindow(w)){
  w=CreateWindowExW(WS_EX_LAYERED|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_TOPMOST,L"PacificBeijingClock.Panel",L"北京时钟",WS_POPUP,0,0,1,1,nullptr,nullptr,nullptr,nullptr);
  if(!w){panels.clear();SetTimer(mainWin,3,2000,nullptr);return;}
  SetLayeredWindowAttributes(w,0,255,LWA_ALPHA);
 }
 panels.assign(1,Panel{bar,w,r});
 misses=0;
 SetTimer(mainWin,3,layoutHook?120000:30000,nullptr);
}
// Explorer can raise its topmost taskbar above our panel on click.
bool behindBar(HWND panel, HWND bar){
 int limit=512;
 for(HWND w=GetWindow(panel,GW_HWNDPREV);w&&limit-->0;w=GetWindow(w,GW_HWNDPREV))
  if(w==bar)return true;
 return false;
}
// A taskbar activation changes the topmost order, not the contents.
constexpr UINT SYNC_CLOCK=WM_APP+10;
bool syncPending=false;
void CALLBACK foregroundChange(HWINEVENTHOOK,DWORD event,HWND source,LONG object,LONG,DWORD,DWORD){
 if(event==EVENT_OBJECT_REORDER && source && source!=GetDesktopWindow() && object!=OBJID_WINDOW)return;
 if(!syncPending)syncPending=PostMessageW(mainWin,SYNC_CLOCK,0,0)!=FALSE;
}
bool covers(RECT a,RECT b){
 return a.left<=b.left&&a.right>=b.right&&a.top<=b.top&&a.bottom>=b.bottom;
}
bool fullscreen(HWND fg,HWND bar,RECT monitor){
 if(!fg||fg==bar||fg==mainWin||fg==GetShellWindow()||!IsWindowVisible(fg)||IsIconic(fg))return false;
 wchar_t name[128]{};GetClassNameW(fg,name,128);
 if(!wcscmp(name,L"WorkerW")||!wcscmp(name,L"Progman")||!wcscmp(name,L"Shell_SecondaryTrayWnd"))return false;
 DWORD cloaked=0;
 if(SUCCEEDED(DwmGetWindowAttribute(fg,DWMWA_CLOAKED,&cloaked,sizeof(cloaked)))&&cloaked)return false;
 RECT bounds{};
 if(FAILED(DwmGetWindowAttribute(fg,DWMWA_EXTENDED_FRAME_BOUNDS,&bounds,sizeof(bounds)))&&!GetWindowRect(fg,&bounds))return false;
 if(!covers(bounds,monitor))return false;
 // A maximized framed window can cover the screen when auto-hide is on.
 RECT client{};
 if(GetClientRect(fg,&client)){
  MapWindowPoints(fg,nullptr,reinterpret_cast<POINT*>(&client),2);
  return covers(client,monitor);
 }
 return true;
}
void position(){
 HWND fg=GetForegroundWindow();
 for(auto p:panels){
  RECT br{},r=p.box;GetWindowRect(p.bar,&br);
  MONITORINFO mi{};mi.cbSize=sizeof(mi);GetMonitorInfoW(MonitorFromWindow(p.bar,MONITOR_DEFAULTTONEAREST),&mi);
  auto m=mi.rcMonitor;
  bool full=fullscreen(fg,p.bar,m);
  POINT pt={(r.left+r.right)/2,(r.top+r.bottom)/2};
  if(paused||full||!IsWindowVisible(p.bar)||!PtInRect(&br,pt)||!PtInRect(&m,pt)){
   if(IsWindowVisible(p.win))ShowWindow(p.win,SW_HIDE);
   continue;
  }
  RECT old;GetWindowRect(p.win,&old);
  if(!IsWindowVisible(p.win)||!EqualRect(&old,&r)){
   SetWindowPos(p.win,HWND_TOPMOST,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_NOACTIVATE|SWP_SHOWWINDOW);
   InvalidateRect(p.win,nullptr,FALSE);UpdateWindow(p.win);
  }else if(behindBar(p.win,p.bar)){
   SetWindowPos(p.win,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOREDRAW|SWP_NOSENDCHANGING);
  }
 }
}
bool startup(){
 wchar_t buf[32768];DWORD len=sizeof(buf);
 return RegGetValueW(HKEY_CURRENT_USER,runKey,L"PacificBeijingClock",RRF_RT_REG_SZ,nullptr,buf,&len)==ERROR_SUCCESS&&command==buf;
}
bool menuOpen=false;
void menu(){
 if(menuOpen){EndMenu();return;}
 menuOpen=true;
 HMENU h=CreatePopupMenu();
 AppendMenuW(h,MF_STRING,1,paused?L"恢复显示":L"暂停显示");
 AppendMenuW(h,MF_STRING|(preferDates?MF_CHECKED:0),5,L"显示日期");
 AppendMenuW(h,MF_STRING,2,L"重新定位");
 AppendMenuW(h,MF_STRING|(startup()?MF_CHECKED:0),3,L"登录时启动");
 AppendMenuW(h,MF_SEPARATOR,0,nullptr);
 AppendMenuW(h,MF_STRING,6,L"关闭菜单    Esc");
 AppendMenuW(h,MF_STRING,4,L"退出北京时钟");
 POINT pt;GetCursorPos(&pt);
 SetWindowPos(mainWin,HWND_TOPMOST,pt.x,pt.y,1,1,SWP_SHOWWINDOW|SWP_NOACTIVATE);
 SetForegroundWindow(mainWin);
 int id=TrackPopupMenu(h,TPM_RETURNCMD|TPM_RIGHTBUTTON,pt.x,pt.y,0,mainWin,nullptr);
 DestroyMenu(h);menuOpen=false;ShowWindow(mainWin,SW_HIDE);PostMessageW(mainWin,WM_NULL,0,0);
 if(id==1){paused=!paused;position();}
 if(id==2){scan();position();}
 if(id==5){
  preferDates=!preferDates;update();
  if(!saveDates(preferDates))MessageBoxW(mainWin,L"本次已更改日期显示，但无法保存设置。",L"北京时钟",MB_ICONWARNING);
 }
 if(id==3){
  auto err=startup()?RegDeleteKeyValueW(HKEY_CURRENT_USER,runKey,L"PacificBeijingClock"):
   RegSetKeyValueW(HKEY_CURRENT_USER,runKey,L"PacificBeijingClock",REG_SZ,command.c_str(),DWORD((command.size()+1)*sizeof(wchar_t)));
  if(err)MessageBoxW(mainWin,L"无法更新登录启动设置。",L"北京时钟",MB_ICONWARNING);
 }
 if(id==4)PostMessageW(mainWin,WM_CLOSE,0,0);
}
LRESULT CALLBACK proc(HWND w,UINT m,WPARAM a,LPARAM b){
 if(m==WM_ACTIVATEAPP&&!a&&menuOpen)EndMenu();
 if(m==WM_CANCELMODE&&menuOpen)EndMenu();
 if(m==taskbarCreated&&taskbarCreated){trayReady=false;refreshTray();SetTimer(w,3,1500,nullptr);return 0;}
 if(m==MENU||(m==TRAY&&(b==WM_RBUTTONUP||b==WM_LBUTTONUP))){menu();return 0;}
 if(m==SYNC_CLOCK){
  syncPending=false;position();SetTimer(w,4,16,nullptr);return 0;
 }
 if(m==WM_TIMER){
  if(a==4)KillTimer(w,4);
  if(a==2)update();
  if(a==3)scan();
  if(a==5)refreshTray();
  position();return 0;
 }
 if(m==WM_DISPLAYCHANGE||m==WM_SETTINGCHANGE||m==WM_TIMECHANGE||m==WM_POWERBROADCAST){
  SetTimer(w,3,900,nullptr);SetTimer(w,2,500,nullptr);
 }
 if(m==WM_DESTROY){if(layoutHook){UnhookWinEvent(layoutHook);layoutHook=nullptr;}if(!testing)Shell_NotifyIconW(NIM_DELETE,&tray);for(auto p:panels)DestroyWindow(p.win);PostQuitMessage(0);return 0;}
 return DefWindowProcW(w,m,a,b);
}
HICON clockIcon(){
 // 32-bit ARGB icon, supersampled to keep clock edges smooth.
 DWORD pixels[32*32]{}; BYTE mask[128]{};
 for(int y=0;y<32;y++)for(int x=0;x<32;x++){
  int n=0,r=0,g=0,b=0;
  for(int i=0;i<4;i++)for(int j=0;j<4;j++){
   float u=x+(i+.5f)/4-16,v=y+(j+.5f)/4-16;
   if(u*u+v*v>240)continue;
   bool hand=(u*u<2.6f&&v>=-10&&v<=1)||(u>=-1&&u<=8&&abs(v-u*.55f)<1.8f);
   n++;r+=hand?255:14;g+=hand?255:119;b+=hand?255:206;
  }
  pixels[y*32+x]=(DWORD(n*255/16)<<24)|((r/16)<<16)|((g/16)<<8)|(b/16);
 }
 return CreateIcon(nullptr,32,32,1,32,mask,(BYTE*)pixels);
}
int WINAPI WinMain(HINSTANCE inst,HINSTANCE,LPSTR args,int){
 testing=string(args)=="--check";
 struct Guard{HANDLE handle=nullptr;~Guard(){if(handle)CloseHandle(handle);}} guard;
 if(!testing){
  guard.handle=CreateMutexW(nullptr,FALSE,L"Local\\PacificBeijingClock.Single.1");
  if(!guard.handle)return 10;
  if(GetLastError()==ERROR_ALREADY_EXISTS){
   HWND prev=nullptr;
   for(int i=0;i<60&&!prev;i++){prev=FindWindowW(cls,nullptr);if(!prev)Sleep(25);}
   if(prev){DWORD pid=0;GetWindowThreadProcessId(prev,&pid);AllowSetForegroundWindow(pid);PostMessageW(prev,MENU,0,0);}
   return 0;
  }
  preferDates=readDates();
 }
 SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
 if(!setupZones()||FAILED(CoInitializeEx(nullptr,COINIT_MULTITHREADED))||FAILED(CoCreateInstance(CLSID_CUIAutomation,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&automation)))){
  MessageBoxW(nullptr,L"无法读取时区或初始化 Windows 自动化接口。",L"北京时钟",MB_ICONERROR);return 1;
 }
 if(testing){
  if(!convertTime({2027,1,0,1,3,2,0,0})||timesNow[0].wDay!=31||timesNow[0].wHour!=19||timesNow[1].wHour!=11)return 5;
  if(!convertTime({2026,7,0,1,12,0,0,0})||timesNow[0].wHour!=5||timesNow[1].wHour!=20)return 6;
  puts("winter rollover and summer passed");
 }
 wchar_t path[32768];GetModuleFileNameW(nullptr,path,32768);command=L"\""+wstring(path)+L"\"";
 WNDCLASSW wc{};wc.hInstance=inst;wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.lpfnWndProc=panelProc;wc.lpszClassName=L"PacificBeijingClock.Panel";RegisterClassW(&wc);
 wc.lpfnWndProc=proc;wc.lpszClassName=testing?L"PacificBeijingClock.Test":cls;RegisterClassW(&wc);
 mainWin=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_LAYERED|WS_EX_TRANSPARENT,testing?L"PacificBeijingClock.Test":cls,L"北京时间",WS_POPUP,0,0,0,0,nullptr,nullptr,inst,nullptr);
 if(!mainWin)return 2;
 SetLayeredWindowAttributes(mainWin,0,0,LWA_ALPHA);
 taskbarCreated=RegisterWindowMessageW(L"TaskbarCreated");
 tray.cbSize=sizeof(tray);tray.hWnd=mainWin;tray.uID=1;tray.uFlags=NIF_ICON|NIF_MESSAGE|NIF_TIP;
 tray.uCallbackMessage=TRAY;HICON ownedIcon=clockIcon();tray.hIcon=ownedIcon;if(!tray.hIcon)tray.hIcon=LoadIconW(nullptr,IDI_INFORMATION);
 update();scan();position();
 int result=0;
 if(testing){
  if(!panels.empty()){
   auto w=panels[0].win;scan(true);
   if(panels.empty()||panels[0].win!=w||!IsWindow(w))return 11;
   scan();if(panels.empty()||panels[0].win!=w||misses)return 12;
   puts("temporary scan failure and recovery passed");
  }
  RECT screen={-1920,0,0,1080};
  if(!covers(screen,screen)||covers({-1920,0,0,1032},screen)||covers({0,0,1920,1080},screen))return 13;
  puts("monitor bounds passed");
  printf("panels=%zu\n",panels.size());result=4;
  for(auto p:panels)if(IsWindowVisible(p.win)){
   if(!SetWindowPos(p.win,p.bar,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE)||!behindBar(p.win,p.bar)){result=7;break;}
   puts("reproduced: panel behind taskbar");
   position();
   if(!IsWindowVisible(p.win)||behindBar(p.win,p.bar)){result=8;break;}
   POINT pt={(p.box.left+p.box.right)/2,(p.box.top+p.box.bottom)/2};
   if(GetAncestor(WindowFromPoint(pt),GA_ROOT)!=p.win){result=9;break;}
   result=0;puts("recovered above taskbar, clock receives pointer input");
  }
  DestroyWindow(mainWin);
 }else{
  if(panels.empty()){tray.uFlags|=NIF_INFO;wcscpy_s(tray.szInfo,L"未找到可用的任务栏空间，程序会自动重试。");Shell_NotifyIconW(NIM_MODIFY,&tray);tray.uFlags&=~NIF_INFO;}
  auto listen=[](DWORD e){return SetWinEventHook(e,e,nullptr,foregroundChange,0,0,WINEVENT_OUTOFCONTEXT|WINEVENT_SKIPOWNPROCESS);};
  auto fgHook=listen(EVENT_SYSTEM_FOREGROUND),orderHook=listen(EVENT_OBJECT_REORDER);
  SetTimer(mainWin,1,(fgHook&&orderHook)?2000:500,nullptr);
  MSG msg;while(GetMessageW(&msg,nullptr,0,0)>0){TranslateMessage(&msg);DispatchMessageW(&msg);}
  if(fgHook)UnhookWinEvent(fgHook);
  if(orderHook)UnhookWinEvent(orderHook);
 }
 if(ownedIcon)DestroyIcon(ownedIcon);
 automation->Release();CoUninitialize();return result;
}



