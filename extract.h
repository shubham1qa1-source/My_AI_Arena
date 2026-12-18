// Pure text logic (no Windows dependencies) - unit-tested on its own.
#pragma once
#ifndef MAXAI
#define MAXAI 8     // most AIs that can be shown at once
#endif
#include <string>
#include <vector>
#include <cwctype>
#include <algorithm>

static std::wstring xLower(std::wstring s){ for(auto& c: s) c=(wchar_t)std::towlower(c); return s; }
static bool xWs(wchar_t c){ return std::iswspace(c)||c==0xA0||c==0x200B||c==0xFFFC||c==0xFEFF; }
static std::wstring xTrim(const std::wstring& s){
  size_t a=0,b=s.size(); while(a<b && xWs(s[a])) a++; while(b>a && xWs(s[b-1])) b--; return s.substr(a,b-a);
}
static std::wstring xSquash(const std::wstring& s,std::vector<size_t>* map=nullptr){
  std::wstring o; for(size_t i=0;i<s.size();i++){ wchar_t c=s[i]; if(xWs(c)) continue; o+=(wchar_t)std::towlower(c); if(map) map->push_back(i); }
  return o;
}
static bool xStarts(const std::wstring& s,const wchar_t* p){ std::wstring q=p; return s.compare(0,q.size(),q)==0; }
static bool xHas(const std::wstring& s,const wchar_t* p){ return s.find(p)!=std::wstring::npos; }
static std::wstring xStripPunct(std::wstring s){ while(!s.empty() && (s.back()==L':'||s.back()==L'.')) s.pop_back(); return s; }

static bool xIsFooter(const std::wstring& low){
  static const wchar_t* has[]={L"can make mistakes",L"is ai and can make",L"double-check responses",L"check important info",L"gemini is ai",L"sponsored",
    L"ai-generated, for reference only",L"can make errors",L"may make mistakes",L"may display inaccurate",L"may produce inaccurate"};
  static const wchar_t* starts[]={L"ask chatgpt",L"message chatgpt",L"write a message",L"reply to claude",L"how can claude help",
    L"ask gemini",L"enter a prompt",L"ask grok",L"ask anything",L"how can grok help",L"type something",L"add files, connectors"};
  for(auto p: has) if(xHas(low,p)) return true;
  for(auto p: starts) if(xStarts(low,p)) return true;
  return false;
}
static bool xIsTimestamp(const std::wstring& low){
  if(low==L"just now"||low==L"yesterday"||low==L"today") return true;
  return low.size()<=24 && low.size()>4 && low.compare(low.size()-4,4,L" ago")==0;
}
static bool xIsNoise(const std::wstring& low){
  static const wchar_t* exact[]={L"copy",L"share",L"retry",L"regenerate",L"edit",L"good response",L"bad response",L"read aloud",
    L"more actions",L"like",L"dislike",L"thumbs up",L"thumbs down",L"copy to clipboard",L"try again",L"listen",L"export",
    L"modify response",L"show drafts",L"you said",L"chatgpt said",L"claude responded",L"claude said",L"gemini said",L"grok said",
    L"you",L"switch model",L"show thinking",L"good",L"bad",L"copied",
    L"copy prompt",L"share prompt",L"rate response",L"regenerate response",L"redo",L"share & export",L"show more options",
    L"create share link",L"dictate",L"microphone",L"use voice mode",L"grok",L"claude",L"chatgpt",L"gemini"};
  std::wstring k=xStripPunct(low);
  for(auto p: exact) if(k==p) return true;
  return xIsTimestamp(k);
}
// Find the last occurrence of the prompt in the page text and return the assistant reply that follows it.
// `ui` = names of buttons/menu items/edit boxes the page itself reports; lines equal to those are interface, not reply.
static std::wstring extractReply(const std::wstring& pageIn,const std::wstring& prompt,const std::vector<std::wstring>& ui=std::vector<std::wstring>(),const std::vector<std::wstring>& composer=std::vector<std::wstring>()){
  std::wstring page; for(wchar_t c: pageIn){ if(c==L'\r') continue; page+=c; }
  std::vector<size_t> map; std::wstring sq=xSquash(page,&map);
  std::wstring ps=xSquash(prompt);
  if(ps.empty()||sq.empty()) return L"";
  size_t n=std::min<size_t>(60,ps.size());
  std::wstring anchors[2]={ps.substr(ps.size()-n), ps.substr(0,n)};
  size_t endIdx=std::wstring::npos;
  for(auto& a: anchors){ size_t p=sq.rfind(a); if(p!=std::wstring::npos){ endIdx=map[p+a.size()-1]+1; break; } }
  if(endIdx==std::wstring::npos) return L"";
  std::vector<std::wstring> uiLow;
  for(auto& u: ui){ std::wstring t=xLower(xTrim(u)); if(!t.empty() && t.size()<=80) uiLow.push_back(t); }
  std::vector<std::wstring> compLow;   // the chat box label ("Message DeepSeek...") sits right after the reply: it ends it
  for(auto& u: composer){ std::wstring t=xLower(xTrim(u)); if(t.size()>=4 && t.size()<=80) compLow.push_back(t); }
  std::wstring rest=page.substr(endIdx);
  std::vector<std::wstring> res; size_t s=0; int blank=0;
  while(s<=rest.size()){
    size_t e=rest.find(L'\n',s); if(e==std::wstring::npos) e=rest.size();
    std::wstring ln=xTrim(rest.substr(s,e-s)); s=e+1;
    std::wstring low=xLower(ln);
    if(!ln.empty() && xIsFooter(low)) break;
    if(!ln.empty() && std::find(compLow.begin(),compLow.end(),low)!=compLow.end()) break;
    if(!ln.empty() && xIsNoise(low)) continue;
    if(!ln.empty() && std::find(uiLow.begin(),uiLow.end(),low)!=uiLow.end()) continue;
    if(ln.empty()){ if(!res.empty() && ++blank<=1) res.push_back(L""); continue; }
    blank=0; res.push_back(ln);
  }
  // screen-reader label glued to the first line ("Claude responded: ...")
  static const wchar_t* pre[]={L"Claude responded:",L"Claude said:",L"ChatGPT said:",L"Gemini said:",L"Grok said:"};
  for(auto& l: res){ if(l.empty()) continue;
    for(auto q: pre){ std::wstring k=q; if(l.compare(0,k.size(),k)==0){ l=xTrim(l.substr(k.size())); break; } }
    break; }
  // Claude exposes its first sentence twice (hidden label + visible text): drop the duplicate
  int i0=-1,i1=-1; for(size_t i=0;i<res.size();i++){ if(res[i].empty()) continue; if(i0<0) i0=(int)i; else { i1=(int)i; break; } }
  if(i0>=0 && i1>=0 && res[i1].compare(0,res[i0].size(),res[i0])==0) res[i0].clear();
  std::wstring out; blank=0;
  for(auto& l: res){ if(l.empty()){ if(!out.empty() && ++blank<=1) out+=L"\n"; } else { blank=0; out+=l; out+=L"\n"; } }
  return xTrim(out);
}

// ---------------------------------------------------------------------------------------------
// Structure detection: turns the flat reply text into blocks (heading / paragraph / bullet / numbered item)
// so the window can show spacing, bold headings and hanging-indent lists, close to how the real site looks.
// The page's accessibility text carries no bold/italic info, so this is a careful heuristic.
// ---------------------------------------------------------------------------------------------
enum { B_PARA=0, B_HEAD=1, B_BULLET=2, B_NUM=3 };
struct Block { int type; std::wstring marker; std::wstring text; size_t lead; };   // lead = chars of `text` to show bold

static bool xEndsSentence(const std::wstring& s){ if(s.empty()) return false; wchar_t c=s.back(); return c==L'.'||c==L'!'||c==L'?'||c==L':'||c==L';'||c==0x2026||c==L'"'||c==0x201D; }
static bool xEndsPunct(const std::wstring& s){ if(s.empty()) return false; wchar_t c=s.back(); return c==L'.'||c==L'!'||c==L'?'||c==L','||c==L';'||c==L':'||c==0x2026||c==0x3002; }
static size_t xWordCount(const std::wstring& s){ size_t n=0; bool in=false; for(wchar_t c: s){ if(xWs(c)) in=false; else if(!in){ in=true; n++; } } return n; }
static bool xBullet(const std::wstring& ln,std::wstring& body){
  if(ln.size()<3) return false; wchar_t c=ln[0];
  bool mark = c==0x2022||c==0x25E6||c==0x25AA||c==0x2023||c==0x25CF||c==0x25CB||c==0x25A0||c==0xB7||c==L'-'||c==L'*'||c==0x2013||c==0x2014;
  if(!mark) return false; if(!(ln[1]==L' '||ln[1]==L'\t'||ln[1]==0xA0)) return false;
  body=xTrim(ln.substr(1)); return !body.empty();
}
static bool xNumbered(const std::wstring& ln,std::wstring& marker,std::wstring& body){
  size_t i=0; while(i<ln.size() && i<3 && ln[i]>=L'0' && ln[i]<=L'9') i++;
  if(i==0 || i>=ln.size()) return false;
  if(!(ln[i]==L'.'||ln[i]==L')')) return false; size_t j=i+1;
  if(j>=ln.size() || !(ln[j]==L' '||ln[j]==L'\t'||ln[j]==0xA0)) return false;
  marker=ln.substr(0,i+1); body=xTrim(ln.substr(j)); return !body.empty();
}
static bool xIsList(const std::wstring& ln){ std::wstring a,b; return xBullet(ln,a)||xNumbered(ln,a,b); }
// "Pattern Recognition & Synthesis: Processing ..." -> number of chars of the bold lead-in (0 = none)
static size_t xLeadIn(const std::wstring& t){
  size_t c=t.find(L':'); if(c==std::wstring::npos||c==0||c>48||c+2>=t.size()||t[c+1]!=L' ') return 0;
  std::wstring head=t.substr(0,c); if(xWordCount(head)>5) return 0;
  static const wchar_t* conn[]={L"&",L"and",L"of",L"the",L"to",L"for",L"in",L"a",L"on",L"vs",L"with",L"or"};
  size_t i=0; while(i<head.size()){
    while(i<head.size() && xWs(head[i])) i++; size_t j=i; while(j<head.size() && !xWs(head[j])) j++; if(j==i) break;
    std::wstring w=head.substr(i,j-i); i=j; bool okw = std::iswupper(w[0])||(w[0]>=L'0'&&w[0]<=L'9');
    if(!okw) for(auto q: conn) if(xLower(w)==q) okw=true;
    if(!okw) return 0;
  }
  return c+1;
}
static std::vector<Block> formatReply(const std::wstring& text){
  std::vector<std::wstring> L; { size_t s=0; while(s<=text.size()){ size_t e=text.find(L'\n',s); if(e==std::wstring::npos) e=text.size();
      std::wstring ln=xTrim(text.substr(s,e-s)); s=e+1; if(ln.empty()) continue;
      // soft wrap: previous line has no sentence end and this one starts lowercase -> same paragraph
      if(!L.empty() && !xEndsSentence(L.back()) && std::iswlower(ln[0]) && !xIsList(ln)) L.back()+=L" "+ln; else L.push_back(ln); } }
  std::vector<Block> out; const size_t n=L.size();
  for(size_t i=0;i<n;i++){
    const std::wstring& ln=L[i]; std::wstring mk,body; Block b; b.lead=0;
    if(xBullet(ln,body)){ b.type=B_BULLET; b.marker=L"\u2022"; b.text=body; b.lead=xLeadIn(body); out.push_back(b); continue; }
    if(xNumbered(ln,mk,body)){
      bool prevNum = i>0 && std::any_of(L[i-1].begin(),L[i-1].begin()+1,[](wchar_t c){return c>=L'0'&&c<=L'9';}) && ([&]{std::wstring a,c; return xNumbered(L[i-1],a,c);})();
      bool nextNum = i+1<n && ([&]{std::wstring a,c; return xNumbered(L[i+1],a,c);})();
      if(!prevNum && !nextNum && i+1<n && ln.size()<=100){ b.type=B_HEAD; b.text=ln; out.push_back(b); continue; }   // "1. Big idea" followed by explanation
      b.type=B_NUM; b.marker=mk; b.text=body; b.lead=xLeadIn(body); out.push_back(b); continue;
    }
    bool cand = ln.size()<=70 && xWordCount(ln)<=12 && !xEndsPunct(ln) && i+1<n && (std::iswupper(ln[0])||(ln[0]>=L'0'&&ln[0]<=L'9'));
    if(cand){ const std::wstring& nx=L[i+1];
      if(!(xIsList(nx) || nx.size()>ln.size()) || std::iswlower(nx[0])) cand=false;
      if(cand && !xIsList(nx) && nx.size()<=70 && !xEndsPunct(nx)) cand=false;   // next line is also a short unpunctuated line: poem/code, not a heading
      if(cand && i>0 && !xIsList(L[i-1]) && L[i-1].size()<=70 && !xEndsPunct(L[i-1])) cand=false;   // run of short unpunctuated lines (poem/code): not headings
    }
    if(cand){ b.type=B_HEAD; b.text=ln; out.push_back(b); continue; }
    b.type=B_PARA; b.text=ln; b.lead=xLeadIn(ln); out.push_back(b);
  }
  return out;
}
// plain-text version with blank lines between blocks (used for Copy)
static std::wstring formatPlain(const std::vector<Block>& bl){
  std::wstring o; for(size_t i=0;i<bl.size();i++){
    const Block& b=bl[i]; bool list=(b.type==B_BULLET||b.type==B_NUM);
    if(i>0){ bool pl=(bl[i-1].type==B_BULLET||bl[i-1].type==B_NUM); o += (list&&pl)? L"\n" : L"\n\n"; }
    if(list){ o+=b.marker; o+=L" "; } o+=b.text; }
  return o;
}

// ---------------------------------------------------------------------------------------------
// @mention routing.  "@chatgpt what is X" -> only ChatGPT.  Several lines = several AIs, each gets its own text.
//   @claude @gemini compare these   -> both get the same text      @all hello  -> everyone
//   lines without @ continue the previous @mention                 text before the first @ is shared context
//   no @ at all -> everyone (old behaviour).   Unknown @name at the start of a line -> error, nothing is sent.
// Provider order: 0 ChatGPT, 1 Claude, 2 Gemini, 3 Grok.
// ---------------------------------------------------------------------------------------------
struct Route { std::wstring msg[MAXAI]; bool active[MAXAI]; bool mentioned; std::wstring error; int n; };
// aliases[i] = every @name that means AI number i (lower-case, no spaces)
typedef std::vector<std::vector<std::wstring> > AliasList;
static AliasList xDefaultAliases(){
  AliasList a(4); a[0]={L"chatgpt",L"gpt",L"openai"}; a[1]={L"claude"}; a[2]={L"gemini"}; a[3]={L"grok"}; return a;
}
static int xProvider(const std::wstring& nameIn,const AliasList& al){
  std::wstring n=xLower(nameIn);
  for(size_t i=0;i<al.size();i++) for(auto& a: al[i]) if(n==a) return (int)i;
  if(n==L"all"||n==L"everyone") return 99;
  return -1;
}
static Route routePrompt(const std::wstring& raw,const AliasList& al=xDefaultAliases()){
  Route r; r.mentioned=false; r.n=(int)std::min<size_t>(al.size(),MAXAI); const int N=r.n; for(int i=0;i<MAXAI;i++) r.active[i]=false;
  const unsigned ALL=(N>=32)?0xFFFFFFFFu:((1u<<N)-1u);
  std::vector<std::wstring> lines; { size_t s=0; while(s<=raw.size()){ size_t e=raw.find(L'\n',s); if(e==std::wstring::npos) e=raw.size();
      std::wstring ln=raw.substr(s,e-s); while(!ln.empty() && (ln.back()==L'\r')) ln.pop_back(); lines.push_back(ln); s=e+1; } }
  std::wstring seg[MAXAI], ctx; unsigned curMask=0; bool any=false;
  auto put=[&](unsigned mask,const std::wstring& t,bool keepBlank){
    for(int i=0;i<N;i++) if(mask&(1u<<i)){ if(t.empty() && !keepBlank) continue; if(seg[i].empty()){ if(!t.empty()) seg[i]=t; } else { seg[i]+=L"\n"; seg[i]+=t; } } };
  for(auto& line: lines){
    std::wstring t=xTrim(line);
    if(!t.empty() && t[0]==L'@'){
      size_t p=0; unsigned mask=0;
      while(p<t.size() && t[p]==L'@'){
        size_t q=p+1; while(q<t.size() && (std::iswalnum(t[q])||t[q]==L'_')) q++;
        std::wstring name=t.substr(p+1,q-p-1); int id=name.empty()?-1:xProvider(name,al);
        if(id<0){
          std::wstring list; for(size_t i=0;i<al.size();i++){ if(!al[i].empty()){ if(!list.empty()) list+=L", "; list+=L"@"+al[i][0]; } }
          r.error=L"Unknown name \"@"+name+L"\". Use "+list+L" or @all (put any character before the @ to send a line that really starts with @)."; return r; }
        mask |= (id==99)?ALL:(1u<<id); p=q; while(p<t.size() && (xWs(t[p])||t[p]==L',')) p++;
      }
      std::wstring rest=t.substr(p); while(!rest.empty() && (rest[0]==L':'||rest[0]==L'-'||xWs(rest[0]))) rest.erase(0,1);
      any=true; curMask=mask; put(mask,rest,false);
    } else if(!any){ if(!ctx.empty()) ctx+=L"\n"; ctx+=line; }
    else put(curMask,t,true);
  }
  if(!any){ std::wstring all=xTrim(raw); for(int i=0;i<N;i++){ r.active[i]=!all.empty(); r.msg[i]=all; } return r; }
  r.mentioned=true; ctx=xTrim(ctx); bool some=false;
  for(int i=0;i<N;i++){ std::wstring m=xTrim(seg[i]); if(m.empty()) continue; r.active[i]=true; some=true; r.msg[i]= ctx.empty()? m : ctx+L"\n\n"+m; }
  if(!some) r.error=L"Nothing to send after the @name - write your question after it.";
  return r;
}

// Remove the AIs that are switched OFF from a route. Returns how many AIs are still selected.
// `note` says who was skipped (empty if nobody was).
static int applyToggles(Route& r,const bool* on,const std::vector<std::wstring>& names,std::wstring& note){
  note.clear(); std::wstring off; int skipped=0, left=0;
  for(int i=0;i<r.n && i<(int)names.size();i++){
    if(!r.active[i]) continue;
    if(!on[i]){ r.active[i]=false; if(!off.empty()) off+=L", "; off+=names[i]; skipped++; } else left++;
  }
  if(skipped) note=L"Skipped (turned OFF): "+off+L".";
  return left;
}
