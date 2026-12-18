#include "extract.h"
#include <cstdio>
#include <cstdlib>
static int fails=0;
static void check(const char* name,const std::wstring& got,const std::wstring& want){
  if(got==want) printf("PASS %s\n",name); else { fails++; printf("FAIL %s\n got:  [%ls]\n want: [%ls]\n",name,got.c_str(),want.c_str()); } }
int main(){
  std::wstring P=L"Hello friends who are you";
  // ChatGPT style (screen-reader headings, buttons, composer, disclaimer)
  check("chatgpt", extractReply(L"New chat\nSearch chats\nHello friends who are you\nFriendly Introduction\nShare\nYou said:\nHello friends who are you\nChatGPT said:\nHeyyyy friends! :)\nI'm ChatGPT, an AI assistant.\n\nWhat shall we do?\nCopy\nGood response\nBad response\nAsk ChatGPT\nThink\nChatGPT can make mistakes. Check important info.\n",P),
    L"Heyyyy friends! :)\nI'm ChatGPT, an AI assistant.\n\nWhat shall we do?");
  // Claude style
  check("claude", extractReply(L"Recents\nHello friends who are you\nGreeting\nShare\nHello friends who are you\nClaude responded: Hi! How can I help you today?\nCopy\nRetry\nWrite a message...\nClaude is AI and can make mistakes. Please double-check responses.\nSonnet 5.5\nMedium",P),
    L"Hi! How can I help you today?");
  // Gemini style, with an injected sponsored line after the reply
  check("gemini", extractReply(L"Gemini Flash\nHello friends who are you\nHello! I'm Gemini.\nI can help with writing and code.\nThumbs up\nThumbs down\nShare\nSponsored: Tanning gels\nAsk Gemini\n",P),
    L"Hello! I'm Gemini.\nI can help with writing and code.");
  // Grok, whitespace differences between prompt and page text
  check("grok-ws", extractReply(L"What is xAI\nHello  friends\nwho are you\nHey! I'm Grok.\nAsk anything\nFast",P), L"Hey! I'm Grok.");
  // Prompt typed but NOT submitted (still in composer): no reply
  check("unsubmitted", extractReply(L"Old stuff\nSome reply\nHello friends who are you",P), L"");
  // Prompt not on page at all
  check("missing", extractReply(L"Totally different text",P), L"");
  // Long prompt (>60 chars): anchored on its END so none of the prompt leaks into the reply
  std::wstring L1=L"Please write a detailed explanation of how photosynthesis works in plants and algae today";
  check("long-prompt", extractReply(L"Chat\n"+L1+L"\nPhotosynthesis converts light to sugar.\nCopy\nAsk Gemini",L1), L"Photosynthesis converts light to sugar.");
  // Prompt asked twice: reply must be the one after the LAST occurrence
  check("repeat", extractReply(L"Hello friends who are you\nOld answer\nHello friends who are you\nNew answer\nShare",P), L"New answer");
  // ---- real junk seen in the user's screenshots (names the page reports as buttons are passed as `ui`) ----
  std::wstring Q=L"So how are you guys doing here";
  check("chatgpt-real", extractReply(L"Share\n"+Q+L"\nShare prompt\n\nWe're doing great here! :) Just chilling in the\ndigital world, ready to help.\nBut more importantly, how are things going on your side?\n\nRate response\nRegenerate response\nAsk ChatGPT\nThink",Q,
    {L"Share prompt",L"Rate response",L"Regenerate response"}),
    L"We're doing great here! :) Just chilling in the\ndigital world, ready to help.\nBut more importantly, how are things going on your side?");
  check("claude-real", extractReply(Q+L"\njust now\n\nClaude responded: Doing well, thanks for asking!\nDoing well, thanks for asking! Just here and ready to help. How about you?\n\njust now\n\nAdd files, connectors, and more\nDictate\nMicrophone\nUse voice mode\nWrite a message...",Q,
    {L"Add files, connectors, and more",L"Dictate",L"Microphone",L"Use voice mode"}),
    L"Doing well, thanks for asking! Just here and ready to help. How about you?");
  check("gemini-real", extractReply(L"Gemini Flash\n"+Q+L"\nCopy prompt\nDoing great, thanks for asking! Ready to dive in.\nHow are things going on your end today?\nRedo\nShare & export\nShow more options\nAsk Gemini",Q,
    {L"Copy prompt",L"Redo",L"Share & export",L"Show more options"}),
    L"Doing great, thanks for asking! Ready to dive in.\nHow are things going on your end today?");
  check("grok-real", extractReply(Q+L"\nGrok\nDoing great, thanks for asking!\nJust hanging out here.\nHow about you? How's your day going?\n\nCreate share link\nCan you do videos\nWhat can you do\nCompare with other AI models\nAsk anything",Q,
    {L"Create share link",L"Can you do videos",L"What can you do",L"Compare with other AI models"}),
    L"Doing great, thanks for asking!\nJust hanging out here.\nHow about you? How's your day going?");
  // same pages with NO button-name list: the built-in noise list alone must still clean the known junk
  check("grok-no-ui", extractReply(Q+L"\nGrok\nDoing great!\nCreate share link\nCan you do videos\nAsk anything",Q), L"Doing great!\nCan you do videos");
  // a reply that legitimately contains a short line must survive when the page has no such button
  check("keep-content", extractReply(Q+L"\nSure! Here are 3 tips:\n1. Sleep\n2. Eat\n3. Move\nCopy\nAsk ChatGPT",Q), L"Sure! Here are 3 tips:\n1. Sleep\n2. Eat\n3. Move");

  // ---- structure detection (formatReply) ----
  auto dump=[](const std::wstring& t){ std::wstring d; for(auto& b: formatReply(t)) d+= b.type==B_HEAD?L'H': b.type==B_BULLET?L'B': b.type==B_NUM?L'N':L'P'; return d; };
  std::wstring chat=L"Honestly? I think AI is one of the most extraordinary things humanity has ever created. And we're probably still at the beginning.\nThink about it.\nA few years ago:\n\u2022 You needed years of experience to build complex software.\n\u2022 Creating a realistic video required cameras, actors, editors and equipment.\n\u2022 Making professional artwork required artistic skills.\n\u2022 Learning something difficult often meant finding the right teacher or spending hours searching.\nNow, a person can describe an idea in ordinary language and AI can help turn it into reality.\nBut here's what I find most interesting.\nMy three biggest thoughts about AI\n1. AI is making imagination more accessible.\nSomeone without programming knowledge can build software.\nThe barrier between having an idea and making it happen is shrinking.\n2. AI will change what makes humans valuable.\nKnowing how to use a particular tool might become less important.\nKnowing what to create, asking the right questions and making good decisions will become valuable.\n3. AI also scares me a little.\n\u2022 People may become overly dependent on it.\n\u2022 Fake videos and misinformation could become incredibly convincing.";
  check("fmt-chatgpt-screenshot", dump(chat), L"PPPBBBBPPHHPPHPPHBB");
  check("fmt-numbered-list", dump(L"Sure! Here are 3 tips:\n1. Sleep\n2. Eat\n3. Move"), L"PNNN");
  check("fmt-no-heading-without-next", dump(L"Sure!\nHere's the plan"), L"PP");
  check("fmt-poem-not-heading", dump(L"Roses are red\nViolets are blue\nSugar is sweet\nAnd so are you"), L"PPPP");
  check("fmt-softwrap", formatReply(L"We're doing great here! :) Just chilling in the\ndigital world, ready to help.")[0].text, L"We're doing great here! :) Just chilling in the digital world, ready to help.");
  check("fmt-heading-gemini", dump(L"AI is a tool for humans to use well and wisely in daily work.\nWhere AI Excels\nPattern Recognition & Synthesis: Processing massive datasets quickly.\nExecution & Automation: Writing boilerplate code."), L"PHPP");
  { auto b=formatReply(L"Pattern Recognition & Synthesis: Processing massive datasets quickly."); check("fmt-leadin", std::to_wstring(b[0].lead), L"32"); }
  { auto b=formatReply(L"Here's the thing: it works well."); check("fmt-no-false-leadin", std::to_wstring(b[0].lead), L"0"); }
  check("fmt-plain-copy", formatPlain(formatReply(L"Intro line here.\nMy list\n\u2022 one item\n\u2022 two item\nDone and dusted.")), L"Intro line here.\n\nMy list\n\n\u2022 one item\n\u2022 two item\n\nDone and dusted.");

  // ---- @mention routing ----
  auto act=[](const Route& r){ std::wstring d; for(int i=0;i<4;i++) d+= r.active[i]?L'1':L'0'; return d; };
  { Route r=routePrompt(L"Hello everyone"); check("route-none-all", act(r)+L"|"+r.msg[2], L"1111|Hello everyone"); }
  { Route r=routePrompt(L"@chatgpt what is percentage of rain\r\n@claude do you think i should harvest\r\n@grok what are subsidies i m going to get\r\n@gemini how's my income got boost");
    check("route-4-lines", act(r), L"1111");
    check("route-chatgpt", r.msg[0], L"what is percentage of rain"); check("route-claude", r.msg[1], L"do you think i should harvest");
    check("route-gemini", r.msg[2], L"how's my income got boost"); check("route-grok", r.msg[3], L"what are subsidies i m going to get"); }
  { Route r=routePrompt(L"@Claude: hi there"); check("route-case-colon", act(r)+L"|"+r.msg[1], L"0100|hi there"); }
  { Route r=routePrompt(L"@claude @gemini compare these two"); check("route-multi", act(r)+L"|"+r.msg[1]+L"|"+r.msg[2], L"0110|compare these two|compare these two"); }
  { Route r=routePrompt(L"@all hello"); check("route-all", act(r), L"1111"); }
  { Route r=routePrompt(L"@gpt line one\nline two\n\nline four\n@grok other"); check("route-continuation", r.msg[0], L"line one\nline two\n\nline four"); check("route-cont-grok", act(r)+L"|"+r.msg[3], L"1001|other"); }
  { Route r=routePrompt(L"I am a farmer in Gujarat.\n@chatgpt rain?\n@claude harvest?"); check("route-context", r.msg[0]+L"##"+r.msg[1], L"I am a farmer in Gujarat.\n\nrain?##I am a farmer in Gujarat.\n\nharvest?"); }
  { Route r=routePrompt(L"@claude first\n@claude second"); check("route-same-twice", r.msg[1], L"first\nsecond"); }
  { Route r=routePrompt(L"@claud hello\n@grok hi"); check("route-unknown", r.error.empty()?L"noerror":L"error", L"error"); }
  { Route r=routePrompt(L"@claude"); check("route-empty-after-name", r.error.empty()?L"noerror":L"error", L"error"); }
  // ---- ON/OFF switches ----
  { static const std::vector<std::wstring> N={L"ChatGPT",L"Claude",L"Gemini",L"Grok"};
    { Route r=routePrompt(L"hello all"); bool on[4]={true,false,true,true}; std::wstring note; int left=applyToggles(r,on,N,note);
      check("toggle-plain", act(r)+L"|"+std::to_wstring(left)+L"|"+note, L"1011|3|Skipped (turned OFF): Claude."); }
    { Route r=routePrompt(L"@claude are you there"); bool on[4]={true,false,true,true}; std::wstring note; int left=applyToggles(r,on,N,note);
      check("toggle-mentioned-off", act(r)+L"|"+std::to_wstring(left)+L"|"+note, L"0000|0|Skipped (turned OFF): Claude."); }
    { Route r=routePrompt(L"@all hi"); bool on[4]={true,true,true,false}; std::wstring note; int left=applyToggles(r,on,N,note);
      check("toggle-all-grok-off", act(r)+L"|"+std::to_wstring(left), L"1110|3"); }
    { Route r=routePrompt(L"@chatgpt a\n@grok b"); bool on[4]={false,true,true,false}; std::wstring note; int left=applyToggles(r,on,N,note);
      check("toggle-two-off", act(r)+L"|"+std::to_wstring(left)+L"|"+note, L"0000|0|Skipped (turned OFF): ChatGPT, Grok."); }
    { Route r=routePrompt(L"hello"); bool on[4]={true,true,true,true}; std::wstring note; int left=applyToggles(r,on,N,note);
      check("toggle-all-on", act(r)+L"|"+std::to_wstring(left)+L"|"+note, L"1111|4|"); }
    { Route r=routePrompt(L"hello"); bool on[4]={false,false,false,false}; std::wstring note; int left=applyToggles(r,on,N,note);
      check("toggle-all-off", std::to_wstring(left), L"0"); }
  }
  // ---- any list of AIs (add DeepSeek, remove Grok ...) ----
  { AliasList al={{L"chatgpt",L"gpt"},{L"claude"},{L"gemini"},{L"deepseek"},{L"mistral",L"lechat"}};   // Grok removed, DeepSeek + Mistral added
    auto actN=[&](const Route& r){ std::wstring o; for(int i=0;i<r.n;i++) o+=r.active[i]?L'1':L'0'; return o; };
    { Route r=routePrompt(L"hello everyone",al); check("dyn-plain", actN(r)+L"|"+r.msg[3], L"11111|hello everyone"); }
    { Route r=routePrompt(L"@deepseek what is rain\n@lechat and wind",al); check("dyn-mentions", actN(r)+L"|"+r.msg[3]+L"|"+r.msg[4], L"00011|what is rain|and wind"); }
    { Route r=routePrompt(L"@grok hi",al); check("dyn-removed-grok-unknown", r.error.substr(0,19), L"Unknown name \"@grok"); check("dyn-error-lists-new", r.error.find(L"@deepseek")!=std::wstring::npos?L"yes":L"no", L"yes"); }
    { Route r=routePrompt(L"@all compare",al); check("dyn-all", actN(r), L"11111"); }
    { Route r=routePrompt(L"@DeepSeek: hi",al); check("dyn-case", actN(r), L"00010"); }
    { std::vector<std::wstring> nm={L"ChatGPT",L"Claude",L"Gemini",L"DeepSeek",L"Mistral"}; bool on[MAXAI]={true,true,true,false,true};
      Route r=routePrompt(L"hello",al); std::wstring note; int left=applyToggles(r,on,nm,note); check("dyn-toggle", actN(r)+L"|"+std::to_wstring(left)+L"|"+note, L"11101|4|Skipped (turned OFF): DeepSeek."); }
    { AliasList eight(8); for(int i=0;i<8;i++) eight[i]={std::wstring(L"ai")+std::to_wstring(i)}; Route r=routePrompt(L"@ai7 last one",eight); check("dyn-eight", std::to_wstring(r.n)+L"|"+(r.active[7]?L"1":L"0")+L"|"+r.msg[7], L"8|1|last one"); }
  }
  // ---- reply cleaning on an AI site the program has never seen: the chat-box label ends the reply ----
  check("composer-label", extractReply(L"Sidebar\nWhy is the sky blue?\nIt is Rayleigh scattering.\nShort waves scatter more.\nCopy\nMessage DeepSeek\nAI-generated, for reference only",L"Why is the sky blue?",{L"Copy"},{L"Message DeepSeek"}),
    L"It is Rayleigh scattering.\nShort waves scatter more.");
  check("footer-ai-generated", extractReply(L"hi there\nHello! How can I help?\nAI-generated, for reference only",L"hi there"), L"Hello! How can I help?");
  printf(fails?"\n%d FAILED\n":"\nALL PASSED\n",fails); return fails?1:0;
}
