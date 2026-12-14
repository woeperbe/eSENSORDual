/*
 * SetupPage.h
 * One page setup screen for eSensorDual32.
 *
 * Served on /config. Saves through the existing /setup handler, so every
 * field name below is one that handler already understands.
 * The page is streamed section by section, so it never needs more than a
 * few KB of heap at a time.
 */
#ifndef SETUPPAGE_H
#define SETUPPAGE_H

#include "UiTheme.h"

/******************************************************************************************************
** STATIC PARTS (flash only) **************************************************************************
*******************************************************************************************************
*/
static const char SETUP_CSS[] PROGMEM = R"SETUPCSS(
body{padding-bottom:90px}
.shell{max-width:1000px;margin:0 auto;padding:0 20px;display:grid;grid-template-columns:200px minmax(0,1fr);gap:40px}
nav{position:sticky;top:var(--hh);align-self:start;padding:28px 0;display:flex;flex-direction:column}
nav a{padding:6px 12px;border-left:3px solid var(--line);text-decoration:none;color:var(--mut);font-size:15px}
nav a:hover{color:var(--ink)}
nav a.on{border-color:var(--on);color:var(--ink);font-weight:600}
#f{min-width:0;padding-bottom:40px}
section{padding-top:32px;scroll-margin-top:calc(var(--hh) + 12px)}
.row{display:grid;grid-template-columns:minmax(0,1fr) minmax(150px,280px);gap:6px 24px;align-items:center;padding:12px 0;border-bottom:1px solid var(--line);transition:opacity .15s}
.row.inl{grid-template-columns:minmax(0,1fr) auto}
.row.dim{opacity:.5}
.lab{display:block}
.lab b{display:block;font-weight:600}
.lab small{display:block;color:var(--mut);font-size:13.5px;line-height:1.35;margin-top:1px}
.row.sub .lab{padding-left:16px;margin-left:4px;border-left:2px solid var(--line)}
.ctl{display:flex;align-items:center;gap:8px;justify-content:flex-end;min-width:0}
.ctl>*{min-width:0}
.u{color:var(--mut);font-size:14px;white-space:nowrap;display:inline-block;min-width:24px}
input[type=text],input[type=number],input[type=password],select,textarea{font:inherit;width:100%;padding:9px 10px;border:1px solid var(--line);border-radius:6px;background:var(--surf);color:inherit}
input[type=number]{max-width:130px}
input.mono{font-family:ui-monospace,SFMono-Regular,Menlo,Consolas,monospace;font-size:14px}
textarea{min-height:84px;resize:vertical}
.sw{position:relative;display:inline-block;width:46px;height:26px;flex:none}
.sw input{position:absolute;inset:0;width:100%;height:100%;margin:0;opacity:0;cursor:pointer;z-index:1}
.sw i{position:absolute;inset:0;border-radius:13px;background:var(--line);transition:background .15s}
.sw i::after{content:"";position:absolute;top:3px;left:3px;width:20px;height:20px;border-radius:50%;background:#fff;box-shadow:0 1px 2px rgba(0,0,0,.35);transition:transform .15s}
.sw input:checked+i{background:var(--on)}
.sw input:checked+i::after{transform:translateX(20px)}
.sw input:focus-visible+i{outline:2px solid var(--focus);outline-offset:2px}
.seg{display:inline-flex;border:1px solid var(--line);border-radius:6px;overflow:hidden;background:var(--surf)}
.seg label{position:relative;display:block}
.seg input{position:absolute;inset:0;width:100%;height:100%;margin:0;opacity:0;cursor:pointer}
.seg span{display:block;padding:7px 14px;font-size:14px;font-weight:600;color:var(--mut)}
.seg input:checked+span{background:var(--pick);color:#fff}
.seg input:focus-visible+span{outline:2px solid var(--focus);outline-offset:-2px}
.btn.eye{padding:8px 10px;font-weight:500}
.blk{padding:14px 0;border-bottom:1px solid var(--line)}
.blk b{font-weight:600}
.blk small{display:block;color:var(--mut);font-size:13.5px;margin-top:1px}
.cc{text-align:right;color:var(--mut);font-size:13px;margin-top:4px}
.pal{display:grid;grid-template-columns:repeat(auto-fill,minmax(130px,1fr));gap:18px 14px;padding:16px 0;align-items:start}
.pal label{display:flex;flex-direction:column;gap:6px;font-size:13.5px;color:var(--mut)}
input[type=color]{width:100%;height:42px;padding:2px;border:1px solid var(--line);border-radius:6px;background:var(--surf);cursor:pointer}
#bar{position:fixed;left:0;right:0;bottom:0;z-index:20;background:var(--board);color:#eaf3ee;display:flex;flex-wrap:wrap;align-items:center;justify-content:center;gap:12px 14px;padding:12px 20px calc(12px + env(safe-area-inset-bottom));transform:translateY(120%);transition:transform .2s}
#bar.show{transform:none}
#bar .msg{display:flex;align-items:center;gap:8px;font-weight:600}
#bar .msg::before{content:"";width:10px;height:10px;border-radius:50%;background:var(--amb)}
#bar .btn{background:none;color:inherit;border-color:rgba(255,255,255,.4)}
#bar .btn.pri{background:var(--on);border-color:var(--on);color:#fff}
#toast{position:fixed;top:calc(var(--hh) + 10px);left:50%;transform:translate(-50%,-160%);background:var(--ink);color:var(--bg);padding:10px 16px;border-radius:8px;z-index:30;opacity:0;visibility:hidden;transition:transform .2s,opacity .2s,visibility .2s;font-weight:600;max-width:90vw}
#toast.show{transform:translate(-50%,0);opacity:1;visibility:visible}
#toast.err{background:var(--on);color:#fff}
#wait{position:fixed;inset:0;background:var(--bg);display:none;place-items:center;text-align:center;z-index:40;padding:24px}
#wait.show{display:grid}
@media(max-width:860px){
.shell{display:block;padding:0}
nav{flex-direction:row;overflow-x:auto;padding:0 10px;background:var(--bg);border-bottom:1px solid var(--line);z-index:10;scrollbar-width:none}
nav a{border-left:0;border-bottom:3px solid transparent;white-space:nowrap;padding:13px 10px}
nav a.on{border-bottom-color:var(--on)}
#f{padding:0 16px 40px}
section{scroll-margin-top:calc(var(--hh) + 52px)}
}
@media(max-width:560px){
.row{grid-template-columns:1fr}
.row.inl{grid-template-columns:minmax(0,1fr) auto}
.ctl{justify-content:flex-start}
input[type=number]{max-width:none}
}
)SETUPCSS";

static const char SETUP_NAV[] PROGMEM = R"SETUPNAV(
<nav id="nav" aria-label="Setup sections">
<a href="#device">Device</a>
<a href="#sensors">Sensors</a>
<a href="#time">Time</a>
<a href="#logging">Logging &amp; backup</a>
<a href="#infopage">Info page</a>
<a href="#system">Updates &amp; restart</a>
</nav>
)SETUPNAV";

static const char SETUP_TAIL[] PROGMEM = R"SETUPTAIL(
<div id="bar" role="region" aria-label="Unsaved changes">
<span class="msg" id="cnt" aria-live="polite">0 changes not saved</span>
<button type="button" class="btn" id="discard">Discard</button>
<button type="submit" form="f" class="btn pri">Save changes</button>
</div>
<div id="toast" role="status"></div>
<div id="wait"><div><h2>Restarting the clock</h2><p class="lead">This page reloads when the clock is back.</p></div></div>
<noscript><style>#bar{transform:none}</style></noscript>
)SETUPTAIL";

/* Served as /setup.js and kept in the browser cache. */
static const char SETUP_JS[] PROGMEM = R"SETUPJS(
(function(){
var $=function(s,r){return(r||document).querySelector(s)},$$=function(s,r){return Array.prototype.slice.call((r||document).querySelectorAll(s))};
var f=$('#f'),bar=$('#bar'),cnt=$('#cnt'),tl=$('#toast'),base={},busy=false,tt;
var H={'Content-Type':'application/x-www-form-urlencoded'};
function snap(){var m={};new FormData(f).forEach(function(v,k){m[k]=v});return m}
function changed(){var n=0,c=snap(),k;for(k in c)if(c[k]!==base[k])n++;return n}
function deps(){
$$('[data-if]').forEach(function(r){var c=$('input[type=checkbox][name="'+r.getAttribute('data-if')+'"]',f);r.classList.toggle('dim',!!c&&!c.checked)});
$$('[data-ifnot]').forEach(function(r){var c=$('input[type=checkbox][name="'+r.getAttribute('data-ifnot')+'"]',f);r.classList.toggle('dim',!!c&&c.checked)})}
function update(){var n=changed();bar.classList.toggle('show',n>0);cnt.textContent=n+(n==1?' change':' changes')+' not saved';deps()}
function toast(t,err){tl.textContent=t;tl.className='show'+(err?' err':'');clearTimeout(tt);tt=setTimeout(function(){tl.className=''},err?5000:2200)}
function save(){
if(busy)return Promise.resolve(false);busy=true;
return fetch('/setup?ajax=1',{method:'POST',headers:H,body:new URLSearchParams(new FormData(f)).toString()})
.then(function(r){if(!r.ok)throw 0;base=snap();update();toast('Saved');busy=false;return true})
.catch(function(){busy=false;toast('Could not save. Check that the clock is reachable.',1);return false})}
f.addEventListener('input',update);f.addEventListener('change',update);
f.addEventListener('submit',function(e){e.preventDefault();save()});
$('#discard').addEventListener('click',function(){f.reset();update()});
document.addEventListener('keydown',function(e){if((e.ctrlKey||e.metaKey)&&e.key=='s'){e.preventDefault();if(changed())save()}});
window.addEventListener('beforeunload',function(e){if(changed()){e.preventDefault();e.returnValue=''}});
$$('.eye').forEach(function(b){b.addEventListener('click',function(){var i=b.previousElementSibling,h=i.type=='password';i.type=h?'text':'password';b.textContent=h?'Hide':'Show'})});
function poll(){fetch('/live',{cache:'no-store'}).then(function(r){if(r.ok)location.reload();else setTimeout(poll,2000)}).catch(function(){setTimeout(poll,2000)})}
$('#restart').addEventListener('click',function(){
if(!confirm('Restart the sensor now? It is offline for about 15 seconds.'))return;
function go(){$('#wait').classList.add('show');fetch('/setup?ajax=1',{method:'POST',headers:H,body:'reboot=1'}).catch(function(){});setTimeout(poll,9000)}
if(changed())save().then(function(ok){if(ok)go()});else go()});
var links=$$('#nav a');
if('IntersectionObserver' in window){
var io=new IntersectionObserver(function(es){es.forEach(function(e){if(!e.isIntersecting)return;
links.forEach(function(a){var on=a.getAttribute('href')=='#'+e.target.id;a.classList.toggle('on',on);
if(on&&a.scrollIntoView&&getComputedStyle(a.parentNode).flexDirection=='row')a.scrollIntoView({inline:'center',block:'nearest'})})})},{rootMargin:'-20% 0px -70% 0px'});
$$('section').forEach(function(s){io.observe(s)})}
base=snap();update();
})();
)SETUPJS";

/******************************************************************************************************
** HTML BUILDING BLOCKS *******************************************************************************
*******************************************************************************************************
*/
static void SOpen(const char* id, const char* title, const char* lead)
{
	webString += F("<section id=\"");
	webString += id;
	webString += F("\"><div class=\"sh\"><h2>");
	webString += title;
	webString += F("</h2>");
	if (lead && *lead) {
		webString += F("<p class=\"lead\">");
		webString += lead;
		webString += F("</p>");
	}
	webString += F("</div>");
}

static void SClose(void)
{
	webString += F("</section>");
	SFlush();
}

static void SGroup(const char* title)
{
	webString += F("<div class=\"sh g\"><h3>");
	webString += title;
	webString += F("</h3></div>");
}

/* dep: name of a switch this row depends on. Prefix with ! to dim the row when that switch is ON. */
static void SRow(const char* label, const char* hint, const char* forid, const char* dep, bool inl)
{
	webString += F("<div class=\"row");
	if (inl) webString += F(" inl");
	if (dep) webString += F(" sub");
	webString += '"';
	if (dep) {
		bool neg = (dep[0] == '!');
		webString += neg ? F(" data-ifnot=\"") : F(" data-if=\"");
		webString += (neg ? dep + 1 : dep);
		webString += '"';
	}
	webString += F("><label class=\"lab\"");
	if (forid) {
		webString += F(" for=\"");
		webString += forid;
		webString += '"';
	}
	webString += F("><b>");
	webString += label;
	webString += F("</b>");
	if (hint && *hint) {
		webString += F("<small>");
		webString += hint;
		webString += F("</small>");
	}
	webString += F("</label><div class=\"ctl\">");
}

static void SEnd(void)
{
	webString += F("</div></div>");
}

static void RSwitch(const char* label, const char* hint, const char* name, int v, const char* dep = nullptr)
{
	SRow(label, hint, name, dep, true);
	webString += F("<input type=\"hidden\" name=\"");
	webString += name;
	webString += F("\" value=\"0\"><span class=\"sw\"><input type=\"checkbox\" id=\"");
	webString += name;
	webString += F("\" name=\"");
	webString += name;
	webString += F("\" value=\"1\"");
	if (v) webString += F(" checked");
	webString += F("><i></i></span>");
	SEnd();
}

static void RSeg(const char* label, const char* hint, const char* name, int v, const char* on, const char* off, const char* dep = nullptr, bool offFirst = false)
{
	String a, b;
	a = F("<label><input type=\"radio\" name=\"");
	a += name;
	a += F("\" value=\"1\"");
	if (v) a += F(" checked");
	a += F("><span>");
	a += on;
	a += F("</span></label>");
	b = F("<label><input type=\"radio\" name=\"");
	b += name;
	b += F("\" value=\"0\"");
	if (!v) b += F(" checked");
	b += F("><span>");
	b += off;
	b += F("</span></label>");
	SRow(label, hint, nullptr, dep, true);
	webString += F("<span class=\"seg\" role=\"radiogroup\" aria-label=\"");
	webString += label;
	webString += F("\">");
	webString += offFirst ? b : a;
	webString += offFirst ? a : b;
	webString += F("</span>");
	SEnd();
}

/* kind: 0 text, 1 monospace (URLs, keys), 2 password, 3 decimal */
static void RText(const char* label, const char* hint, const char* name, const char* val, int maxlen, int kind = 0, const char* dep = nullptr)
{
	SRow(label, hint, name, dep, false);
	webString += F("<input type=\"");
	webString += (kind == 2) ? F("password") : F("text");
	webString += F("\" id=\"");
	webString += name;
	webString += F("\" name=\"");
	webString += name;
	webString += F("\" maxlength=\"");
	webString += String(maxlen);
	webString += F("\" value=\"");
	webString += SEsc(val);
	webString += F("\" autocomplete=\"off\" spellcheck=\"false\"");
	if (kind == 1 || kind == 2) webString += F(" class=\"mono\"");
	if (kind == 3) webString += F(" inputmode=\"decimal\"");
	webString += '>';
	if (kind == 2) webString += F("<button type=\"button\" class=\"btn eye\">Show</button>");
	SEnd();
}

static void RNum(const char* label, const char* hint, const char* name, const String& val, const char* mn, const char* mx, const char* step, const char* unit, const char* dep = nullptr)
{
	SRow(label, hint, name, dep, false);
	webString += F("<input type=\"number\" id=\"");
	webString += name;
	webString += F("\" name=\"");
	webString += name;
	webString += F("\" value=\"");
	webString += val;
	webString += F("\" min=\"");
	webString += mn;
	webString += F("\" max=\"");
	webString += mx;
	webString += F("\" step=\"");
	webString += step;
	webString += F("\">");
	webString += F("<span class=\"u\">");
	if (unit) webString += unit;
	webString += F("</span>");
	SEnd();
}

static void RSelOpen(const char* label, const char* hint, const char* name, const char* dep = nullptr)
{
	SRow(label, hint, name, dep, false);
	webString += F("<select id=\"");
	webString += name;
	webString += F("\" name=\"");
	webString += name;
	webString += F("\">");
}

static void SOpt(int value, const char* text, bool selected)
{
	webString += F("<option value=\"");
	webString += String(value);
	webString += '"';
	if (selected) webString += F(" selected");
	webString += '>';
	webString += text;
	webString += F("</option>");
}

static void RSelClose(void)
{
	webString += F("</select>");
	SEnd();
}

static void RSelNum(const char* label, const char* hint, const char* name, int v, int a, int b, const char* dep = nullptr)
{
	RSelOpen(label, hint, name, dep);
	for (int j = a; j <= b; j++) SOpt(j, String(j).c_str(), j == v);
	RSelClose();
}

/******************************************************************************************************
** SETUP PAGE *****************************************************************************************
*******************************************************************************************************
*/
static void SendSetupPage(void)
{
	char buf[16];

	UiBeginReply();

	/* ---- head, header, navigation ---- */
	webString += F("<!doctype html><html lang=\"en\"><head><meta charset=\"utf-8\">"
		"<meta name=\"viewport\" content=\"width=device-width,initial-scale=1,viewport-fit=cover\">"
		"<meta name=\"color-scheme\" content=\"light dark\">"
		"<link rel=\"icon\" href=\"http://logo.woeper.be/oxo.png\"><title>");
	webString += SEsc(EEP.description);
	webString += F(" setup</title><link rel=\"stylesheet\" href=\"/setup.css?v=");
	webString += uiRev;
	webString += F("\"></head><body><header class=\"top\"><div class=\"brand\"><b>");
	webString += SEsc(EEP.description);
	webString += F("</b><span>Setup for ");
	webString += UI_PRODUCT;
	webString += ' ';
	webString += String(MAJOR_VERSION) + "." + String(MINOR_VERSION) + "." + String(PATCH_VERSION);
	webString += F("</span></div><a class=\"ghost\" href=\"/status\">Status</a>"
		"<a class=\"ghost\" href=\"/\">Menu</a></header><div class=\"shell\">");
	webString += SETUP_NAV;
	webString += F("<form id=\"f\" method=\"post\" action=\"/setup\" autocomplete=\"off\">");

	/* ---- Device ---- */
	SOpen("device", "Device", "The names of this device and its two sensors, and what it does at startup.");
	RText("Device name", "Shown at the top of every page.", "title", EEP.description, 40);
	RText("Sensor 0 name", "The sensor on the short cable.", "sensorname0", EEP.sensorname[0], 40);
	RText("Sensor 1 name", "The sensor on the long cable.", "sensorname1", EEP.sensorname[1], 40);
	RSelOpen("Language", "Day and month names on the info page.", "language");
	SOpt(1, "English", EEP.language == 1);
	SOpt(3, "French", EEP.language == 3);
	SOpt(2, "Dutch", EEP.language == 2);
	RSelClose();
	RSwitch("Forget Wi-Fi on next restart", "The device then opens its own setup network so you can choose a new one.", "resetwifi", EEP.resetwifi);
	SClose();

	/* ---- Sensors ---- */
	String n0 = String("Sensor 0") + (EEP.sensorname[0][0] ? String(", ") + EEP.sensorname[0] : String(""));
	String n1 = String("Sensor 1") + (EEP.sensorname[1][0] ? String(", ") + EEP.sensorname[1] : String(""));
	String d0 = (EEP.sensorname[0][0]) ? SEsc(EEP.sensorname[0]) : String("Sensor 0");
	String d1 = (EEP.sensorname[1][0]) ? SEsc(EEP.sensorname[1]) : String("Sensor 1");
	SOpen("sensors", "Sensors", "How this device behaves on your network and how the two readings are corrected.");
	SGroup("This device");
	RSwitch("Active outside sensor", nullptr, "activesensor", EEP.activesensor);
	RSwitch("Swap the two sensor modules", "Use this if the readings are connected the wrong way round.", "sensorswap", EEP.sensorswap);
	RSeg("Default sensor for eClocks", "The sensor that eClocks use when they ask this device for a temperature.", "defaultsensor", EEP.defaultsensor, d1.c_str(), d0.c_str(), nullptr, true);
	RNum("Secure connections port", "Applies after a restart.", "secureport", String(EEP.secureport), "0", "65535", "1", "");
	RSwitch("Reset minimum and maximum every 24 hours", "The values are saved to SQL first.", "autoresetmm", EEP.autoresetmm);
	SGroup("Corrections");
	RNum(SEsc(n0.c_str()).c_str(), "Added to the reading. Use a negative number to subtract.", "tmpcor0", String(EEP.cor_tmp[0], 1), "-20", "20", "0.1", "\xC2\xB0""C");
	RNum(SEsc(n1.c_str()).c_str(), "Added to the reading. Use a negative number to subtract.", "tmpcor1", String(EEP.cor_tmp[1], 1), "-20", "20", "0.1", "\xC2\xB0""C");
	SClose();

	/* ---- Time ---- */
	SOpen("time", "Time", "Used to keep the time and to stamp the minimum and maximum.");
	RText("Time server", "NTP server name.", "ntp", EEP.ntpserver, 40, 1);
	RText("Time zone", "Standard time zone string, for example CET-1CEST,M3.5.0,M10.5.0/3.", "tz", EEP.timezone, 40, 1);
	SClose();

	/* ---- Logging & backup ---- */
	SOpen("logging", "Logging & backup", "Send readings to an SQL server and keep a copy of your settings in the cloud.");
	SGroup("SQL server");
	RSwitch("Write readings to SQL", nullptr, "sqlactive", EEP.sqlactive);
	RText("Server", nullptr, "sqlserver", EEP.sqlserver, 40, 1, "sqlactive");
	RText("User", nullptr, "sqluser", EEP.sqluser, 40, 1, "sqlactive");
	RText("Password", nullptr, "sqlpswd", EEP.sqlpswd, 40, 2, "sqlactive");
	SGroup("SQL tables");
	RText("Sensor 0, readings", nullptr, "sqltable0", EEP.sqltable[0], 40, 1, "sqlactive");
	RText("Sensor 0, minimum and maximum per day", nullptr, "sqltableM0", EEP.sqltableM[0], 40, 1, "sqlactive");
	RText("Sensor 1, readings", nullptr, "sqltable1", EEP.sqltable[1], 40, 1, "sqlactive");
	RText("Sensor 1, minimum and maximum per day", nullptr, "sqltableM1", EEP.sqltableM[1], 40, 1, "sqlactive");
	SGroup("Cloud backup (FTP)");
	RText("Server", nullptr, "ftpserver", EEP.ftpserver, 40, 1);
	RText("User", nullptr, "ftpuser", EEP.ftpuser, 40, 1);
	RText("Password", nullptr, "ftppswd", EEP.ftppswd, 40, 2);
	SRow("Back up and restore", "Local file or cloud copy.", nullptr, nullptr, false);
	webString += F("<a class=\"btn\" href=\"/maintenance\">Open backup page</a>");
	SEnd();
	SClose();

	/* ---- Info page ---- */
	SOpen("infopage", "Info page", "What the temperature page shows, and in which colours. The two chart colours are the lines of the 24 hour chart.");
	RSwitch("Show times", "The current time, and when the minimum and maximum happened.", "showtimeinhtml", EEP.showtimeinhtml);
	webString += F("<div class=\"pal\">");
	static const char* const PAL[6] = { "Chart, ", "Chart, ", "Temperature now", "Minimum", "Maximum", "Sensor names" };
	static const uint8_t ORDER[6] = { 2, 3, 4, 5, 0, 1 };		// 0 and 1 are the two lines of the 24 hour chart
	for (int o = 0; o < 6; o++) {
		int c = ORDER[o];
		webString += F("<label><input type=\"color\" name=\"hcolor");
		webString += String(c);
		webString += F("\" value=\"");
		webString += SEsc(EEP.htmlcolors[c]);
		webString += F("\"><span>");
		webString += PAL[c];
		if (c == 0) webString += d0;
		if (c == 1) webString += d1;
		webString += F("</span></label>");
	}
	webString += F("</div>");
	SClose();

	/* ---- Updates & restart ---- */
	SOpen("system", "Updates & restart", nullptr);
	RSwitch("Install firmware updates automatically", nullptr, "updateenable", EEP.updateenable);
	RSwitch("Check for an update now", "One time only.", "forceupdate", EEP.forceupdate);
	SRow("Restart the device", "Unsaved changes are saved first.", nullptr, nullptr, true);
	webString += F("<button type=\"button\" class=\"btn\" id=\"restart\">Restart</button>");
	SEnd();
	webString += F("<p class=\"foot\">Firmware ");
	webString += String(MAJOR_VERSION) + "." + String(MINOR_VERSION) + "." + String(PATCH_VERSION);
	webString += F(", built ");
	webString += F(__DATE__);
	webString += F("</p>");
	SClose();

	webString += F("</form></div>");
	webString += SETUP_TAIL;
	webString += F("<script src=\"/setup.js?v=");
	webString += uiRev;
	webString += F("\"></script></body></html>");
	SFlush(true);
	server.sendContent("");
}

/******************************************************************************************************
** STATIC FILES (cached by the browser) ***************************************************************
*******************************************************************************************************
* Call once in setup(), after the web server is created. Registers /ui.css, /setup.css, /setup.js and
* /favicon.ico, and computes the ?v= token from the content so a changed style is never served stale.
*/
static void UiRegisterAssets(void)
{
	uint32_t crc = 0;
	crc = esp_crc32_le(crc, (const uint8_t*)UI_BASE_CSS, strlen(UI_BASE_CSS));
	crc = esp_crc32_le(crc, (const uint8_t*)UI_PAGE_CSS, strlen(UI_PAGE_CSS));
	crc = esp_crc32_le(crc, (const uint8_t*)SETUP_CSS, strlen(SETUP_CSS));
	crc = esp_crc32_le(crc, (const uint8_t*)SETUP_JS, strlen(SETUP_JS));
	snprintf(uiRev, sizeof(uiRev), "%08lx", (unsigned long)crc);

	server.on("/ui.css", HTTP_GET, []() { UiSendStatic("text/css", UI_BASE_CSS, UI_PAGE_CSS); });
	server.on("/setup.css", HTTP_GET, []() { UiSendStatic("text/css", UI_BASE_CSS, SETUP_CSS); });
	server.on("/setup.js", HTTP_GET, []() { UiSendStatic("application/javascript", SETUP_JS); });
	server.on("/favicon.ico", HTTP_GET, []() {
		UiNoDelay();
		server.sendHeader(F("Cache-Control"), F("public, max-age=604800"));
		server.send(204);
	});
}

#endif
