// MyAI Arena 6 - controls REAL Brave windows (a grid, up to 8 AIs) and sends one prompt to all.
// Uses only: Win32 window management + Windows UI Automation + keyboard/clipboard.
// No APIs, no keys, no embedded browsers, no CDP/remote debugging.


#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <richedit.h>
#include <dwmapi.h>
#include <shlobj.h>
#include <commdlg.h>
#include <uiautomation.h>
#include <string>
#include <vector>
#include <set>
#include <thread>
#include <atomic>
#include <algorithm>
#include "extract.h"
using std::wstring;

struct Provider { wstring name, url; std::vector<wstring> hosts, titleHints, inputHints, aliases; COLORREF brand=0, tint=0; bool on=true; };
static Provider P[MAXAI];     // the AIs shown, in column order (editable with "Manage AIs")
static int g_n=0;             // how many are in use
enum { ST_IDLE, ST_WORK, ST_OK, ST_WARN, ST_FAIL };
enum { ID_EDIT=101, ID_SEND, ID_CLEAR, ID_COPY, ID_OPEN, ID_SHORTCUT, ID_SHOW, ID_REFRESH, ID_STAT0=110, ID_COL0=130, ID_CCOPY0=140, ID_MSG=120, ID_PLUS=150, ID_ATTCLEAR=151, ID_TOG0=160, ID_MANAGE=170, IDM_PHOTO=201, IDM_VIDEO, IDM_FILE, IDM_REMOVE };
enum { WM_STATUS=WM_APP+1, WM_DONE, WM_MSG, WM_REPLY };
struct Status { int state; wstring text; };

static HWND g_main, g_edit, g_stat[MAXAI], g_col[MAXAI], g_ccopy[MAXAI], g_msg, g_btnSend, g_btnOpen, g_btnClear, g_btnCopy, g_btnShow, g_btnRefresh, g_btnShortcut;
struct Turn { wstring prompt, reply, att; };
static std::vector<Turn> g_hist[MAXAI];   // everything sent + received, per column (UI thread only)
static wstring g_stext[MAXAI];             // last status text per column (shown when a reply is missing)
struct Job { wstring msg[MAXAI]; bool sel[MAXAI]={}; std::vector<wstring> files; DWORD attachWaitMs=0; };   // what to send to whom (each AI can get different text)
static bool g_inJob[MAXAI];
static HWND g_tog[MAXAI], g_btnPlus, g_att, g_btnAttClear, g_btnManage;
static std::vector<wstring> g_files;            // attachments waiting for the next Send
static HBRUSH g_grey;
static HBRUSH g_brand[MAXAI], g_tint[MAXAI];
static int g_state[MAXAI];
static HWND g_assigned[MAXAI];
static std::atomic<bool> g_busy(false);
static HFONT g_font, g_fontBig;

template<class T> static void rel(T*& p){ if(p){ p->Release(); p=nullptr; } }
static wstring bs(BSTR b){ wstring s = b ? b : L""; if(b) SysFreeString(b); return s; }
static wstring lower(wstring s){ for(auto& c: s) c = (wchar_t)towlower(c); return s; }
static bool has(const wstring& h, const wstring& n){ return lower(h).find(lower(n)) != wstring::npos; }
static wstring squash(const wstring& s){ wstring o; for(wchar_t c: s) if(!iswspace(c) && c!=0xFFFC && c!=0x200B) o += (wchar_t)towlower(c); return o; }
static void post(int i,int st,const wstring& t){ PostMessageW(g_main, WM_STATUS, i, (LPARAM)new Status{st,t}); }
static void msg(const wstring& t){ PostMessageW(g_main, WM_MSG, 0, (LPARAM)new wstring(t)); }

// ---------- the list of AIs: presets, building, saving ----------
struct Preset { const wchar_t* name; const wchar_t* url; const wchar_t* aliases; const wchar_t* extraHosts; const wchar_t* hints; COLORREF brand; };
static const Preset PRESETS[]={
 {L"ChatGPT",          L"https://chatgpt.com",           L"chatgpt,gpt,openai", L"chat.openai.com", L"chatgpt,message,prompt",        RGB(16,163,127)},
 {L"Claude",           L"https://claude.ai",             L"claude",             L"",                L"claude,write,message,prompt",   RGB(217,119,87)},
 {L"Gemini",           L"https://gemini.google.com",     L"gemini",             L"",                L"gemini,prompt,ask",             RGB(66,133,244)},
 {L"Grok",             L"https://grok.com",              L"grok",               L"",                L"grok,ask,help,message",         RGB(38,38,38)},
 {L"DeepSeek",         L"https://chat.deepseek.com",     L"deepseek",           L"",                L"deepseek,message,ask",          RGB(77,107,254)},
 {L"Mistral Le Chat",  L"https://chat.mistral.ai",       L"mistral,lechat",     L"",                L"mistral,ask,message",           RGB(250,82,15)},
 {L"Perplexity",       L"https://www.perplexity.ai",     L"perplexity,pplx",    L"",                L"perplexity,ask,follow",         RGB(32,128,141)},
 {L"Microsoft Copilot",L"https://copilot.microsoft.com", L"copilot",            L"",                L"copilot,message,ask",           RGB(0,120,212)},
 {L"Qwen",             L"https://chat.qwen.ai",          L"qwen",               L"",                L"qwen,message,ask,help",         RGB(97,92,237)},
 {L"Kimi",             L"https://www.kimi.com",          L"kimi",               L"",                L"kimi,ask,message",              RGB(30,30,30)},
 {L"Meta AI",          L"https://www.meta.ai",           L"meta,metaai",        L"",                L"meta,ask,message",              RGB(0,100,224)},
 {L"Z.ai (GLM)",       L"https://chat.z.ai",             L"zai,glm",            L"",                L"z.ai,glm,message,ask",          RGB(60,60,60)},
};
static const int NPRESETS=(int)(sizeof(PRESETS)/sizeof(PRESETS[0]));
static const COLORREF PALETTE[8]={RGB(156,39,176),RGB(0,150,136),RGB(233,30,99),RGB(121,85,72),RGB(63,81,181),RGB(255,152,0),RGB(0,172,193),RGB(76,175,80)};

static std::vector<wstring> splitCsv(const wstring& s){ std::vector<wstring> v; wstring cur; for(wchar_t c: s){ if(c==L','){ if(!cur.empty()) v.push_back(cur); cur.clear(); } else cur+=c; } if(!cur.empty()) v.push_back(cur); return v; }
static wstring trimW(const wstring& s){ return xTrim(s); }
static wstring hostOf(wstring url){
  size_t k=url.find(L"://"); if(k!=wstring::npos) url=url.substr(k+3);
  size_t e=url.find_first_of(L"/?#"); if(e!=wstring::npos) url=url.substr(0,e);
  url=lower(url); if(url.compare(0,4,L"www.")==0) url=url.substr(4); return url;
}
static COLORREF tintOf(COLORREF c){ auto f=[](int v){ return 255-(255-v)*7/100; }; return RGB(f(GetRValue(c)),f(GetGValue(c)),f(GetBValue(c))); }
static wstring alnumLower(const wstring& s){ wstring o; for(wchar_t c: s) if(iswalnum(c)) o+=(wchar_t)towlower(c); return o; }
static Provider makeProvider(const wstring& nameIn,wstring url,const wstring& aliasCsv,const wstring& extraHostCsv,const wstring& hintCsv,COLORREF brand,bool on=true){
  Provider p; p.name=nameIn; url=trimW(url); if(url.find(L"://")==wstring::npos) url=L"https://"+url; p.url=url;
  p.hosts.push_back(hostOf(url)); for(auto& h: splitCsv(extraHostCsv)) p.hosts.push_back(lower(h));
  wstring first; { size_t k=nameIn.find(L' '); first=lower(k==wstring::npos?nameIn:nameIn.substr(0,k)); }
  p.titleHints.push_back(lower(nameIn)); if(first!=lower(nameIn) && first.size()>=4) p.titleHints.push_back(first);
  for(auto& a: splitCsv(aliasCsv)) p.aliases.push_back(lower(a)); if(p.aliases.empty()) p.aliases.push_back(alnumLower(nameIn).empty()?L"ai":alnumLower(nameIn));
  for(auto& h: splitCsv(hintCsv)) p.inputHints.push_back(lower(h));
  if(p.inputHints.empty()){ p.inputHints={first,L"message",L"ask",L"prompt",L"write",L"type"}; }
  p.brand=brand; p.tint=tintOf(brand); p.on=on; return p;
}
static Provider fromPreset(int k,bool on=true){ const Preset& r=PRESETS[k]; return makeProvider(r.name,r.url,r.aliases,r.extraHosts,r.hints,r.brand,on); }
static void ensureUniqueAliases(int idx){
  for(auto& a: P[idx].aliases){ int n=1; for(;;){ bool clash=false; for(int j=0;j<g_n;j++) if(j!=idx) for(auto& b: P[j].aliases) if(a==b) clash=true; if(!clash) break; a=a.substr(0,a.find_last_not_of(L"0123456789")+1)+std::to_wstring(++n); } }
}
static AliasList aliasList(){ AliasList al; for(int i=0;i<g_n;i++) al.push_back(P[i].aliases); return al; }
static wstring gridLabel(int i){
  int N=g_n, cols=N<=1?1:(N<=4?2:(N<=6?3:4)), rows=(N+cols-1)/cols, r=i/cols, c=i%cols;
  wstring rn= rows==1?L"": (r==0?L"top":(r==rows-1?L"bottom":L"middle"));
  wstring cn= cols==1?L"": (c==0?L"left":(c==cols-1?L"right":L"center"));
  return rn+((!rn.empty()&&!cn.empty())?L"-":L"")+cn;
}
static void rebuildBrushes(){
  for(int i=0;i<MAXAI;i++){ if(g_brand[i]){ DeleteObject(g_brand[i]); g_brand[i]=nullptr; } if(g_tint[i]){ DeleteObject(g_tint[i]); g_tint[i]=nullptr; } }
  for(int i=0;i<g_n;i++){ g_brand[i]=CreateSolidBrush(P[i].brand); g_tint[i]=CreateSolidBrush(P[i].tint); }
}
// --- saved file: %LOCALAPPDATA%\MyAI Arena\ais.txt  (one AI per line: name|url|aliases|extraHosts|hints|colour|on) ---
static wstring dataDir(bool create){ wchar_t b[MAX_PATH]; if(!GetEnvironmentVariableW(L"LOCALAPPDATA",b,MAX_PATH)) return L""; wstring d=wstring(b)+L"\\MyAI Arena"; if(create) CreateDirectoryW(d.c_str(),nullptr); return d; }
static wstring readUtf8File(const wstring& path){
  HANDLE f=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,0,OPEN_EXISTING,0,0); if(f==INVALID_HANDLE_VALUE) return L"";
  std::string buf(65536,'\0'); DWORD n=0; ReadFile(f,&buf[0],65535,&n,0); CloseHandle(f); buf.resize(n);
  if(buf.empty()) return L""; int wl=MultiByteToWideChar(CP_UTF8,0,buf.data(),(int)buf.size(),nullptr,0); wstring w(wl,0); MultiByteToWideChar(CP_UTF8,0,buf.data(),(int)buf.size(),&w[0],wl); return w;
}
static void resetDefaultList(){ g_n=0; for(int i=0;i<MAXAI;i++){ P[i]=Provider(); g_hist[i].clear(); g_stext[i].clear(); g_state[i]=0; g_assigned[i]=nullptr; g_inJob[i]=false; } for(int k=0;k<4;k++) P[g_n++]=fromPreset(k); }
static void loadProviders(){
  g_n=0; wstring dir=dataDir(false);
  if(!dir.empty()){
    wstring all=readUtf8File(dir+L"\\ais.txt"); size_t s=0;
    while(s<all.size() && g_n<MAXAI){
      size_t e=all.find(L'\n',s); if(e==wstring::npos) e=all.size(); wstring ln=all.substr(s,e-s); s=e+1;
      while(!ln.empty() && (ln.back()==L'\r')) ln.pop_back(); if(ln.empty()||ln[0]==L'#') continue;
      std::vector<wstring> f; { wstring cur; for(wchar_t c: ln){ if(c==L'|'){ f.push_back(cur); cur.clear(); } else cur+=c; } f.push_back(cur); }
      if(f.size()<7 || f[0].empty() || f[1].empty()) continue;
      COLORREF col=(COLORREF)wcstoul(f[5].c_str(),nullptr,16); col=RGB(GetBValue(col),GetGValue(col),GetRValue(col));   // stored as RRGGBB
      P[g_n]=makeProvider(f[0],f[1],f[2],f[3],f[4],col,f[6]!=L"0"); ensureUniqueAliases(g_n); g_n++;
    }
  }
  if(g_n==0){ resetDefaultList();
    // first run of this version: carry over the ON/OFF switches saved by version 5
    wstring old=dir.empty()?L"":readUtf8File(dir+L"\\settings.txt");
    if(old.compare(0,3,L"on=")==0){ int k=0; for(size_t i=3;i<old.size()&&k<4;i++){ if(old[i]==L'0'||old[i]==L'1') P[k++].on=(old[i]==L'1'); } }
  }
}
static void saveProviders(){
  wstring dir=dataDir(true); if(dir.empty()) return;
  wstring out=L"# MyAI Arena - your AIs. Edit with the Manage AIs button.\r\n";
  for(int i=0;i<g_n;i++){
    wstring nm=P[i].name; for(auto& c: nm) if(c==L'|') c=L'/';
    auto join=[](const std::vector<wstring>& v,size_t from){ wstring o; for(size_t k=from;k<v.size();k++){ if(!o.empty()) o+=L","; o+=v[k]; } return o; };
    wchar_t hex[16]; swprintf(hex,16,L"%02X%02X%02X",GetRValue(P[i].brand),GetGValue(P[i].brand),GetBValue(P[i].brand));
    out+=nm+L"|"+P[i].url+L"|"+join(P[i].aliases,0)+L"|"+join(P[i].hosts,1)+L"|"+join(P[i].inputHints,0)+L"|"+hex+L"|"+(P[i].on?L"1":L"0")+L"\r\n";
  }
  int bl=WideCharToMultiByte(CP_UTF8,0,out.c_str(),(int)out.size(),nullptr,0,nullptr,nullptr); std::string u(bl,'\0'); WideCharToMultiByte(CP_UTF8,0,out.c_str(),(int)out.size(),&u[0],bl,nullptr,nullptr);
  HANDLE f=CreateFileW((dir+L"\\ais.txt").c_str(),GENERIC_WRITE,0,0,CREATE_ALWAYS,0,0); if(f==INVALID_HANDLE_VALUE) return; DWORD n; WriteFile(f,u.data(),(DWORD)u.size(),&n,0); CloseHandle(f);
}
static void swapSlots(int a,int b){ std::swap(P[a],P[b]); std::swap(g_hist[a],g_hist[b]); std::swap(g_stext[a],g_stext[b]); std::swap(g_state[a],g_state[b]); std::swap(g_assigned[a],g_assigned[b]); }
static void removeSlot(int idx){
  for(int k=idx;k<g_n-1;k++) swapSlots(k,k+1);
  int z=g_n-1; P[z]=Provider(); g_hist[z].clear(); g_stext[z].clear(); g_state[z]=0; g_assigned[z]=nullptr; g_inJob[z]=false; g_n--;
}
static bool addSlot(const Provider& p){ if(g_n>=MAXAI) return false; int z=g_n; P[z]=p; g_hist[z].clear(); g_stext[z].clear(); g_state[z]=0; g_assigned[z]=nullptr; g_inJob[z]=false; g_n++; ensureUniqueAliases(z); return true; }

// ---------- clipboard / input ----------
static bool setClipboard(const wstring& s){
  for(int t=0;t<10;t++){
    if(OpenClipboard(g_main)){
      EmptyClipboard();
      HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, (s.size()+1)*sizeof(wchar_t));
      if(g){ memcpy(GlobalLock(g), s.c_str(), (s.size()+1)*sizeof(wchar_t)); GlobalUnlock(g); SetClipboardData(CF_UNICODETEXT,g); }
      CloseClipboard(); return g!=nullptr;
    }
    Sleep(50);
  }
  return false;
}
// Put files on the clipboard exactly like Explorer's "Copy" does; Ctrl+V in a chat box then attaches them.
static bool setClipboardFiles(const std::vector<wstring>& files){
  size_t chars=1; for(auto& f: files) chars+=f.size()+1;
  HGLOBAL g=GlobalAlloc(GMEM_MOVEABLE|GMEM_ZEROINIT,sizeof(DROPFILES)+chars*sizeof(wchar_t)); if(!g) return false;
  DROPFILES* d=(DROPFILES*)GlobalLock(g); d->pFiles=sizeof(DROPFILES); d->fWide=TRUE;
  wchar_t* p=(wchar_t*)((BYTE*)d+sizeof(DROPFILES)); for(auto& f: files){ memcpy(p,f.c_str(),(f.size()+1)*sizeof(wchar_t)); p+=f.size()+1; } *p=0;
  GlobalUnlock(g);
  for(int t=0;t<10;t++){
    if(OpenClipboard(g_main)){ EmptyClipboard(); bool ok=SetClipboardData(CF_HDROP,g)!=nullptr; CloseClipboard(); if(!ok) GlobalFree(g); return ok; }
    Sleep(50);
  }
  GlobalFree(g); return false;
}
static void key(WORD vk,bool up){ INPUT in={}; in.type=INPUT_KEYBOARD; in.ki.wVk=vk; in.ki.dwFlags=up?KEYEVENTF_KEYUP:0; SendInput(1,&in,sizeof in); }
static void ctrlV(){ key(VK_CONTROL,0); key('V',0); key('V',1); key(VK_CONTROL,1); }
static void enterKey(){ key(VK_RETURN,0); key(VK_RETURN,1); }
static void forceForeground(HWND h){
  if(IsIconic(h)) ShowWindow(h,SW_RESTORE);
  DWORD me=GetCurrentThreadId(), ft=GetWindowThreadProcessId(GetForegroundWindow(),nullptr);
  if(ft && ft!=me) AttachThreadInput(me,ft,TRUE);
  BringWindowToTop(h); SetForegroundWindow(h);
  if(ft && ft!=me) AttachThreadInput(me,ft,FALSE);
}

// "Background" mode: while we type into a browser it is made fully see-through and click-through, so it never flashes at you.
static void stealthOn(HWND h){
  LONG ex=GetWindowLongW(h,GWL_EXSTYLE);
  SetWindowLongW(h,GWL_EXSTYLE,ex|WS_EX_LAYERED|WS_EX_TRANSPARENT);
  SetLayeredWindowAttributes(h,0,0,LWA_ALPHA);
}
static void stealthOff(HWND h){
  LONG ex=GetWindowLongW(h,GWL_EXSTYLE);
  if(!(ex&WS_EX_LAYERED)) return;
  SetLayeredWindowAttributes(h,0,255,LWA_ALPHA);
  SetWindowLongW(h,GWL_EXSTYLE,ex&~(WS_EX_LAYERED|WS_EX_TRANSPARENT));
  RedrawWindow(h,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN|RDW_FRAME);
}

// ---------- Brave windows ----------
static wstring exeDir(){ wchar_t b[MAX_PATH]; GetModuleFileNameW(nullptr,b,MAX_PATH); wstring s=b; return s.substr(0,s.find_last_of(L'\\')); }
static bool exists(const wstring& p){ return GetFileAttributesW(p.c_str())!=INVALID_FILE_ATTRIBUTES; }
static wstring braveExe(){
  HKEY roots[2]={HKEY_LOCAL_MACHINE,HKEY_CURRENT_USER};
  for(HKEY r: roots){
    wchar_t buf[MAX_PATH]; DWORD n=sizeof buf;
    if(RegGetValueW(r,L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\App Paths\\brave.exe",nullptr,RRF_RT_REG_SZ,nullptr,buf,&n)==ERROR_SUCCESS && exists(buf)) return buf;
  }
  const wchar_t* envs[3]={L"ProgramFiles",L"ProgramFiles(x86)",L"LOCALAPPDATA"};
  for(auto e: envs){
    wchar_t v[MAX_PATH]; if(!GetEnvironmentVariableW(e,v,MAX_PATH)) continue;
    wstring p = wstring(v)+L"\\BraveSoftware\\Brave-Browser\\Application\\brave.exe";
    if(exists(p)) return p;
  }
  return L"";
}
static bool isBrave(HWND h){
  wchar_t cls[64]; GetClassNameW(h,cls,64);
  if(wcscmp(cls,L"Chrome_WidgetWin_1")!=0) return false;
  if(!IsWindowVisible(h) || GetWindow(h,GW_OWNER)) return false;
  if(!(GetWindowLongW(h,GWL_STYLE)&WS_CAPTION)) return false;
  RECT r; GetWindowRect(h,&r); if(r.right-r.left<300) return false;
  DWORD pid; GetWindowThreadProcessId(h,&pid);
  HANDLE ph=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid); if(!ph) return false;
  wchar_t path[MAX_PATH]; DWORD n=MAX_PATH; bool ok = QueryFullProcessImageNameW(ph,0,path,&n) && has(path,L"brave.exe");
  CloseHandle(ph); return ok;
}
static std::vector<HWND> braveWindows(){
  std::vector<HWND> v;
  EnumWindows([](HWND h,LPARAM l)->BOOL{ if(isBrave(h)) ((std::vector<HWND>*)l)->push_back(h); return TRUE; },(LPARAM)&v);
  return v;
}
static wstring braveAddress(IUIAutomation* uia,HWND h){
  IUIAutomationElement* root=nullptr; if(FAILED(uia->ElementFromHandle(h,&root))||!root) return L"";
  VARIANT v; VariantInit(&v); v.vt=VT_BSTR; v.bstrVal=SysAllocString(L"Address and search bar");
  IUIAutomationCondition* c=nullptr; uia->CreatePropertyCondition(UIA_NamePropertyId,v,&c); VariantClear(&v);
  wstring out; IUIAutomationElement* bar=nullptr;
  if(c) root->FindFirst(TreeScope_Descendants,c,&bar);
  if(bar){
    IUnknown* u=nullptr;
    if(SUCCEEDED(bar->GetCurrentPattern(UIA_ValuePatternId,&u))&&u){
      IUIAutomationValuePattern* vp=nullptr;
      if(SUCCEEDED(u->QueryInterface(__uuidof(IUIAutomationValuePattern),(void**)&vp))&&vp){ BSTR b=nullptr; if(SUCCEEDED(vp->get_CurrentValue(&b))) out=bs(b); vp->Release(); }
      u->Release();
    }
  }
  rel(bar); rel(c); rel(root); return out;
}
// returns provider index, -1 = can't tell, -2 = readable but not an AI provider
static int classify(IUIAutomation* uia,HWND h){
  wstring url; for(int t=0;t<3 && url.empty();t++){ url=braveAddress(uia,h); if(url.empty()) Sleep(350); }
  if(!url.empty()){
    for(int i=0;i<g_n;i++) for(auto& host: P[i].hosts) if(has(url,host)) return i;
    return -2;
  }
  wchar_t t[512]; GetWindowTextW(h,t,512);
  for(int i=0;i<g_n;i++) for(auto& th: P[i].titleHints) if(has(t,th)) return i;
  return -1;
}
static HWND findWindow(IUIAutomation* uia,int idx){
  HWND a=g_assigned[idx];
  if(a && IsWindow(a)){ int c=classify(uia,a); if(c==idx||c==-1) return a; }
  for(HWND h: braveWindows()){
    bool taken=false; for(int j=0;j<g_n;j++) if(j!=idx && g_assigned[j]==h) taken=true;
    if(taken) continue;
    if(classify(uia,h)==idx){ g_assigned[idx]=h; return h; }
  }
  return nullptr;
}
static void arrange(int idx,HWND h){
  if(IsIconic(h)||IsZoomed(h)) ShowWindow(h,SW_RESTORE);
  RECT wa; MONITORINFO mi={sizeof mi}; GetMonitorInfoW(MonitorFromWindow(g_main,MONITOR_DEFAULTTOPRIMARY),&mi); wa=mi.rcWork;
  int N=std::max(1,g_n), cols=N<=1?1:(N<=4?2:(N<=6?3:4)), rows=(N+cols-1)/cols;
  int cw=(wa.right-wa.left)/cols, ch=(wa.bottom-wa.top)/rows;
  int x=wa.left+(idx%cols)*cw, y=wa.top+(idx/cols)*ch;
  for(int pass=0;pass<2;pass++){
    RECT wr,fr; GetWindowRect(h,&wr); DwmGetWindowAttribute(h,DWMWA_EXTENDED_FRAME_BOUNDS,&fr,sizeof fr);
    int l=fr.left-wr.left, t=fr.top-wr.top, r=wr.right-fr.right, b=wr.bottom-fr.bottom;
    SetWindowPos(h,HWND_NOTOPMOST,x-l,y-t,cw+l+r,ch+t+b,SWP_NOACTIVATE|SWP_SHOWWINDOW);
  }
}
static HWND launchNew(int idx){
  wstring exe=braveExe(); if(exe.empty()) return nullptr;
  wstring cmd=L"\""+exe+L"\" --new-window "+P[idx].url;
  wstring pf=exeDir()+L"\\profile.txt";           // optional: a file containing a profile folder name, e.g. Profile 1
  if(exists(pf)){ HANDLE f=CreateFileW(pf.c_str(),GENERIC_READ,FILE_SHARE_READ,0,OPEN_EXISTING,0,0);
    if(f!=INVALID_HANDLE_VALUE){ char b[200]={}; DWORD n=0; ReadFile(f,b,199,&n,0); CloseHandle(f);
      std::string s(b); while(!s.empty()&&(s.back()=='\r'||s.back()=='\n'||s.back()==' ')) s.pop_back();
      if(!s.empty()) cmd += L" --profile-directory=\""+wstring(s.begin(),s.end())+L"\""; } }
  std::vector<HWND> before=braveWindows(); std::set<HWND> old(before.begin(),before.end());
  STARTUPINFOW si={sizeof si}; PROCESS_INFORMATION pi={};
  std::vector<wchar_t> cb(cmd.begin(),cmd.end()); cb.push_back(0);
  if(!CreateProcessW(nullptr,cb.data(),nullptr,nullptr,FALSE,0,nullptr,nullptr,&si,&pi)) return nullptr;
  CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
  for(int t=0;t<80;t++){
    Sleep(250);
    for(HWND h: braveWindows()){
      bool taken=false; for(int j=0;j<g_n;j++) if(g_assigned[j]==h) taken=true;
      if(!old.count(h) && !taken) return h;
    }
  }
  return nullptr;
}

// ---------- chat-box handling ----------
static IUIAutomationElement* findInput(IUIAutomation* uia,HWND h,int idx,int attempts){
  for(int a=0;a<attempts;a++){
    IUIAutomationElement* root=nullptr; if(FAILED(uia->ElementFromHandle(h,&root))||!root) return nullptr;
    VARIANT v; VariantInit(&v); v.vt=VT_I4; v.lVal=UIA_EditControlTypeId;
    IUIAutomationCondition* c=nullptr; uia->CreatePropertyCondition(UIA_ControlTypePropertyId,v,&c);
    IUIAutomationElementArray* arr=nullptr; if(c) root->FindAll(TreeScope_Descendants,c,&arr);
    IUIAutomationElement* best=nullptr; long bestScore=-1;
    int n=0; if(arr) arr->get_Length(&n);
    for(int k=0;k<n;k++){
      IUIAutomationElement* e=nullptr; arr->GetElement(k,&e); if(!e) continue;
      wstring name=bs(([&]{BSTR b=nullptr; e->get_CurrentName(&b); return b;})());
      RECT r={}; e->get_CurrentBoundingRectangle(&r);
      BOOL off=FALSE; e->get_CurrentIsOffscreen(&off);
      bool ok = !off && (r.right-r.left)>150 && (r.bottom-r.top)>10 && !has(name,L"address and search");
      if(ok){
        long score=r.bottom/10; for(auto& hint: P[idx].inputHints) if(has(name,hint)){ score+=100000; break; }
        if(score>bestScore){ rel(best); best=e; best->AddRef(); bestScore=score; }
      }
      e->Release();
    }
    rel(arr); rel(c); rel(root);
    if(best) return best;
    Sleep(600);   // Chromium builds its accessibility tree on first UIA contact
  }
  return nullptr;
}
// true if the text could be read AND is non-empty
static bool readText(IUIAutomationElement* el,wstring& out){
  out.clear(); IUnknown* u=nullptr;
  if(SUCCEEDED(el->GetCurrentPattern(UIA_ValuePatternId,&u))&&u){
    IUIAutomationValuePattern* vp=nullptr;
    if(SUCCEEDED(u->QueryInterface(__uuidof(IUIAutomationValuePattern),(void**)&vp))&&vp){ BSTR b=nullptr; if(SUCCEEDED(vp->get_CurrentValue(&b))) out=bs(b); vp->Release(); }
    u->Release();
  }
  if(out.empty()){
    u=nullptr;
    if(SUCCEEDED(el->GetCurrentPattern(UIA_TextPatternId,&u))&&u){
      IUIAutomationTextPattern* tp=nullptr;
      if(SUCCEEDED(u->QueryInterface(__uuidof(IUIAutomationTextPattern),(void**)&tp))&&tp){
        IUIAutomationTextRange* rg=nullptr;
        if(SUCCEEDED(tp->get_DocumentRange(&rg))&&rg){ BSTR b=nullptr; if(SUCCEEDED(rg->GetText(4000,&b))) out=bs(b); rg->Release(); }
        tp->Release();
      }
      u->Release();
    }
  }
  return !squash(out).empty();
}

static IUIAutomation* newUIA(){
  IUIAutomation* u=nullptr;
  CoCreateInstance(CLSID_CUIAutomation,nullptr,CLSCTX_INPROC_SERVER,IID_IUIAutomation,(void**)&u); return u;
}


// ---------- reading replies from the real browser windows (visible accessibility only) ----------
static wstring pageText(IUIAutomation* uia,HWND h,std::vector<wstring>* ui=nullptr,std::vector<wstring>* composer=nullptr){
  IUIAutomationElement* root=nullptr; if(FAILED(uia->ElementFromHandle(h,&root))||!root) return L"";
  VARIANT v; VariantInit(&v); v.vt=VT_I4; v.lVal=UIA_DocumentControlTypeId;
  IUIAutomationCondition* c=nullptr; uia->CreatePropertyCondition(UIA_ControlTypePropertyId,v,&c);
  IUIAutomationElement* doc=nullptr; if(c) root->FindFirst(TreeScope_Descendants,c,&doc);
  wstring out;
  if(doc){
    IUnknown* u=nullptr;
    if(SUCCEEDED(doc->GetCurrentPattern(UIA_TextPatternId,&u))&&u){
      IUIAutomationTextPattern* tp=nullptr;
      if(SUCCEEDED(u->QueryInterface(__uuidof(IUIAutomationTextPattern),(void**)&tp))&&tp){
        IUIAutomationTextRange* rg=nullptr;
        if(SUCCEEDED(tp->get_DocumentRange(&rg))&&rg){ BSTR b=nullptr; if(SUCCEEDED(rg->GetText(300000,&b))) out=bs(b); rg->Release(); }
        tp->Release();
      }
      u->Release();
    }
    if(out.size()<40){   // fallback: stitch the page's text fragments together in reading order
      out.clear();
      VARIANT v2; VariantInit(&v2); v2.vt=VT_I4; v2.lVal=UIA_TextControlTypeId;
      IUIAutomationCondition* c2=nullptr; uia->CreatePropertyCondition(UIA_ControlTypePropertyId,v2,&c2);
      IUIAutomationCacheRequest* cr=nullptr; uia->CreateCacheRequest(&cr);
      if(cr){ cr->AddProperty(UIA_NamePropertyId); cr->AddProperty(UIA_BoundingRectanglePropertyId); }
      IUIAutomationElementArray* arr=nullptr;
      if(c2&&cr) doc->FindAllBuildCache(TreeScope_Descendants,c2,cr,&arr);
      int n=0; if(arr) arr->get_Length(&n);
      RECT prev={}; bool have=false;
      for(int k=0;k<n;k++){
        IUIAutomationElement* e=nullptr; arr->GetElement(k,&e); if(!e) continue;
        BSTR b=nullptr; e->get_CachedName(&b); wstring name=bs(b); RECT r={}; e->get_CachedBoundingRectangle(&r); e->Release();
        if(name.empty()) continue;
        if(have && abs(r.top-prev.top)<8 && r.left>=prev.left){ if(!out.empty() && out.back()!=L' ' && name[0]!=L' ' && !wcschr(L".,;:!?)",name[0])) out+=L' '; }
        else out+=L'\n';
        out+=name; prev=r; have=true;
      }
      rel(arr); rel(cr); rel(c2);
    }
  }
  if(doc && ui){   // names of buttons / menu items / edit boxes = interface text, never part of the reply
    static const long types[4]={UIA_ButtonControlTypeId,UIA_MenuItemControlTypeId,UIA_EditControlTypeId,UIA_CheckBoxControlTypeId};
    IUIAutomationCacheRequest* cr=nullptr; uia->CreateCacheRequest(&cr); if(cr) cr->AddProperty(UIA_NamePropertyId);
    for(long t: types){
      VARIANT v3; VariantInit(&v3); v3.vt=VT_I4; v3.lVal=t;
      IUIAutomationCondition* c3=nullptr; uia->CreatePropertyCondition(UIA_ControlTypePropertyId,v3,&c3);
      IUIAutomationElementArray* arr=nullptr; if(c3&&cr) doc->FindAllBuildCache(TreeScope_Descendants,c3,cr,&arr);
      int n=0; if(arr) arr->get_Length(&n);
      for(int k=0;k<n;k++){ IUIAutomationElement* e=nullptr; arr->GetElement(k,&e); if(!e) continue; BSTR b=nullptr; e->get_CachedName(&b); wstring nm=bs(b); e->Release(); if(!nm.empty()){ ui->push_back(nm); if(t==UIA_EditControlTypeId && composer) composer->push_back(nm); } }
      rel(arr); rel(c3);
    }
    rel(cr);
  }
  rel(doc); rel(c); rel(root); return out;
}
struct Reply { int idx; wstring text; };
static void postReply(int i,const wstring& t){ PostMessageW(g_main,WM_REPLY,i,(LPARAM)new wstring(t)); }

// Poll the replies until they stop changing (or timeout). active[i] = provider got the prompt.
static void pollReplies(IUIAutomation* uia,const wstring* prompt,const bool* active,int maxSeconds){
  wstring last[MAXAI]; int stable[MAXAI]={}; bool done[MAXAI]={}; int emptyPolls[MAXAI]={};
  for(int i=0;i<g_n;i++) if(!active[i]) done[i]=true;
  DWORD t0=GetTickCount();
  while((GetTickCount()-t0)/1000 < (DWORD)maxSeconds){
    bool all=true;
    for(int i=0;i<g_n;i++){
      if(!active[i]) continue;
      HWND h=g_assigned[i]; if(!h||!IsWindow(h)){ done[i]=true; post(i,ST_FAIL,L"Browser window was closed"); continue; }
      std::vector<wstring> uin, cmp; wstring raw=pageText(uia,h,&uin,&cmp);
      wstring txt=extractReply(raw,prompt[i],uin,cmp);
      if(!txt.empty() && txt!=last[i]){ last[i]=txt; stable[i]=0; emptyPolls[i]=0; done[i]=false; postReply(i,txt); post(i,ST_WORK,L"Writing reply..."); }
      else if(!txt.empty()){ if(++stable[i]>=3 && !done[i]){ done[i]=true; post(i,ST_OK,L"Reply complete"); } }
      else { emptyPolls[i]++; if(emptyPolls[i]==20) post(i,ST_WARN,L"Can't read the reply yet - see the browser window or click Refresh replies"); }
      if(!done[i]) all=false;
    }
    if(all) break;
    Sleep(1200);
  }
  for(int i=0;i<g_n;i++) if(active[i] && !done[i]) post(i,ST_WARN,L"Still working / timed out - click Refresh replies later");
}
static void refreshWorker(Job job){
  CoInitializeEx(nullptr,COINIT_MULTITHREADED);
  IUIAutomation* uia=newUIA();
  if(uia){
    for(int i=0;i<g_n;i++){
      if(!job.sel[i]) continue;
      HWND h=g_assigned[i]; if(!h||!IsWindow(h)) h=findWindow(uia,i);
      if(!h){ post(i,ST_FAIL,L"No Brave window found"); continue; }
      std::vector<wstring> uin, cmp; wstring raw=pageText(uia,h,&uin,&cmp);
      wstring txt=extractReply(raw,job.msg[i],uin,cmp);
      if(txt.empty()) post(i,ST_WARN,L"No reply found on the page for this prompt");
      else { postReply(i,txt); post(i,ST_OK,L"Reply refreshed"); }
    }
    rel(uia);
  }
  msg(L"Replies refreshed."); PostMessageW(g_main,WM_DONE,0,0); CoUninitialize();
}

static void sendWorker(Job job){
  CoInitializeEx(nullptr,COINIT_MULTITHREADED);
  IUIAutomation* uia=newUIA();
  if(!uia){ for(int i=0;i<g_n;i++) post(i,ST_FAIL,L"UI Automation unavailable"); PostMessageW(g_main,WM_DONE,0,0); return; }
  int ok=0, warn=0, fail=0; bool active[MAXAI]={}; std::vector<HWND> stealthed;
  for(int i=0;i<g_n;i++){
    if(!job.sel[i]) continue;                       // not mentioned this time: leave that AI alone
    const wstring& prompt=job.msg[i]; wstring prefix=squash(prompt).substr(0,20);
    post(i,ST_WORK,L"Finding window...");
    HWND h=findWindow(uia,i);
    if(!h){ post(i,ST_FAIL,L"No Brave window on this site - click Open / Arrange"); fail++; continue; }
    stealthOn(h); stealthed.push_back(h);
    forceForeground(h); Sleep(300);
    post(i,ST_WORK,L"Finding chat box...");
    IUIAutomationElement* in=findInput(uia,h,i,4);
    if(!in){ post(i,ST_FAIL,L"Chat box not found (signed out / page not ready?)"); fail++; continue; }
    post(i,ST_WORK,L"Pasting prompt...");
    in->SetFocus(); Sleep(250);
    bool attached=false;
    if(!job.files.empty()){
      post(i,ST_WORK,L"Attaching files...");
      if(!setClipboardFiles(job.files)){ post(i,ST_FAIL,L"Could not put the files on the clipboard - nothing sent"); fail++; in->Release(); continue; }
      Sleep(150); ctrlV(); Sleep(job.attachWaitMs); attached=true;
      in->Release(); in=findInput(uia,h,i,3);                 // the page re-draws its chat box when a file lands
      if(!in){ post(i,ST_FAIL,L"Chat box not found after attaching - nothing sent"); fail++; continue; }
      in->SetFocus(); Sleep(250);
      post(i,ST_WORK,L"Pasting prompt...");
    }
    setClipboard(prompt); Sleep(80);
    ctrlV(); Sleep(900);
    wstring t; bool pastedVerified=false;
    if(readText(in,t)){
      if(squash(t).find(prefix)!=wstring::npos) pastedVerified=true;
      else { post(i,ST_FAIL,L"Paste did not land in the chat box - not submitted"); fail++; in->Release(); continue; }
    }
    post(i,ST_WORK,L"Submitting...");
    enterKey(); Sleep(1800);
    in->Release();
    IUIAutomationElement* in2=findInput(uia,h,i,1);
    bool still=false, readable=false;
    if(in2){ readable=true; still=readText(in2,t) && squash(t).find(prefix)!=wstring::npos; rel(in2); }
    if(readable && still){ post(i,ST_WARN,attached?L"Prompt is in the box but was NOT submitted (file may still be uploading) - use Show browsers, press Enter there":L"Prompt is in the box but was NOT submitted - use Show browsers, press Enter there"); warn++; }
    else if(pastedVerified && readable){ post(i,ST_WORK,attached?L"Accepted (box cleared); files pasted, upload not verified - waiting for reply...":L"Accepted (box cleared) - waiting for reply..."); active[i]=true; ok++; }
    else { post(i,ST_WORK,attached?L"Enter sent, not verified; files pasted - waiting for reply...":L"Enter sent, not verified - waiting for reply..."); active[i]=true; warn++; }
  }
  forceForeground(g_main);
  for(HWND sh: stealthed) if(IsWindow(sh)) stealthOff(sh);   // arena is on top again, so nothing flashes
  wchar_t m[200]; swprintf(m,200,L"Sent: %d accepted, %d unverified, %d failed. Reading replies...",ok,warn,fail);
  msg(m);
  if(ok+warn>0) pollReplies(uia,job.msg,active,240);
  rel(uia);
  msg(L"Finished. Click Refresh replies any time to re-read; Show browsers to use the real sites.");
  PostMessageW(g_main,WM_DONE,0,0); CoUninitialize();
}
static void openWorker(bool onlyShow){
  CoInitializeEx(nullptr,COINIT_MULTITHREADED);
  IUIAutomation* uia=newUIA();
  if(!uia){ msg(L"UI Automation unavailable"); PostMessageW(g_main,WM_DONE,0,0); return; }
  if(braveExe().empty()) { msg(L"Brave was not found on this PC."); PostMessageW(g_main,WM_DONE,0,0); return; }
  int ready=0;
  for(int i=0;i<g_n;i++){
    post(i,ST_WORK,L"Looking for window...");
    HWND h=findWindow(uia,i);
    if(!h && !onlyShow && !P[i].on){ post(i,ST_IDLE,L"OFF - window not opened"); continue; }
    if(!h && !onlyShow){ post(i,ST_WORK,L"Opening in Brave..."); h=launchNew(i); if(h) g_assigned[i]=h; }
    if(!h){ post(i,ST_FAIL,onlyShow?L"No Brave window found - click Open / Arrange":L"Could not open a window"); continue; }
    if(onlyShow){ stealthOff(h); if(IsIconic(h)) ShowWindow(h,SW_RESTORE); SetWindowPos(h,HWND_TOP,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE); ready++; post(i,ST_IDLE,L"Browser window shown"); continue; }
    arrange(i,h); ready++;
    wstring s=L"Window ready ("; s+=gridLabel(i); s+=L")"; post(i,ST_IDLE,s);
  }
  wchar_t m[240]; swprintf(m,240,onlyShow?L"%d of %d browser windows brought forward. Click MyAI Arena in the taskbar to come back.":L"%d of %d windows arranged in a grid behind this window. Use Show browsers to log in or chat directly.",ready,g_n); msg(m);
  if(!onlyShow) forceForeground(g_main);
  rel(uia); PostMessageW(g_main,WM_DONE,0,0); CoUninitialize();
}

// ---------- UI ----------
static void makeShortcut(){
  wchar_t desk[MAX_PATH]; SHGetFolderPathW(nullptr,CSIDL_DESKTOPDIRECTORY,nullptr,0,desk);
  wchar_t exe[MAX_PATH]; GetModuleFileNameW(nullptr,exe,MAX_PATH);
  IShellLinkW* sl=nullptr; bool ok=false;
  if(SUCCEEDED(CoCreateInstance(CLSID_ShellLink,nullptr,CLSCTX_INPROC_SERVER,IID_IShellLinkW,(void**)&sl))){
    sl->SetPath(exe); sl->SetDescription(L"MyAI Arena 6"); sl->SetIconLocation(exe,0);
    IPersistFile* pf=nullptr;
    if(SUCCEEDED(sl->QueryInterface(IID_IPersistFile,(void**)&pf))){ ok=SUCCEEDED(pf->Save((wstring(desk)+L"\\MyAI Arena 6.lnk").c_str(),TRUE)); pf->Release(); }
    sl->Release();
  }
  SetWindowTextW(g_msg, ok?L"Desktop shortcut created.":L"Could not create the shortcut.");
}
static wstring promptText(){ int n=GetWindowTextLengthW(g_edit); wstring s(n+1,0); GetWindowTextW(g_edit,&s[0],n+1); s.resize(n); return s; }
static void setBusy(bool b){ g_busy=b; EnableWindow(g_btnSend,!b); EnableWindow(g_btnOpen,!b); EnableWindow(g_btnShow,!b); EnableWindow(g_btnRefresh,!b); }
static LRESULT CALLBACK editProc(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR){
  if(m==WM_KEYDOWN && (GetKeyState(VK_CONTROL)&0x8000)){
    if(w=='A'){ SendMessageW(h,EM_SETSEL,0,-1); return 0; }
    if(w==VK_RETURN && h==g_edit){ PostMessageW(g_main,WM_COMMAND,ID_SEND,0); return 0; }
  }
  if(m==WM_CHAR && h==g_edit && (GetKeyState(VK_CONTROL)&0x8000) && (w==1||w==10)) return 0;
  return DefSubclassProc(h,m,w,l);
}
static const int PAD=8, BOTTOM=186, HEAD=44;
static void layout(){
  RECT rc; GetClientRect(g_main,&rc); int W=rc.right, H=rc.bottom;
  int N=std::max(1,g_n), colW=(W-PAD*(N+1))/N, colTop=PAD, colH=H-BOTTOM-PAD*2-colTop;
  int copyW=colW<300?50:60, togW=colW<300?44:52;
  for(int i=0;i<MAXAI;i++){
    int vis=(i<g_n)?SW_SHOW:SW_HIDE;
    ShowWindow(g_stat[i],vis); ShowWindow(g_ccopy[i],vis); ShowWindow(g_tog[i],vis); ShowWindow(g_col[i],vis);
    if(i>=g_n) continue;
    int x=PAD+i*(colW+PAD);
    MoveWindow(g_stat[i],x,colTop,colW,HEAD,TRUE);
    MoveWindow(g_ccopy[i],x+colW-copyW-6,colTop+10,copyW,24,TRUE);
    MoveWindow(g_tog[i],x+colW-copyW-togW-12,colTop+10,togW,24,TRUE);
    MoveWindow(g_col[i],x,colTop+HEAD+2,colW,colH-HEAD-2,TRUE);
  }
  int by=H-BOTTOM;
  MoveWindow(g_msg,PAD,by,W-PAD*2-134,20,TRUE);
  MoveWindow(g_btnManage,W-PAD-128,by-2,128,24,TRUE);
  MoveWindow(g_att,PAD,by+23,W-PAD*2-130,20,TRUE);
  MoveWindow(g_btnAttClear,W-PAD-124,by+21,124,24,TRUE);
  int bw=216, px=W-PAD-bw, ty=by+50;
  MoveWindow(g_btnPlus,PAD,ty,40,40,TRUE);
  MoveWindow(g_edit,PAD+46,ty,px-PAD*2-46,BOTTOM-50-PAD,TRUE);
  MoveWindow(g_btnSend,px,ty,bw,34,TRUE);
  MoveWindow(g_btnClear,px,ty+38,106,28,TRUE);    MoveWindow(g_btnCopy,px+110,ty+38,106,28,TRUE);
  MoveWindow(g_btnOpen,px,ty+68,106,28,TRUE);     MoveWindow(g_btnShow,px+110,ty+68,106,28,TRUE);
  MoveWindow(g_btnRefresh,px,ty+98,106,24,TRUE);  MoveWindow(g_btnShortcut,px+110,ty+98,106,24,TRUE);
}
// ---------- rich rendering of one column: prompt bubbles + formatted replies, full history ----------
enum { K_PROMPT, K_HEAD, K_LIST, K_PARA, K_NOTE };
struct Span { LONG a, b; int kind; LONG lead; };
static void setChar(HWND c,LONG a,LONG b,DWORD mask,DWORD eff,LONG height,COLORREF fg,COLORREF bg){
  CHARFORMAT2W cf={}; cf.cbSize=sizeof cf; cf.dwMask=mask; cf.dwEffects=eff; cf.yHeight=height; cf.crTextColor=fg; cf.crBackColor=bg;
  wcscpy(cf.szFaceName,L"Segoe UI");
  CHARRANGE cr={a,b}; SendMessageW(c,EM_EXSETSEL,0,(LPARAM)&cr); SendMessageW(c,EM_SETCHARFORMAT,SCF_SELECTION,(LPARAM)&cf);
}
static void setPara(HWND c,LONG a,LONG b,int align,LONG start,LONG offset,LONG right,LONG before,LONG after,bool tab){
  PARAFORMAT2 pf={}; pf.cbSize=sizeof pf;
  pf.dwMask=PFM_ALIGNMENT|PFM_STARTINDENT|PFM_OFFSET|PFM_RIGHTINDENT|PFM_SPACEBEFORE|PFM_SPACEAFTER|PFM_TABSTOPS;
  pf.wAlignment=(WORD)align; pf.dxStartIndent=start; pf.dxOffset=offset; pf.dxRightIndent=right; pf.dySpaceBefore=before; pf.dySpaceAfter=after;
  if(tab){ pf.cTabCount=1; pf.rgxTabs[0]=start+offset; }
  CHARRANGE cr={a,b}; SendMessageW(c,EM_EXSETSEL,0,(LPARAM)&cr); SendMessageW(c,EM_SETPARAFORMAT,0,(LPARAM)&pf);
}
static void render(int i,bool scrollToNewPrompt){
  HWND c=g_col[i]; wstring text; std::vector<Span> sp; LONG lastPrompt=0;
  auto add=[&](const wstring& t,int kind,LONG lead=0){ LONG a=(LONG)text.size(); text+=t; sp.push_back({a,(LONG)text.size(),kind,lead}); text+=L'\r'; };
  for(size_t t=0;t<g_hist[i].size();t++){
    const Turn& tn=g_hist[i][t]; bool last=(t+1==g_hist[i].size());
    wstring p; for(wchar_t ch: tn.prompt){ if(ch==L'\r') continue; p+=(ch==L'\n')?L'\v':ch; }
    if(!tn.att.empty()) p+=L"\v[Attached: "+tn.att+L"]";
    lastPrompt=(LONG)text.size(); add(xTrim(p),K_PROMPT);
    if(tn.reply.empty()){
      wstring note;
      if(last && (g_state[i]==ST_FAIL||g_state[i]==ST_WARN) && !g_stext[i].empty()) note=g_stext[i];
      else if(last && g_busy && g_inJob[i]) note=L"Waiting for reply...";
      else note=L"(no reply captured)";
      add(note,K_NOTE); continue;
    }
    for(auto& b: formatReply(tn.reply)){
      if(b.type==B_HEAD) add(b.text,K_HEAD);
      else if(b.type==B_BULLET||b.type==B_NUM) add(b.marker+L"\t"+b.text,K_LIST,(LONG)(b.marker.size()+1+b.lead));
      else add(b.text,K_PARA,(LONG)b.lead);
    }
  }
  if(!text.empty()) text.pop_back();
  int first=(int)SendMessageW(c,EM_GETFIRSTVISIBLELINE,0,0);
  SendMessageW(c,WM_SETREDRAW,FALSE,0);
  SetWindowTextW(c,text.c_str());
  const COLORREF INK=RGB(25,25,25);
  setChar(c,0,-1,CFM_FACE|CFM_SIZE|CFM_COLOR|CFM_BOLD|CFM_ITALIC|CFM_BACKCOLOR,CFE_AUTOBACKCOLOR,270,INK,0);
  setPara(c,0,-1,PFA_LEFT,120,0,120,0,140,false);
  for(size_t si=0;si<sp.size();si++){ Span& x=sp[si];
    if(x.b<=x.a) continue;
    bool lastOfList=(x.kind==K_LIST) && (si+1>=sp.size() || sp[si+1].kind!=K_LIST);
    switch(x.kind){
    case K_PROMPT:
      setChar(c,x.a,x.b,CFM_SIZE|CFM_COLOR|CFM_BACKCOLOR,0,255,RGB(20,50,100),RGB(214,229,251));
      setPara(c,x.a,x.b,PFA_RIGHT,1700,0,120,260,160,false); break;
    case K_HEAD:
      setChar(c,x.a,x.b,CFM_BOLD,CFE_BOLD,270,INK,0);
      setPara(c,x.a,x.b,PFA_LEFT,120,0,120,200,80,false); break;
    case K_LIST:
      setPara(c,x.a,x.b,PFA_LEFT,160,260,120,0,lastOfList?160:60,true);
      if(x.lead>0) setChar(c,x.a+0,x.a+x.lead,CFM_BOLD,CFE_BOLD,270,INK,0);
      break;
    case K_NOTE:
      setChar(c,x.a,x.b,CFM_ITALIC|CFM_COLOR,CFE_ITALIC,270,RGB(120,120,120),0); break;
    default:
      if(x.lead>0) setChar(c,x.a,x.a+x.lead,CFM_BOLD,CFE_BOLD,270,INK,0);
    }
  }
  CHARRANGE z={0,0}; SendMessageW(c,EM_EXSETSEL,0,(LPARAM)&z);
  int line = scrollToNewPrompt ? (int)SendMessageW(c,EM_LINEFROMCHAR,(WPARAM)lastPrompt,0) : first;
  SendMessageW(c,EM_LINESCROLL,0,line);
  SendMessageW(c,WM_SETREDRAW,TRUE,0); InvalidateRect(c,nullptr,TRUE);
}
static wstring lastReplyPlain(int i){ if(g_hist[i].empty()||g_hist[i].back().reply.empty()) return L""; return formatPlain(formatReply(g_hist[i].back().reply)); }

static wstring baseName(const wstring& p){ size_t k=p.find_last_of(L"\\/"); return k==wstring::npos?p:p.substr(k+1); }
static wstring attachText(){ wstring t; for(auto& f: g_files){ if(!t.empty()) t+=L", "; t+=baseName(f); } return t; }
static void refreshAttach(){
  if(g_files.empty()) SetWindowTextW(g_att,L"No attachments. Click + to add a photo, video or file (sent to every AI that is ON).");
  else { wstring t=L"Attached ("+std::to_wstring(g_files.size())+L"): "+attachText(); SetWindowTextW(g_att,t.c_str()); }
  EnableWindow(g_btnAttClear,!g_files.empty());
}
static void pickFiles(int kind){
  static wchar_t buf[16384]; buf[0]=0;
  OPENFILENAMEW o={}; o.lStructSize=sizeof o; o.hwndOwner=g_main; o.lpstrFile=buf; o.nMaxFile=16384;
  o.Flags=OFN_EXPLORER|OFN_ALLOWMULTISELECT|OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
  static const wchar_t fPhoto[]=L"Photos (*.jpg;*.jpeg;*.png;*.webp;*.gif;*.heic;*.bmp)\0*.jpg;*.jpeg;*.png;*.webp;*.gif;*.heic;*.bmp\0All files\0*.*\0";
  static const wchar_t fVideo[]=L"Videos (*.mp4;*.mov;*.webm;*.mkv;*.avi;*.m4v)\0*.mp4;*.mov;*.webm;*.mkv;*.avi;*.m4v\0All files\0*.*\0";
  static const wchar_t fFile []=L"All files\0*.*\0Documents (*.pdf;*.docx;*.xlsx;*.pptx;*.txt;*.csv)\0*.pdf;*.docx;*.xlsx;*.pptx;*.txt;*.csv\0";
  o.lpstrFilter= kind==0?fPhoto: kind==1?fVideo: fFile;
  o.lpstrTitle= kind==0?L"Choose photo(s)": kind==1?L"Choose video(s)": L"Choose file(s)";
  if(!GetOpenFileNameW(&o)) return;
  std::vector<wstring> got; wstring first=buf; const wchar_t* p=buf+first.size()+1;
  if(*p==0) got.push_back(first);                         // single file: full path
  else { while(*p){ got.push_back(first+L"\\"+p); p+=wcslen(p)+1; } }   // several: folder, then names
  int added=0, skipped=0;
  for(auto& f: got){
    if(std::find(g_files.begin(),g_files.end(),f)!=g_files.end()) continue;
    if(g_files.size()>=10){ skipped++; continue; }
    g_files.push_back(f); added++;
  }
  refreshAttach();
  wchar_t m[160]; if(skipped) swprintf(m,160,L"Added %d file(s). Limit is 10 per message - %d not added.",added,skipped); else swprintf(m,160,L"Added %d file(s).",added);
  SetWindowTextW(g_msg,m);
}
static void applyOnOff(int i){
  SetWindowTextW(g_tog[i],P[i].on?L"ON":L"OFF");
  SendMessageW(g_col[i],EM_SETBKGNDCOLOR,0,P[i].on?P[i].tint:RGB(226,226,226));
  if(!g_busy){ wstring t=wstring(P[i].name)+L"\r\n"+(P[i].on?L"Idle":L"OFF - not receiving prompts"); SetWindowTextW(g_stat[i],t.c_str()); }
  InvalidateRect(g_stat[i],nullptr,TRUE); InvalidateRect(g_col[i],nullptr,TRUE);
}
static wstring mentionHint(){
  wstring list; for(int i=0;i<g_n;i++){ if(i) list+=(i==g_n-1)?L" or ":L", "; list+=L"@"+P[i].aliases[0]; }
  return L"Ctrl+Enter = send.  No @ = ask all "+std::to_wstring(g_n)+L".  Start a line with "+list+L" to talk to just that AI (several lines = several AIs).";
}
// called after the list of AIs was changed (added / removed / moved / reset)
static void listChanged(){
  rebuildBrushes(); saveProviders();
  for(int i=0;i<g_n;i++){ applyOnOff(i); render(i,false); }
  layout(); SetWindowTextW(g_msg,mentionHint().c_str()); InvalidateRect(g_main,nullptr,TRUE);
}

// ---------- "Manage AIs" window ----------
enum { D_LB=301, D_UP, D_DOWN, D_REMOVE, D_COMBO, D_ADDPRE, D_NAME, D_URL, D_ADDCUSTOM, D_RESET, D_CLOSE };
static HWND g_dlg, g_dLb, g_dCombo, g_dName, g_dUrl, g_dMsg;
static std::vector<int> g_comboMap;
static bool alreadyHave(const wstring& name,const wstring& url){
  wstring hn=hostOf(url);
  for(int i=0;i<g_n;i++){ if(lower(P[i].name)==lower(name)) return true; for(auto& h: P[i].hosts) if(!hn.empty() && h==hn) return true; }
  return false;
}
static void dlgFill(){
  SendMessageW(g_dLb,LB_RESETCONTENT,0,0);
  for(int i=0;i<g_n;i++){ wstring t=std::to_wstring(i+1)+L".  "+P[i].name+L"   (in a prompt type @"+P[i].aliases[0]+L")   "+P[i].url; SendMessageW(g_dLb,LB_ADDSTRING,0,(LPARAM)t.c_str()); }
  SendMessageW(g_dCombo,CB_RESETCONTENT,0,0); g_comboMap.clear();
  for(int k=0;k<NPRESETS;k++) if(!alreadyHave(PRESETS[k].name,PRESETS[k].url)){ SendMessageW(g_dCombo,CB_ADDSTRING,0,(LPARAM)PRESETS[k].name); g_comboMap.push_back(k); }
  SendMessageW(g_dCombo,CB_SETCURSEL,0,0);
}
static void dlgMsg(const wstring& t){ SetWindowTextW(g_dMsg,t.c_str()); }
static LRESULT CALLBACK dlgProc(HWND h,UINT m,WPARAM w,LPARAM l){
  switch(m){
  case WM_COMMAND:{
    int sel=(int)SendMessageW(g_dLb,LB_GETCURSEL,0,0);
    switch(LOWORD(w)){
    case D_UP:   if(sel>0){ swapSlots(sel,sel-1); listChanged(); dlgFill(); SendMessageW(g_dLb,LB_SETCURSEL,sel-1,0); } else dlgMsg(L"Select an AI in the list (not the first one) to move it up."); return 0;
    case D_DOWN: if(sel>=0 && sel<g_n-1){ swapSlots(sel,sel+1); listChanged(); dlgFill(); SendMessageW(g_dLb,LB_SETCURSEL,sel+1,0); } else dlgMsg(L"Select an AI in the list (not the last one) to move it down."); return 0;
    case D_REMOVE:
      if(sel<0){ dlgMsg(L"Click an AI in the list first, then Remove."); return 0; }
      if(g_n<=1){ dlgMsg(L"Keep at least one AI."); return 0; }
      { wstring nm=P[sel].name; removeSlot(sel); listChanged(); dlgFill(); dlgMsg(nm+L" removed. Its browser window stays open - close it yourself if you like."); }
      return 0;
    case D_ADDPRE:{
      int c=(int)SendMessageW(g_dCombo,CB_GETCURSEL,0,0);
      if(c<0||c>=(int)g_comboMap.size()){ dlgMsg(L"Everything in the list is already added. Use the boxes below for any other AI."); return 0; }
      if(g_n>=MAXAI){ dlgMsg(L"The most AIs you can show at once is "+std::to_wstring(MAXAI)+L". Remove one first."); return 0; }
      Provider p=fromPreset(g_comboMap[c]);
      if(g_n>=5) p.on=true;
      addSlot(p); listChanged(); dlgFill(); dlgMsg(p.name+L" added. Click Open / Arrange to open its window, and sign in there once if it asks."); return 0; }
    case D_ADDCUSTOM:{
      wchar_t nb[200]={}, ub[400]={}; GetWindowTextW(g_dName,nb,200); GetWindowTextW(g_dUrl,ub,400);
      wstring name=trimW(nb), url=trimW(ub); for(auto& ch: name) if(ch==L'|'||ch==L',') ch=L' ';
      if(name.empty()||name.size()>24){ dlgMsg(L"Type a short name (up to 24 characters)."); return 0; }
      if(url.empty()||url.find(L'.')==wstring::npos||url.find(L' ')!=wstring::npos){ dlgMsg(L"Type the web address of the AI's chat page, for example https://chat.example.com"); return 0; }
      if(alreadyHave(name,url)){ dlgMsg(L"That AI (or that website) is already in your list."); return 0; }
      if(g_n>=MAXAI){ dlgMsg(L"The most AIs you can show at once is "+std::to_wstring(MAXAI)+L". Remove one first."); return 0; }
      int custom=0; for(int i=0;i<g_n;i++){ bool isPreset=false; for(int k=0;k<NPRESETS;k++) if(lower(P[i].name)==lower(PRESETS[k].name)) isPreset=true; if(!isPreset) custom++; }
      Provider p=makeProvider(name,url,L"",L"",L"",PALETTE[custom%8]); addSlot(p);
      SetWindowTextW(g_dName,L""); SetWindowTextW(g_dUrl,L""); listChanged(); dlgFill();
      dlgMsg(name+L" added (in a prompt type @"+P[g_n-1].aliases[0]+L"). Click Open / Arrange to open its window, and sign in there once if it asks.\r\nNote: custom AIs use general rules to find the chat box and read replies, so check the first answer."); return 0; }
    case D_RESET:
      if(MessageBoxW(h,L"Go back to ChatGPT, Claude, Gemini and Grok?\n(This also clears the chat history shown in the columns. Your real browser chats are not touched.)",L"MyAI Arena 6",MB_YESNO|MB_ICONQUESTION)==IDYES){ resetDefaultList(); listChanged(); dlgFill(); dlgMsg(L"Back to the original four."); }
      return 0;
    case D_CLOSE: DestroyWindow(h); return 0;
    } break; }
  case WM_CLOSE: DestroyWindow(h); return 0;
  }
  return DefWindowProcW(h,m,w,l);
}
static void openManage(){
  if(g_busy){ SetWindowTextW(g_msg,L"Wait until the current send/refresh finishes, then open Manage AIs."); return; }
  static bool reg=false;
  if(!reg){ WNDCLASSW wc={}; wc.lpfnWndProc=dlgProc; wc.hInstance=GetModuleHandleW(nullptr); wc.lpszClassName=L"MyAIManageWnd"; wc.hbrBackground=GetSysColorBrush(COLOR_BTNFACE); wc.hCursor=LoadCursor(nullptr,IDC_ARROW); RegisterClassW(&wc); reg=true; }
  RECT mr; GetWindowRect(g_main,&mr); const int CW=604, CH=462; RECT r={0,0,CW,CH}; DWORD st=WS_POPUP|WS_CAPTION|WS_SYSMENU; AdjustWindowRect(&r,st,FALSE);
  int W=r.right-r.left, H=r.bottom-r.top, x=mr.left+((mr.right-mr.left)-W)/2, y=mr.top+((mr.bottom-mr.top)-H)/2; if(y<0) y=0;
  g_dlg=CreateWindowExW(WS_EX_DLGMODALFRAME,L"MyAIManageWnd",L"Manage AIs - add or remove the AIs you compare",st,x,y,W,H,g_main,nullptr,GetModuleHandleW(nullptr),nullptr);
  auto mk=[&](const wchar_t* cls,const wchar_t* txt,DWORD style,int cx,int cy,int cw,int ch,int id,DWORD ex=0){
    HWND c=CreateWindowExW(ex,cls,txt,WS_CHILD|WS_VISIBLE|style,cx,cy,cw,ch,g_dlg,(HMENU)(INT_PTR)id,nullptr,nullptr); SendMessageW(c,WM_SETFONT,(WPARAM)g_font,TRUE); return c; };
  mk(L"STATIC",L"Your AIs. The order here is the order of the columns, left to right.",SS_LEFT,10,10,580,20,0);
  g_dLb=mk(L"LISTBOX",L"",LBS_NOTIFY|WS_VSCROLL|WS_BORDER|WS_TABSTOP,10,34,450,160,D_LB);
  mk(L"BUTTON",L"Move up",WS_TABSTOP,470,34,124,30,D_UP);
  mk(L"BUTTON",L"Move down",WS_TABSTOP,470,70,124,30,D_DOWN);
  mk(L"BUTTON",L"Remove",WS_TABSTOP,470,106,124,30,D_REMOVE);
  mk(L"STATIC",L"Add an AI from the list:",SS_LEFT,10,208,300,20,0);
  g_dCombo=mk(L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_VSCROLL|WS_TABSTOP,10,230,400,260,D_COMBO);
  mk(L"BUTTON",L"Add",WS_TABSTOP,420,229,100,26,D_ADDPRE);
  mk(L"STATIC",L"Or add any other AI yourself (open its chat page in Brave, copy the web address):",SS_LEFT,10,272,580,20,0);
  mk(L"STATIC",L"Name:",SS_LEFT,10,300,80,20,0);
  g_dName=mk(L"EDIT",L"",ES_AUTOHSCROLL|WS_TABSTOP,96,296,400,26,D_NAME,WS_EX_CLIENTEDGE);
  mk(L"STATIC",L"Web address:",SS_LEFT,10,332,86,20,0);
  g_dUrl=mk(L"EDIT",L"",ES_AUTOHSCROLL|WS_TABSTOP,96,328,400,26,D_URL,WS_EX_CLIENTEDGE);
  mk(L"BUTTON",L"Add this AI",WS_TABSTOP,506,312,88,30,D_ADDCUSTOM);
  g_dMsg=mk(L"STATIC",L"",SS_LEFT,10,366,584,44,0);
  mk(L"BUTTON",L"Restore the original 4",WS_TABSTOP,10,418,190,30,D_RESET);
  mk(L"BUTTON",L"Close",BS_DEFPUSHBUTTON|WS_TABSTOP,494,418,100,30,D_CLOSE);
  EnableWindow(g_main,FALSE); ShowWindow(g_dlg,SW_SHOW); dlgFill(); SetFocus(g_dLb);
  MSG msg; while(IsWindow(g_dlg) && GetMessageW(&msg,nullptr,0,0)>0){ if(!IsDialogMessageW(g_dlg,&msg)){ TranslateMessage(&msg); DispatchMessageW(&msg); } }
  EnableWindow(g_main,TRUE); SetForegroundWindow(g_main); SetFocus(g_edit);
}
static LRESULT CALLBACK wndProc(HWND h,UINT m,WPARAM w,LPARAM l){
  switch(m){
  case WM_CREATE:{
    rebuildBrushes();
    g_grey=CreateSolidBrush(RGB(140,140,140));
    g_font   =CreateFontW(-15,0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
    g_fontBig=CreateFontW(-18,0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
    auto mk=[&](const wchar_t* cls,const wchar_t* txt,DWORD st,int id,DWORD ex=0,HFONT f=nullptr){
      HWND c=CreateWindowExW(ex,cls,txt,WS_CHILD|WS_VISIBLE|st,0,0,10,10,h,(HMENU)(INT_PTR)id,nullptr,nullptr);
      SendMessageW(c,WM_SETFONT,(WPARAM)(f?f:g_font),TRUE); return c; };
    for(int i=0;i<MAXAI;i++){
      wstring s=wstring(L"AI ")+std::to_wstring(i+1)+L"\r\nIdle";
      g_stat[i]=mk(L"STATIC",s.c_str(),SS_LEFT,ID_STAT0+i);
      g_ccopy[i]=mk(L"BUTTON",L"Copy",WS_TABSTOP,ID_CCOPY0+i);
      g_tog[i]=mk(L"BUTTON",L"ON",WS_TABSTOP,ID_TOG0+i);
      g_col[i]=mk(MSFTEDIT_CLASS,L"",WS_VSCROLL|ES_MULTILINE|ES_READONLY|ES_AUTOVSCROLL|ES_DISABLENOSCROLL,ID_COL0+i,WS_EX_CLIENTEDGE,g_fontBig);
      SendMessageW(g_col[i],EM_EXLIMITTEXT,0,0x7FFFFFF0);
      SendMessageW(g_col[i],EM_HIDESELECTION,TRUE,0);
      SetWindowSubclass(g_col[i],editProc,10+i,0);
    }
    g_msg=mk(L"STATIC",mentionHint().c_str(),SS_LEFT,ID_MSG);
    g_btnManage=mk(L"BUTTON",L"Manage AIs...",WS_TABSTOP,ID_MANAGE);
    g_att=mk(L"STATIC",L"",SS_LEFT|SS_ENDELLIPSIS,ID_MSG+1);
    g_btnAttClear=mk(L"BUTTON",L"Clear files",WS_TABSTOP,ID_ATTCLEAR);
    g_btnPlus=mk(L"BUTTON",L"+",WS_TABSTOP,ID_PLUS,0,g_fontBig);
    g_edit=mk(L"EDIT",L"",WS_VSCROLL|WS_TABSTOP|ES_MULTILINE|ES_AUTOVSCROLL|ES_WANTRETURN,ID_EDIT,WS_EX_CLIENTEDGE,g_fontBig);
    SetWindowSubclass(g_edit,editProc,1,0);
    g_btnSend=mk(L"BUTTON",L"Send",WS_TABSTOP|BS_DEFPUSHBUTTON,ID_SEND);
    g_btnClear=mk(L"BUTTON",L"Clear",WS_TABSTOP,ID_CLEAR);
    g_btnCopy=mk(L"BUTTON",L"Copy prompt",WS_TABSTOP,ID_COPY);
    g_btnOpen=mk(L"BUTTON",L"Open / Arrange",WS_TABSTOP,ID_OPEN);
    g_btnShow=mk(L"BUTTON",L"Show browsers",WS_TABSTOP,ID_SHOW);
    g_btnRefresh=mk(L"BUTTON",L"Refresh replies",WS_TABSTOP,ID_REFRESH);
    g_btnShortcut=mk(L"BUTTON",L"Make shortcut",WS_TABSTOP,ID_SHORTCUT);
    refreshAttach(); for(int i=0;i<g_n;i++) applyOnOff(i);
    layout(); return 0; }
  case WM_SIZE: if(w!=SIZE_MINIMIZED) layout(); return 0;
  case WM_GETMINMAXINFO:{ MINMAXINFO* mi=(MINMAXINFO*)l; mi->ptMinTrackSize.x=980; mi->ptMinTrackSize.y=560; return 0; }
  case WM_COMMAND:{
    int id=LOWORD(w);
    if(id>=ID_CCOPY0 && id<ID_CCOPY0+MAXAI){ int i=id-ID_CCOPY0; wstring r=lastReplyPlain(i); SetWindowTextW(g_msg, r.empty()?L"Nothing to copy yet.":(setClipboard(r)?(wstring(P[i].name)+L" reply copied to clipboard.").c_str():L"Clipboard busy - try again.")); return 0; }
    if(id>=ID_TOG0 && id<ID_TOG0+MAXAI){ int i=id-ID_TOG0; P[i].on=!P[i].on; saveProviders(); applyOnOff(i);
      SetWindowTextW(g_msg,(wstring(P[i].name)+(P[i].on?L" is ON - it will receive prompts again.":L" is OFF - no prompt goes to it until you turn it ON.")).c_str()); return 0; }
    switch(id){
    case ID_PLUS:{
      HMENU mn=CreatePopupMenu();
      AppendMenuW(mn,MF_STRING,IDM_PHOTO,L"Photo / image...");
      AppendMenuW(mn,MF_STRING,IDM_VIDEO,L"Video...");
      AppendMenuW(mn,MF_STRING,IDM_FILE,L"File / document...");
      AppendMenuW(mn,MF_SEPARATOR,0,nullptr);
      AppendMenuW(mn,MF_STRING|(g_files.empty()?MF_GRAYED:0),IDM_REMOVE,L"Remove all attachments");
      RECT r; GetWindowRect(g_btnPlus,&r);
      int cmd=TrackPopupMenu(mn,TPM_RETURNCMD|TPM_BOTTOMALIGN|TPM_LEFTALIGN,r.left,r.top,0,h,nullptr);
      DestroyMenu(mn);
      if(cmd==IDM_PHOTO) pickFiles(0); else if(cmd==IDM_VIDEO) pickFiles(1); else if(cmd==IDM_FILE) pickFiles(2);
      else if(cmd==IDM_REMOVE){ g_files.clear(); refreshAttach(); SetWindowTextW(g_msg,L"Attachments removed."); }
      return 0; }
    case ID_MANAGE: openManage(); return 0;
    case ID_ATTCLEAR: g_files.clear(); refreshAttach(); SetWindowTextW(g_msg,L"Attachments removed."); return 0;
    case ID_SEND:{
      if(g_busy) return 0; wstring p=promptText();
      if(squash(p).empty()){ SetWindowTextW(g_msg,L"Type a prompt first."); return 0; }
      Route r=routePrompt(p,aliasList());
      if(!r.error.empty()){ SetWindowTextW(g_msg,r.error.c_str()); return 0; }
      std::vector<wstring> nm; bool onArr[MAXAI]={}; for(int i=0;i<g_n;i++){ nm.push_back(P[i].name); onArr[i]=P[i].on; }
      wstring skipNote; int left=applyToggles(r,onArr,nm,skipNote);
      if(left==0){ SetWindowTextW(g_msg,(skipNote.empty()?wstring(L"Nothing to send."):skipNote+L" Turn an AI ON (button in its column header) to send.").c_str()); return 0; }
      Job job; wstring names; job.files=g_files;
      if(!g_files.empty()){ ULONGLONG bytes=0; for(auto& f: g_files){ WIN32_FILE_ATTRIBUTE_DATA fd; if(GetFileAttributesExW(f.c_str(),GetFileExInfoStandard,&fd)) bytes+=((ULONGLONG)fd.nFileSizeHigh<<32)|fd.nFileSizeLow; }
        job.attachWaitMs=(DWORD)std::min<ULONGLONG>(45000, 3000 + (bytes/(1024*1024))*900); }
      for(int i=0;i<g_n;i++){
        job.sel[i]=r.active[i]; job.msg[i]=r.msg[i]; g_inJob[i]=r.active[i];
        if(!r.active[i]) continue;
        names += (names.empty()?L"":L", "); names += P[i].name;
        PostMessageW(h,WM_STATUS,i,(LPARAM)new Status{ST_IDLE,L"Queued"}); g_stext[i].clear(); g_state[i]=ST_IDLE;
        g_hist[i].push_back({job.msg[i],L"",attachText()});
      }
      setBusy(true); for(int i=0;i<g_n;i++) if(job.sel[i]) render(i,true);
      g_files.clear(); refreshAttach();
      SetWindowTextW(g_msg,(L"Sending to "+names+L" in the background - please don't type or click for ~10 seconds."+(skipNote.empty()?L"":L"  "+skipNote)).c_str());
      std::thread(sendWorker,job).detach(); return 0; }
    case ID_CLEAR: {
      bool any=false; for(int i=0;i<g_n;i++) if(!g_hist[i].empty()) any=true;
      if(any && MessageBoxW(h,L"Clear the prompt box AND the chat history shown in all four columns?\n(The real browser chats are not touched.)",L"MyAI Arena 6",MB_YESNO|MB_ICONQUESTION)!=IDYES){ SetFocus(g_edit); return 0; }
      SetWindowTextW(g_edit,L""); for(int i=0;i<g_n;i++){ g_hist[i].clear(); render(i,false); PostMessageW(h,WM_STATUS,i,(LPARAM)new Status{ST_IDLE,P[i].on?L"Idle":L"OFF - not receiving prompts"}); } SetWindowTextW(g_msg,L"Cleared."); SetFocus(g_edit); return 0; }
    case ID_COPY: { wstring p=promptText(); if(p.empty()) SetWindowTextW(g_msg,L"Nothing to copy."); else SetWindowTextW(g_msg,setClipboard(p)?L"Prompt copied to clipboard.":L"Clipboard busy - try again."); return 0; }
    case ID_OPEN: if(g_busy) return 0; setBusy(true); SetWindowTextW(g_msg,L"Opening / arranging Brave windows..."); std::thread(openWorker,false).detach(); return 0;
    case ID_SHOW: if(g_busy) return 0; setBusy(true); std::thread(openWorker,true).detach(); return 0;
    case ID_REFRESH: { if(g_busy) return 0; Job job; bool any=false;
      for(int i=0;i<g_n;i++){ g_inJob[i]=false; job.sel[i]=!g_hist[i].empty(); if(job.sel[i]){ job.msg[i]=g_hist[i].back().prompt; any=true; } }
      if(!any){ SetWindowTextW(g_msg,L"Send a prompt first."); return 0; }
      setBusy(true); SetWindowTextW(g_msg,L"Re-reading replies from the browsers..."); std::thread(refreshWorker,job).detach(); return 0; }
    case ID_SHORTCUT: makeShortcut(); return 0;
    } break; }
  case WM_STATUS:{ Status* s=(Status*)l; g_state[w]=s->state; g_stext[w]=(s->state==ST_FAIL||s->state==ST_WARN)?s->text:wstring(); if((s->state==ST_FAIL||s->state==ST_WARN)&&!g_hist[w].empty()&&g_hist[w].back().reply.empty()) render((int)w,false); static const wchar_t* pf[5]={L"",L"",L"OK: ",L"CHECK: ",L"FAILED: "}; wstring t=wstring(P[w].name)+L"\r\n"+pf[s->state]+s->text; SetWindowTextW(g_stat[w],t.c_str()); InvalidateRect(g_stat[w],nullptr,TRUE); delete s; return 0; }
  case WM_REPLY:{ wstring* s=(wstring*)l; if(!g_hist[w].empty() && g_hist[w].back().reply!=*s){ g_hist[w].back().reply=*s; render((int)w,false); } delete s; return 0; }
  case WM_MSG:{ wstring* s=(wstring*)l; SetWindowTextW(g_msg,s->c_str()); delete s; return 0; }
  case WM_DONE: setBusy(false); for(int i=0;i<g_n;i++){ g_inJob[i]=false; if(!g_hist[i].empty() && g_hist[i].back().reply.empty()) render(i,false); } return 0;
  case WM_CTLCOLORSTATIC:{
    HWND c=(HWND)l;
    for(int i=0;i<g_n;i++) if(c==g_stat[i]){ SetTextColor((HDC)w,RGB(255,255,255)); SetBkColor((HDC)w,P[i].on?P[i].brand:RGB(140,140,140)); SetBkMode((HDC)w,OPAQUE); return (LRESULT)(P[i].on?g_brand[i]:g_grey); }
    SetBkMode((HDC)w,TRANSPARENT); return (LRESULT)GetSysColorBrush(COLOR_BTNFACE); }
  case WM_DESTROY: for(int i=0;i<g_n;i++) if(g_assigned[i]&&IsWindow(g_assigned[i])) stealthOff(g_assigned[i]); PostQuitMessage(0); return 0;
  }
  return DefWindowProcW(h,m,w,l);
}
int WINAPI wWinMain(HINSTANCE hi,HINSTANCE,PWSTR cmd,int){
  HANDLE mx=CreateMutexW(nullptr,TRUE,L"MyAIArena6SingleInstance");
  if(GetLastError()==ERROR_ALREADY_EXISTS){ HWND o=FindWindowW(L"MyAIArena6Wnd",nullptr); if(o){ ShowWindow(o,SW_RESTORE); SetForegroundWindow(o);} return 0; }
  if(!LoadLibraryW(L"Msftedit.dll")){ MessageBoxW(nullptr,L"Msftedit.dll (Rich Edit) is missing on this PC.",L"MyAI Arena 6",MB_ICONERROR); return 1; }
  loadProviders();
  CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
  INITCOMMONCONTROLSEX ic={sizeof ic,ICC_STANDARD_CLASSES}; InitCommonControlsEx(&ic);
  WNDCLASSW wc={}; wc.lpfnWndProc=wndProc; wc.hInstance=hi; wc.lpszClassName=L"MyAIArena6Wnd"; wc.hbrBackground=GetSysColorBrush(COLOR_BTNFACE); wc.hCursor=LoadCursor(nullptr,IDC_ARROW); wc.hIcon=LoadIcon(nullptr,IDI_APPLICATION);
  RegisterClassW(&wc);
  for(HWND bh: braveWindows()) if(GetWindowLongW(bh,GWL_EXSTYLE)&WS_EX_TRANSPARENT) stealthOff(bh);   // recover windows left see-through by a crash
  // Slightly smaller than the work area on purpose: the four browsers keep a few visible pixels at the edges,
  // so Chromium never treats them as fully hidden (hidden pages stop updating, which would freeze reply reading).
  RECT wa; SystemParametersInfoW(SPI_GETWORKAREA,0,&wa,0); const int M=10;
  g_main=CreateWindowExW(0,L"MyAIArena6Wnd",L"MyAI Arena 6",WS_OVERLAPPEDWINDOW,wa.left+M,wa.top+M,(wa.right-wa.left)-2*M,(wa.bottom-wa.top)-2*M,nullptr,nullptr,hi,nullptr);
  ShowWindow(g_main,SW_SHOW); SetFocus(g_edit);
  if(cmd && wcsstr(cmd,L"--demo")){   // layout preview with sample text (no browsers involved)
    SetWindowTextW(g_edit,L"Explain how photosynthesis works in simple words");
    wstring d1=L"Photosynthesis is how plants make food from sunlight.\nWhat happens:\n\u2022 Leaves absorb sunlight using chlorophyll, the green pigment.\n\u2022 Roots pull water up from the soil; leaves take in carbon dioxide from the air.\n\u2022 The plant uses light energy to turn water and carbon dioxide into glucose (sugar) and oxygen.\nThe sugar feeds the plant, and the oxygen is released into the air for us to breathe.\nMy three biggest thoughts\n1. Plants are tiny factories.\nThey run on light, water and air.\n2. Oxygen is a by-product.\nWhich is lucky for us.\nPattern Recognition & Synthesis: Bold lead-ins work too.\nIn one line: light + water + CO2 -> sugar + oxygen.";
    for(int i=0;i<g_n;i++){ g_state[i]=ST_OK; SetWindowTextW(g_stat[i],(wstring(P[i].name)+L"\r\nOK: Reply complete").c_str());
      g_hist[i].push_back({L"hello, quick test",L"Hi! How can I help you today?"});
      g_hist[i].push_back({L"Explain how photosynthesis works in simple words",d1}); render(i,true); }
    SetWindowTextW(g_msg,L"DEMO layout preview - sample text only.");
  }
  MSG m; while(GetMessageW(&m,nullptr,0,0)>0){ if(!IsDialogMessageW(g_main,&m)){ TranslateMessage(&m); DispatchMessageW(&m);} }
  CloseHandle(mx); return 0;
}
