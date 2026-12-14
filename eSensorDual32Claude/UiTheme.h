/*
 * UiTheme.h
 * Shared look and feel for the eSensorDual32 web pages: setup, main, status and temperatures.
 * Pages are streamed in packet-sized pieces with server.sendContent(), so no page needs a large String.
 */
#ifndef UITHEME_H
#define UITHEME_H

#ifndef UI_PRODUCT
#define UI_PRODUCT "eSensorDual32"
#endif

static const char UI_BASE_CSS[] PROGMEM = R"UIBASE(
:root{--bg:#f0f3ee;--surf:#fff;--ink:#14211b;--mut:#5a6a61;--line:#d2dad3;--board:#0d3a2e;--pick:#0d3a2e;--on:#d9341f;--amb:#e59a00;--focus:#1a6fd6;--hh:calc(76px + env(safe-area-inset-top,0px));color-scheme:light dark}
@media(prefers-color-scheme:dark){:root{--bg:#09130f;--surf:#102019;--ink:#e6eee9;--mut:#95a79c;--line:#243a2f;--board:#0a2a21;--pick:#2b7b5e;--on:#ff5a45;--amb:#ffb62e;--focus:#6aa9ff}}
*{box-sizing:border-box}
html{scroll-behavior:smooth}
body{margin:0;background:var(--bg);color:var(--ink);font:16px/1.45 system-ui,-apple-system,"Segoe UI",Roboto,"Helvetica Neue",sans-serif}
a{color:inherit}
.top{position:sticky;top:0;z-index:30;height:var(--hh);background:var(--board);color:#eaf3ee;display:flex;align-items:center;gap:10px;padding:env(safe-area-inset-top,0px) 20px 0}
.top .brand{flex:1;min-width:0}
.top b{display:block;font-size:20px;letter-spacing:-.01em;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
.top span{font-size:13px;opacity:.75}
.ghost{background:none;border:1px solid rgba(255,255,255,.35);color:inherit;border-radius:6px;padding:7px 12px;font:inherit;font-size:14px;text-decoration:none;cursor:pointer}
.ghost:hover{background:rgba(255,255,255,.1)}
.sh{border-bottom:2px solid var(--ink);padding-bottom:8px}
.sh.g{margin-top:30px}
.sh h2{font-size:26px;line-height:1.15;letter-spacing:-.015em;margin:0 0 4px}
.sh h3{font-size:15px;margin:0}
.lead{color:var(--mut);margin:0;max-width:62ch}
.lead a{text-decoration-thickness:1px}
:focus-visible{outline:2px solid var(--focus);outline-offset:2px}
.btn{display:inline-block;font:inherit;font-size:14px;font-weight:600;padding:8px 14px;border-radius:6px;border:1px solid var(--line);background:var(--surf);color:var(--ink);cursor:pointer;text-decoration:none;white-space:nowrap}
.btn:hover{border-color:var(--ink)}
.pill{display:inline-flex;align-items:center;gap:8px;font-size:14px;font-weight:600}
.pill::before{content:"";width:10px;height:10px;border-radius:50%;background:var(--amb)}
.pill.ok::before{background:#1f9d62}
.foot{color:var(--mut);font-size:13.5px;margin:18px 0 0}
@media(prefers-reduced-motion:reduce){*{transition:none!important;scroll-behavior:auto!important}}
)UIBASE";

static const char UI_PAGE_CSS[] PROGMEM = R"UIPAGE(
.top.nar{padding-left:max(20px,calc((100vw - 640px)/2));padding-right:max(20px,calc((100vw - 640px)/2))}
.top .ghost+.ghost{margin-left:0}
.wrap{max-width:680px;margin:0 auto;padding:0 20px 48px}
.hero{padding:30px 0 24px;border-bottom:2px solid var(--ink)}
.big{font-size:clamp(60px,19vw,104px);font-weight:700;line-height:1;letter-spacing:-.03em;font-variant-numeric:tabular-nums}
.big small{font-size:.36em;font-weight:600;color:var(--mut);margin-left:6px;letter-spacing:0}
.big .tc,.big .tc small{color:var(--tc)}
.cap{color:var(--mut);margin-top:8px}
.duo{display:grid;grid-template-columns:1fr 1fr;gap:20px 28px;padding:30px 0 24px;border-bottom:2px solid var(--ink)}
.duo>div{min-width:0;display:flex;flex-direction:column}
.duo .big{font-size:clamp(40px,11vw,76px)}
.duo .cap{display:flex;align-items:center;gap:8px;font-weight:600;color:var(--ink);margin-top:10px}
.duo .cap i,.sh h3 i.key{display:inline-block;flex:none;width:10px;height:10px;border-radius:50%;background:var(--c);border:1px solid var(--ink)}
.duo .range{margin-top:auto;padding-top:14px}
.led{background:#0d0a0a;border:1px solid #2b2323;border-radius:8px;padding:14px 14px 12px}
.led svg{display:block;width:100%;height:auto}
.led .s{fill:#ff3b1f;opacity:.1}
.led .s.on{opacity:1;filter:drop-shadow(0 0 3px rgba(255,59,31,.7))}
.sh h3 i.key{margin-right:8px}
.now{color:var(--mut);margin:14px 0 0}
@media(max-width:380px){.duo{grid-template-columns:1fr}}
.range{display:flex;align-items:center;gap:12px;margin-top:22px;font-size:14px;color:var(--mut);font-variant-numeric:tabular-nums}
.track{position:relative;flex:1;height:2px;background:var(--line)}
.track i{position:absolute;top:50%;width:14px;height:14px;margin:-7px 0 0 -7px;border-radius:50%;background:var(--c,var(--on));border:2px solid var(--ink)}
.rd{display:grid;grid-template-columns:minmax(0,1fr) auto;gap:2px 16px;align-items:baseline;padding:13px 0;border-bottom:1px solid var(--line)}
.rd .k{display:flex;align-items:center;gap:10px;font-weight:600}
.rd .k i{width:10px;height:10px;border-radius:50%;flex:none;background:var(--c);border:1px solid var(--ink)}
.rd .v{font-size:24px;font-weight:600;font-variant-numeric:tabular-nums;text-align:right}
.rd .v small{font-size:14px;color:var(--mut);font-weight:500;margin-left:3px}
.rd .s{grid-column:1;color:var(--mut);font-size:13.5px;padding-left:20px}
.kv{display:flex;justify-content:space-between;gap:20px;padding:10px 0;border-bottom:1px solid var(--line)}
.kv span{color:var(--mut)}
.kv b{font-weight:600;text-align:right;min-width:0;overflow-wrap:anywhere;font-variant-numeric:tabular-nums}
.pills{display:flex;flex-wrap:wrap;gap:8px 22px;padding:22px 0 4px}
.pill.n::before{background:var(--mut)}
.act{display:flex;align-items:center;gap:16px;padding:14px 0;border-bottom:1px solid var(--line);text-decoration:none;color:inherit}
.act span{flex:1;min-width:0}
.act b{display:block;font-weight:600}
.act small{display:block;color:var(--mut);font-size:13.5px;line-height:1.35}
.act:hover b{text-decoration:underline}
.btn.pri{background:var(--on);border-color:var(--on);color:#fff}
.panel{margin-top:28px;padding:20px 0;border-top:2px solid var(--ink);border-bottom:1px solid var(--line)}
.panel p{margin:0 0 16px;max-width:60ch;color:var(--mut)}
.panel form{display:flex;flex-wrap:wrap;gap:12px;align-items:center}
input[type=file]{font:inherit;flex:1;min-width:200px;max-width:100%;padding:8px;border:1px dashed var(--mut);border-radius:6px;background:var(--surf);color:inherit}
input[type=file]::file-selector-button{font:inherit;font-weight:600;margin-right:12px;padding:6px 12px;border-radius:6px;border:1px solid var(--line);background:var(--bg);color:var(--ink);cursor:pointer}
.hex{margin:16px 0 0;padding:14px;overflow-x:auto;background:var(--surf);border:1px solid var(--line);border-radius:6px;font:13px/1.5 ui-monospace,SFMono-Regular,Menlo,Consolas,monospace;color:var(--ink)}
.res{padding:34px 0 8px}
.res h2{margin:14px 0 6px;font-size:26px;line-height:1.15;letter-spacing:-.015em}
.res p{margin:0;color:var(--mut);max-width:60ch}
.res .btn{margin-top:24px}
.go{width:9px;height:9px;border-right:2px solid var(--mut);border-top:2px solid var(--mut);transform:rotate(45deg);flex:none;margin-right:4px}
.chartbox{padding:18px 0 12px;border-bottom:1px solid var(--line)}
.chhead{display:flex;justify-content:space-between;align-items:baseline;gap:12px;font-size:13.5px;color:var(--mut);margin-bottom:6px}
.chhead b{color:var(--ink);font-weight:600;font-size:15px;flex:none}
#chtip{font-variant-numeric:tabular-nums;white-space:pre-wrap;text-align:right}
#chart svg{display:block;width:100%;height:auto;touch-action:pan-y}
#chart .cg{stroke:var(--line);stroke-width:1}
#chart .ct{fill:var(--mut);font-size:11px;font-family:inherit}
#chart .cl{fill:none;stroke:var(--on);stroke-width:2;stroke-linejoin:round;stroke-linecap:round}
#chart .cd{fill:var(--on);stroke:var(--surf);stroke-width:1.5}
#chart .cc{stroke:var(--mut);stroke-width:1}
.chnone{color:var(--mut);font-size:13.5px;margin:10px 0}
.chleg{display:flex;flex-wrap:wrap;gap:4px 18px;font-size:12.5px;color:var(--mut);margin-top:4px}
.chleg i{display:inline-block;width:16px;height:0;border-top:3px solid var(--c,var(--on));border-radius:2px;vertical-align:middle;margin-right:6px}
)UIPAGE";

/* Page script: confirm links, and live values. Every 10 seconds it fetches /live (a few hundred bytes of JSON)
   and puts each value in the element with the same id, so the pages never reload. Keys ending in "pos" are the
   position of a range dot, in percent. Only runs on pages with a live value (id vnow0). */
static const char UI_JS[] PROGMEM = R"UIJS(
(function(){
Array.prototype.forEach.call(document.querySelectorAll('a[data-confirm]'),function(a){
a.addEventListener('click',function(e){if(!confirm(a.getAttribute('data-confirm')))e.preventDefault()})});
if(!(document.getElementById('vnow0')||document.getElementById('seg0'))||!window.fetch)return;
function g(){if(document.hidden){setTimeout(g,10000);return}
fetch('/live',{cache:'no-store'}).then(function(r){return r.json()}).then(function(d){
for(var k in d){var e=document.getElementById(k),v=d[k];if(!e||v==null||v==='')continue;
if(/pos\d*$/.test(k))e.style.left=v+'%';
else if(/^seg\d$/.test(k)){var p=e.querySelectorAll('.s');for(var i=0;i<p.length;i++)
p[i].classList.toggle('on',(parseInt(v.substr((i>>3)*2,2),16)>>(i&7)&1)===1);e.setAttribute('aria-label',d['vnow'+k.slice(3)]+' \u00b0C')}
else e.textContent=v}})
.catch(function(){}).then(function(){setTimeout(g,10000)})}
setTimeout(g,10000);
document.addEventListener('visibilitychange',function(){if(!document.hidden)g()});
})();
)UIJS";

static String SEsc(const char* s)
{
	String o;
	o.reserve(strlen(s) + 8);
	for (; *s; s++) {
		switch (*s) {
		case '&': o += F("&amp;"); break;
		case '<': o += F("&lt;"); break;
		case '>': o += F("&gt;"); break;
		case '"': o += F("&quot;"); break;
		default:  o += *s;
		}
	}
	return o;
}

/*
 * Speed notes (as in eSensor32)
 * - Output is collected in webString and only sent once about one TCP packet (UI_CHUNK bytes) is ready.
 *   Many tiny chunks were the main cause of slow pages: each one is three socket writes.
 * - Nagle is switched off on every web reply (UiBeginReply), so small writes never wait 200 ms for an ACK.
 * - Styles and scripts are served once as separate files (/ui.css, /setup.css, /setup.js, /hist.js) that the
 *   browser keeps in its cache. The ?v= token is a CRC of their content, so a firmware with changed
 *   styles is picked up straight away.
 * - The main and temperature pages update their numbers from /live instead of reloading.
 */
#define UI_CHUNK 1400

static char uiRev[12] = "0";

/* Sends webString when about one packet is ready. force = send whatever there is (end of a page). */
static void SFlush(bool force = false)
{
	if (webString.length() == 0) return;
	if (!force && webString.length() < UI_CHUNK) return;
	server.sendContent(webString);
	webString.clear();
}

/* Turn off Nagle for the current client, so a reply goes out at once. */
static void UiNoDelay(void)
{
	server.client().setNoDelay(true);
}

/* Starts a streamed (chunked) HTML reply. */
static void UiBeginReply(void)
{
	UiNoDelay();
	server.setContentLength(CONTENT_LENGTH_UNKNOWN);
	server.send(200, "text/html", "");
	webString.clear();
	webString.reserve(UI_CHUNK + 600);
}

/* Sends one or two flash strings as a file that the browser may cache for a year (the URL carries a ?v= token). */
static void UiSendStatic(const char* type, const char* a, const char* b = nullptr)
{
	size_t la = strlen(a);
	size_t lb = b ? strlen(b) : 0;
	UiNoDelay();
	server.sendHeader(F("Cache-Control"), F("public, max-age=31536000, immutable"));
	server.setContentLength(la + lb);
	server.send(200, type, "");
	server.sendContent(a, la);
	if (b) server.sendContent(b, lb);
}

/* Only accept #rrggbb so a stored colour can never break out of a style attribute. */
static String UiColor(const char* c)
{
	if (strlen(c) == 7 && c[0] == '#') {
		bool ok = true;
		for (int i = 1; i < 7; i++) if (!isxdigit((unsigned char)c[i])) ok = false;
		if (ok) return String(c);
	}
	return String("#808080");
}

/* Starts a streamed info page: headers, the cached style sheet and the opening <body>.
   refresh = seconds, 0 for none; only used when JavaScript is off (otherwise /live updates the values). */
static void UiPageStart(const char* title, int refresh)
{
	UiBeginReply();
	webString += F("<!doctype html><html lang=\"en\"><head><meta charset=\"utf-8\">"
		"<meta name=\"viewport\" content=\"width=device-width,initial-scale=1,viewport-fit=cover\">"
		"<meta name=\"color-scheme\" content=\"light dark\">");
	if (refresh > 0) {
		webString += F("<noscript><meta http-equiv=\"refresh\" content=\"");
		webString += String(refresh);
		webString += F("\"></noscript>");
	}
	webString += F("<link rel=\"icon\" href=\"http://logo.woeper.be/oxo.png\">"
		"<link rel=\"apple-touch-icon\" href=\"http://logo.woeper.be/oxo.png\"><title>");
	webString += SEsc(title);
	webString += F("</title><link rel=\"stylesheet\" href=\"/ui.css?v=");
	webString += uiRev;
	webString += F("\"></head><body>");
}

/* The green header band. actions is raw HTML for extra buttons. close adds the Close / Menu button. */
static void UiTopBar(const char* name, const char* sub, const char* actions, bool close)
{
	webString += F("<header class=\"top nar\"><div class=\"brand\"><b>");
	webString += SEsc(name);
	webString += F("</b><span>");
	webString += sub;
	webString += F("</span></div>");
	if (actions) webString += actions;
	if (close) webString += F("<a class=\"ghost\" href=\"/\">Menu</a>");
	webString += F("</header><main class=\"wrap\">");
	SFlush();
}

static void UiPageEnd(void)
{
	webString += F("<p class=\"foot\">");
	webString += UI_PRODUCT;
	webString += ' ';
	webString += String(MAJOR_VERSION) + "." + String(MINOR_VERSION) + "." + String(PATCH_VERSION);
	webString += F(" (c) WOEPER</p></main><script>");
	webString += UI_JS;
	webString += F("</script></body></html>");
	SFlush(true);
	server.sendContent("");
}

#endif
