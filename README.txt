MyAI Arena 6
============
1. Double-click MyAI-Arena6.exe (SmartScreen warning because it is unsigned: More info -> Run anyway).
2. Click "Open / Arrange" once (it reuses/opens your Brave windows and parks them behind this window).
3. Type a prompt at the bottom, click "Send" (or Ctrl+Enter). Sending happens in the background:
   the browsers are made see-through and click-through while the prompt is pasted, so nothing pops up.
   Please don't type or click for ~10 seconds.
4. The four coloured columns now work like a chat: every prompt you send appears as a blue bubble on the right,
   with that assistant's reply underneath. Scroll up to see all earlier prompts and replies.
5. Replies keep their structure: spacing between paragraphs, bold headings, bullet / numbered lists with hanging
   indents, and bold lead-ins like "Pattern Recognition & Synthesis:". (The page's accessibility text carries no
   bold/italic info, so this is detected from the text layout - inline bold in the middle of a sentence, tables,
   code styling and images are not reproduced.)
6. "Copy" copies the latest reply (with blank lines between paragraphs). "Refresh replies" re-reads the pages.
   "Show browsers" brings the real Brave windows forward. "Clear" (asks first) wipes the prompt box and the
   history shown in the columns; the real browser chats are not touched.
Talking to one AI, or each AI separately (@mentions)
----------------------------------------------------
No @ in your text  -> the prompt goes to all four (as before).
Start a line with @chatgpt, @claude, @gemini or @grok -> only that AI gets it, and the chat continues in its
existing browser window, so you can keep a long conversation with just one AI.
Several lines = several AIs, each gets only its own text, all in one Send:
    @chatgpt what is percentage of rain
    @claude do you think i should harvest
    @grok what are subsidies i m going to get
    @gemini how's my income got boost
Extras:
  @claude @gemini compare these two      -> both get the same text
  @all hello                             -> everyone
  a line without @ continues the line above it (multi-line questions)
  text written BEFORE the first @ is shared context, added in front of every mentioned AI's message
  AIs you did not mention are left untouched (their column keeps its history)
  an unknown name (e.g. @claud) stops the send and tells you; to send a line that really starts with @,
  put any character in front of it

Add or remove AIs yourself  ( Manage AIs... button, bottom right )
-------------------------------------------------------------------
You no longer need anyone to change the program to add DeepSeek or drop Grok:
 - Add from the list: DeepSeek, Mistral Le Chat, Perplexity, Microsoft Copilot, Qwen, Kimi, Meta AI, Z.ai (GLM),
   or ChatGPT / Claude / Gemini / Grok again. Pick one in the drop-down and click Add.
 - Add ANY other AI: type a name and the web address of its chat page (open the AI in Brave and copy the address).
 - Remove: click an AI in the list, then Remove. (Its browser window stays open; close it yourself if you like.)
 - Move up / Move down changes the order of the columns. "Restore the original 4" goes back to the start.
Up to 8 AIs at once (more than 6 gets narrow). Your list is saved and is there next time you start the app.
After changing the list, click "Open / Arrange" once: it opens a window for each new AI and tiles the windows in a grid
for however many AIs you have. Sign in to a new AI once in its window if it asks.
In prompts, @name now follows your list: type @deepseek, @mybot ... (the exact names are shown under each AI in
Manage AIs, and in the grey hint line above the prompt box). An unknown @name is refused with a list of valid ones.
The ON/OFF switch, attachments (+) and everything else work the same for every AI in the list.
Honest note: ChatGPT, Claude, Gemini and Grok have tuned rules. Every other AI uses general rules (find the lowest
chat box, press Enter, read the text after your prompt, cut at the page's own chat-box label). That works for many
chat sites but not guaranteed: check the first answer from a new AI. If one misbehaves, tell Claude which AI and what
you saw.
The list is stored in  %LOCALAPPDATA%\MyAI Arena\ais.txt  (plain text; deleting it restores the original 4).

ON / OFF switch for each AI
---------------------------
Every column header has an ON/OFF button. Click it to turn that AI OFF: the column and header turn grey and NO
prompt goes to it - not even if you @mention it (the status line tells you it was skipped) - until you click it
ON again. The switches are remembered when you close and reopen the app. While an AI is OFF, "Open / Arrange"
does not open a browser window for it.

Attach a photo, video or file  ( + button )
-------------------------------------------
Click the + button left of the prompt box and choose Photo, Video or File (you can pick several; max 10).
They are listed above the prompt box ("Clear files" removes them). On Send, the files go to every AI that is ON,
together with your prompt, then the list empties. Your sent prompt shows "[Attached: ...]" in the history.
How it works: the app copies the files to the clipboard and pastes them into each site's chat box, exactly like
pressing Ctrl+V on a file yourself, then pastes the prompt and presses Enter. It waits a few seconds per MB for
the upload. It cannot confirm that a site really accepted the file: if a site is still uploading, the status says
the prompt was NOT submitted and you can press Enter yourself via "Show browsers".
Each site has its own limits (file types, size; for example not every AI accepts video). An AI that refuses a
file will just ignore it or show an error in its own window.

If the app is ever closed while sending and a browser stays invisible: restart MyAI Arena 6 (it restores them) or
click "Show browsers".
Different Brave profile? Put profile.txt next to the .exe containing the folder name (e.g. Profile 1).
Rebuild from source: source/build.sh (MinGW-w64, GCC 13).
