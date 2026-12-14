/*
 * History.h
 * The last 24 hours of both temperatures, kept in RAM and saved to LittleFS (/hist2.bin), for the chart on the main
 * page and the temperature page. Both sensors share one chart, each in its own colour.
 *
 * - One value per 5 minute slot and per sensor: the average of all readings in that slot (a reading comes every 20 s).
 * - 288 slots = 24 hours, stored as tenths of a degree in int16: 2 x 576 bytes of RAM.
 * - Saved every 30 minutes and before a planned restart or update (HistSave), and read back at boot,
 *   so the chart survives restarts. Slots the sensor was off for stay empty (a gap in the line).
 * - Where it is stored:
 *     LittleFS /hist2.bin   normally (version 3.3 and later)
 *     NVS "hist"/"data"     versions 3.2.x kept it there. At the first boot with LittleFS the NVS copy is moved to
 *                           /hist2.bin automatically, checked, and only then removed from NVS.
 *                           If LittleFS cannot be mounted (no file system partition), NVS stays in use.
 *   Both hold the same 1164 bytes: header + both series (HistBlob). /fs (FsBackup.h) exports and imports the file.
 * - /hist returns the data as JSON, /hist.js is the chart script (cached by the browser).
 * - The line colours are Setup > Info page > "Chart, sensor 0" and "Chart, sensor 1" (htmlcolors[0] and [1]).
 *
 * Needs UiTheme.h (server, UiNoDelay, UiSendStatic) and TimeLib (now, timeStatus).
 */
#ifndef HISTORY_H
#define HISTORY_H

#include <LittleFS.h>
#include <Preferences.h>
#include <nvs.h>

#define HIST_STEP		300					// seconds per slot
#define HIST_N			288					// slots kept (24 h)
#define HIST_S			2					// series (sensors)
#define HIST_NONE		INT16_MIN			// empty slot
#define HIST_FILE		"/hist2.bin"			// LittleFS file
#define HIST_NS			"hist"				// NVS namespace (3.2.x, and the fallback without LittleFS)
#define HIST_KEY		"data"				// one blob: header + both series
#define HIST_MAGIC		0x48535432UL		// "HST2"
#define HIST_SAVE_EVERY	6					// save every 6 slots (30 minutes)

static int16_t	histT[HIST_S][HIST_N];
static uint32_t	histLast = 0;				// number of the newest stored slot (local time / HIST_STEP), 0 = none
static uint32_t	histCur = 0;				// slot being averaged now
static float	histSum[HIST_S] = { 0, 0 };
static uint16_t	histCnt = 0;
static uint8_t	histUnsaved = 0;
static bool		histFs = false;				// LittleFS mounted: the history is stored in /hist2.bin
static bool		histNvs = false;			// NVS namespace opened (moving the 3.2.x copy, or the fallback)
static Preferences	histPrefs;
static char		histRev[12] = "0";

struct HistHeader {
	uint32_t magic;
	uint16_t step;
	uint16_t n;
	uint32_t last;
};

/******************************************************************************************************
** DEBUG OUTPUT ***************************************************************************************
*******************************************************************************************************
* Everything below prints to the console (serial and telnet) with the prefix "History:", only while
* debug is on (always during boot, and while a telnet client is connected).
*/

/* Local time of the start of a slot, as dd/mm hh:mm. */
static const char* HistSlotTime(uint32_t slot)
{
	static char b[24];
	if (slot == 0) return "none";
	time_t t = (time_t)slot * HIST_STEP;
	snprintf(b, sizeof(b), "%02d/%02d %02d:%02d", day(t), month(t), hour(t), minute(t));
	return b;
}

/* Number of filled slots of one sensor. */
static int HistFilled(int k)
{
	int c = 0;
	for (int i = 0; i < HIST_N; i++) if (histT[k][i] != HIST_NONE) c++;
	return c;
}

/* Where the history is stored and how full that is: LittleFS with its files, or NVS (fallback). */
static void HistLogFs(const char* when)
{
	if (!debug) return;
	if (histFs) {
		TELNET.printf("History: %s: LittleFS %u of %u bytes used, %u free\r\n", when,
			(unsigned)LittleFS.usedBytes(), (unsigned)LittleFS.totalBytes(), (unsigned)(LittleFS.totalBytes() - LittleFS.usedBytes()));
		File root = LittleFS.open("/");
		int n = 0;
		if (root && root.isDirectory()) {
			for (File f = root.openNextFile(); f; f = root.openNextFile()) {
				TELNET.printf("History:   %-20s %7u bytes\r\n", f.name(), (unsigned)f.size());
				f.close();
				n++;
			}
			root.close();
		}
		if (n == 0) TELNET.println(F("History:   (no files)"));
	}
	else if (histNvs) {
		nvs_stats_t st;
		if (nvs_get_stats(NULL, &st) == ESP_OK)
			TELNET.printf("History: %s: no LittleFS, using NVS: %u of %u entries used, %u free\r\n", when,
				(unsigned)st.used_entries, (unsigned)st.total_entries, (unsigned)st.free_entries);
	}
	else TELNET.printf("History: %s: no LittleFS and no NVS, history in RAM only\r\n", when);
}

/* What is in memory now: newest slot and how many slots each sensor has. */
static void HistLogState(const char* when)
{
	if (!debug) return;
	TELNET.printf("History: %s: newest slot %s, sensor 0 %d/%d slots, sensor 1 %d/%d slots, %d not saved yet\r\n",
		when, HistSlotTime(histLast), HistFilled(0), HIST_N, HistFilled(1), HIST_N, histUnsaved);
}

static void HistClear(void)
{
	for (int k = 0; k < HIST_S; k++)
		for (int i = 0; i < HIST_N; i++) histT[k][i] = HIST_NONE;
	histLast = 0;
}

/* The blob as it is stored: header followed by both series. Static, so it is not on a task stack. */
struct HistBlob {
	HistHeader	hd;
	int16_t		t[HIST_S][HIST_N];
};
static HistBlob histBlob;

/* Checks a blob (from LittleFS, NVS or an import) and puts it in RAM. Returns nullptr when it worked, otherwise the reason. */
static const char* HistTake(const HistBlob* b)
{
	if (b->hd.magic != HIST_MAGIC) return "wrong signature";
	if (b->hd.step != HIST_STEP || b->hd.n != HIST_N) return "slot size or slot count changed";
	memcpy(histT, b->t, sizeof(histT));
	histLast = b->hd.last;
	return nullptr;
}

/* Writes the blob to /hist2.bin. Returns the number of bytes written (sizeof(HistBlob) when it worked). */
static size_t HistWriteFile(const HistBlob* b)
{
	File f = LittleFS.open(HIST_FILE, "w");
	if (!f) return 0;
	size_t w = f.write((const uint8_t*)b, sizeof(HistBlob));
	f.close();
	return w;
}

/* Reads /hist2.bin into b. Returns the file size, 0 when there is no file. */
static size_t HistReadFile(HistBlob* b)
{
	if (!LittleFS.exists(HIST_FILE)) return 0;
	File f = LittleFS.open(HIST_FILE, "r");
	if (!f) return 0;
	size_t size = f.size();
	if (size == sizeof(HistBlob) && f.read((uint8_t*)b, sizeof(HistBlob)) != sizeof(HistBlob)) size = 1;	// read error: wrong size below
	f.close();
	return size;
}

static void HistSave(void)
{
	if (!histFs && !histNvs) {
		if (debug) TELNET.println(F("History: save skipped, no LittleFS and no NVS"));
		return;
	}
	if (histLast == 0) {
		if (debug) TELNET.println(F("History: save skipped, nothing stored yet"));
		return;
	}
	uint32_t ms = millis();
	histBlob.hd = { HIST_MAGIC, HIST_STEP, HIST_N, histLast };
	memcpy(histBlob.t, histT, sizeof(histT));
	size_t w = histFs ? HistWriteFile(&histBlob) : histPrefs.putBytes(HIST_KEY, &histBlob, sizeof(histBlob));
	if (debug) {
		if (w == sizeof(histBlob))
			TELNET.printf("History: saved %u bytes to %s in %lu ms (newest slot %s, %d slots were not saved)\r\n",
				(unsigned)w, histFs ? "LittleFS " HIST_FILE : "NVS", (unsigned long)(millis() - ms), HistSlotTime(histLast), histUnsaved);
		else
			TELNET.printf("History: save FAILED, %u of %u bytes written to %s (full?)\r\n", (unsigned)w, (unsigned)sizeof(histBlob),
				histFs ? "LittleFS" : "NVS");
	}
	if (w == sizeof(histBlob)) histUnsaved = 0;
}

/* Moves the 3.2.x history from NVS to /hist2.bin: copy, read back and compare, then remove it from NVS. */
static void HistMoveFromNvs(void)
{
	size_t size = histNvs ? histPrefs.getBytesLength(HIST_KEY) : 0;
	if (size == 0) {
		if (debug) TELNET.println(F("History: no saved history yet, starting with an empty chart"));
		return;
	}
	static HistBlob chk;
	const char* why = nullptr;
	if (size != sizeof(histBlob)) why = "size changed";
	else if (histPrefs.getBytes(HIST_KEY, &histBlob, sizeof(histBlob)) != sizeof(histBlob)) why = "read error";
	else why = HistTake(&histBlob);
	if (why) {
		HistClear();
		if (debug) TELNET.printf("History: the NVS copy is not usable (%s), starting with an empty chart\r\n", why);
		histPrefs.remove(HIST_KEY);
		return;
	}
	if (debug) TELNET.printf("History: found the history in NVS (newest slot %s), moving it to LittleFS\r\n", HistSlotTime(histLast));
	bool ok = (HistWriteFile(&histBlob) == sizeof(histBlob)) && (HistReadFile(&chk) == sizeof(chk)) && (memcmp(&chk, &histBlob, sizeof(chk)) == 0);
	if (ok) {
		histPrefs.remove(HIST_KEY);
		if (debug) TELNET.println(F("History: moved to LittleFS " HIST_FILE " and checked, removed from NVS"));
	}
	else if (debug) TELNET.println(F("History: writing to LittleFS FAILED, the NVS copy is kept and loaded"));
	HistLogState("after the move");
}

static void HistLoad(void)
{
	if (!histFs) {
		/* no LittleFS: NVS is the store (as in 3.2.x) */
		size_t size = histNvs ? histPrefs.getBytesLength(HIST_KEY) : 0;
		if (size == 0) {
			if (debug) TELNET.println(F("History: nothing saved yet, starting with an empty chart"));
			return;
		}
		const char* why = (size != sizeof(histBlob)) ? "size changed"
			: (histPrefs.getBytes(HIST_KEY, &histBlob, sizeof(histBlob)) != sizeof(histBlob)) ? "read error" : HistTake(&histBlob);
		if (why) {
			HistClear();
			if (debug) TELNET.printf("History: load from NVS FAILED (%s), starting with an empty chart\r\n", why);
		}
		else HistLogState("loaded from NVS");
		return;
	}
	uint32_t ms = millis();
	size_t size = HistReadFile(&histBlob);
	if (size == 0) {
		HistMoveFromNvs();							// first boot with LittleFS: take over the 3.2.x copy from NVS
		return;
	}
	const char* why = (size != sizeof(histBlob)) ? "size changed" : HistTake(&histBlob);
	if (why) {
		HistClear();
		if (debug) TELNET.printf("History: load FAILED (%s, %u bytes), starting with an empty chart\r\n", why, (unsigned)size);
	}
	else {
		if (debug) TELNET.printf("History: loaded %u bytes from LittleFS " HIST_FILE " in %lu ms\r\n", (unsigned)size, (unsigned long)(millis() - ms));
		HistLogState("after load");
	}
}

/* Stores one finished slot for both sensors, leaving the slots in between empty. */
static void HistStore(uint32_t slot, const int16_t* v)
{
	if (histLast == 0 || slot >= histLast + HIST_N || slot + HIST_N <= histLast) {
		/* first value, or more than 24 h since (or before) the last one: start over */
		if (debug && histLast != 0)
			TELNET.printf("History: newest slot %s is more than 24 h away, chart starts over\r\n", HistSlotTime(histLast));
		HistClear();
	}
	else if (slot > histLast + 1) {
		if (debug) TELNET.printf("History: %lu empty slots (no readings) since %s\r\n",
			(unsigned long)(slot - histLast - 1), HistSlotTime(histLast));
		for (uint32_t s = histLast + 1; s < slot; s++)
			for (int k = 0; k < HIST_S; k++) histT[k][s % HIST_N] = HIST_NONE;
	}
	for (int k = 0; k < HIST_S; k++) histT[k][slot % HIST_N] = v[k];
	if (slot > histLast || histLast == 0) histLast = slot;
	histUnsaved++;
	if (debug) {
		TELNET.printf("History: slot %s stored, sensor 0 = %.1f, sensor 1 = %.1f (average of %u readings)",
			HistSlotTime(slot), v[0] / 10.0f, v[1] / 10.0f, histCnt);
		if (histUnsaved >= HIST_SAVE_EVERY) TELNET.print(F(", saving now\r\n"));
		else TELNET.printf(", next save in %d slots\r\n", HIST_SAVE_EVERY - histUnsaved);
	}
	if (histUnsaved >= HIST_SAVE_EVERY) HistSave();
}

/* Call after every pair of good readings (sensor 0 and sensor 1). */
static void HistAdd(float t0, float t1)
{
	static bool warned = false;
	if (timeStatus() != timeSet) {
		if (debug && !warned) TELNET.println(F("History: reading not stored, time not synced yet"));
		warned = true;
		return;
	}
	warned = false;
	uint32_t slot = (uint32_t)(now() / HIST_STEP);
	if (slot != histCur) {
		if (histCnt > 0 && histCur != 0) {
			int16_t v[HIST_S];
			for (int k = 0; k < HIST_S; k++) v[k] = (int16_t)lroundf(histSum[k] / histCnt * 10);
			HistStore(histCur, v);
		}
		histCur = slot;
		for (int k = 0; k < HIST_S; k++) histSum[k] = 0;
		histCnt = 0;
	}
	histSum[0] += t0;
	histSum[1] += t1;
	histCnt++;
}

/* /hist: {"s":300,"e":<local time of the newest slot>,"t":[[sensor 0...],[sensor 1...]]}, oldest first, tenths,
   null = no value. The slot being averaged now is added at the end, so the lines reach the present. */
static void HistSendJson(void)
{
	String o;
	o.reserve(HIST_S * HIST_N * 7 + 64);
	uint32_t last = histLast;
	bool cur = (histCnt > 0 && histCur > last);
	uint32_t end = cur ? histCur : last;
	o = F("{\"s\":");
	o += HIST_STEP;
	o += F(",\"e\":");
	o += String((unsigned long)end * HIST_STEP);
	o += F(",\"t\":[");
	for (int k = 0; k < HIST_S; k++) {
		if (k) o += ',';
		o += '[';
		for (int i = HIST_N - 1; i >= 0; i--) {
			uint32_t s = end - i;
			int16_t v = HIST_NONE;
			if (cur && s == histCur) v = (int16_t)lroundf(histSum[k] / histCnt * 10);
			else if (last != 0 && s <= last && s + HIST_N > last) v = histT[k][s % HIST_N];
			if (v == HIST_NONE) o += F("null");
			else o += (int)v;
			if (i) o += ',';
		}
		o += ']';
	}
	o += F("]}");
	UiNoDelay();
	server.sendHeader(F("Cache-Control"), F("no-store"));
	server.send(200, "application/json", o);
	if (debug) TELNET.printf("History: /hist sent %u bytes to %s (newest slot %s%s)\r\n", (unsigned)o.length(),
		server.client().remoteIP().toString().c_str(), HistSlotTime(end), cur ? ", being averaged now" : "");
}

/* The chart: SVG drawn in the browser from /hist, refreshed every 5 minutes.
   Line colours and sensor names come from the data-c0/c1 and data-n0/n1 attributes of #chart. */
static const char HIST_JS[] PROGMEM = R"HISTJS(
(function(){
var box=document.getElementById('chart');if(!box||!window.fetch)return;
var W=640,H=190,L=38,R=12,T=10,B=22,svgNS='http://www.w3.org/2000/svg',data=null;
var C=[box.dataset.c0||'#d9341f',box.dataset.c1||'#1a6fd6'],N=[box.dataset.n0||'Sensor 0',box.dataset.n1||'Sensor 1'];
function el(n,a,p){var e=document.createElementNS(svgNS,n);for(var k in a)e.setAttribute(k,a[k]);if(p)p.appendChild(e);return e}
function hm(sec){var d=new Date(sec*1000);return('0'+d.getUTCHours()).slice(-2)+':'+('0'+d.getUTCMinutes()).slice(-2)}
function range(a,minSpan){var lo=Infinity,hi=-Infinity;a.forEach(function(v){if(v!=null){if(v<lo)lo=v;if(v>hi)hi=v}});
if(lo===Infinity)return null;lo/=10;hi/=10;var st=hi-lo>12?5:hi-lo>5?2:1;lo=Math.floor(lo/st)*st;hi=Math.ceil(hi/st)*st;
if(hi-lo<minSpan){var m=(hi+lo)/2;lo=Math.floor(m-minSpan/2);hi=lo+minSpan}return{lo:lo,hi:hi,st:st}}
/* smooth: weighted average over one hour (6 slots before and after, nearer slots count more), so the steps of the
   sensor resolution become gentle slopes; gaps (null) are kept */
function smooth(a){var R=6,o=[],i,k,sm,c,w;for(i=0;i<a.length;i++){if(a[i]==null){o.push(null);continue}sm=0;c=0;
for(k=-R;k<=R;k++){var v=a[i+k];if(i+k>=0&&i+k<a.length&&v!=null){w=R+1-Math.abs(k);sm+=v*w;c+=w}}o.push(sm/c)}return o}
/* curve through the points (monotone cubic: it never overshoots above or below the data) */
function curve(p){if(p.length<2)return p.length?'M'+p[0][0].toFixed(1)+' '+p[0][1].toFixed(1):'';
var n=p.length,d=[],m=[],i;for(i=0;i<n-1;i++)d.push((p[i+1][1]-p[i][1])/(p[i+1][0]-p[i][0]));
m[0]=d[0];m[n-1]=d[n-2];for(i=1;i<n-1;i++)m[i]=(d[i-1]*d[i]<=0)?0:(d[i-1]+d[i])/2;
for(i=0;i<n-1;i++){if(d[i]===0){m[i]=0;m[i+1]=0;continue}var a=m[i]/d[i],b=m[i+1]/d[i],h=a*a+b*b;
if(h>9){var t=3/Math.sqrt(h);m[i]=t*a*d[i];m[i+1]=t*b*d[i]}}
var s='M'+p[0][0].toFixed(1)+' '+p[0][1].toFixed(1);
for(i=0;i<n-1;i++){var dx=(p[i+1][0]-p[i][0])/3;s+='C'+(p[i][0]+dx).toFixed(1)+' '+(p[i][1]+m[i]*dx).toFixed(1)+' '+
(p[i+1][0]-dx).toFixed(1)+' '+(p[i+1][1]-m[i+1]*dx).toFixed(1)+' '+p[i+1][0].toFixed(1)+' '+p[i+1][1].toFixed(1)}return s}
function path(a,y){var d='',seg=[];a.forEach(function(v,i){if(v==null){d+=curve(seg);seg=[];return}seg.push([x(i),y(v/10)])});return d+curve(seg)}
var n,x;
function draw(){
var S=data.t,s=data.s,e=data.e,k,i;n=S[0].length;box.innerHTML='';
/* drawn at the real width, so the labels keep their size on a phone */
W=Math.max(300,Math.round(box.clientWidth||640));H=W<500?170:190;var every=W<480?21600:10800;
var cnt=S.map(function(a){return a.filter(function(v){return v!=null}).length});
if(Math.max.apply(null,cnt)<2){box.innerHTML='<p class="chnone">The chart fills in over the next hours.</p>';return}
var r=range([].concat.apply([],S),2);
x=function(i){return L+(W-L-R)*i/(n-1)};
var y=function(v){return T+(H-T-B)*(1-(v-r.lo)/(r.hi-r.lo))};
var g=el('svg',{viewBox:'0 0 '+W+' '+H,role:'img','aria-label':'Temperature of '+N[0]+' and '+N[1]+' over the last 24 hours'},box);
for(var v=r.lo;v<=r.hi+1e-9;v+=r.st){el('line',{x1:L,x2:W-R,y1:y(v),y2:y(v),class:'cg'},g);
el('text',{x:L-6,y:y(v)+4,'text-anchor':'end',class:'ct'},g).textContent=v+'°'}
var t0=e-(n-1)*s;
for(i=0;i<n;i++){var sec=t0+i*s;if(sec%every===0){el('line',{x1:x(i),x2:x(i),y1:T,y2:H-B,class:'cg'},g);
el('text',{x:x(i),y:H-6,'text-anchor':'middle',class:'ct'},g).textContent=hm(sec).slice(0,2)+'h'}}
var SM=S.map(smooth);
/* one line per sensor, each in its own colour, with a dot on its newest value */
for(k=0;k<S.length;k++){if(!cnt[k])continue;
el('path',{d:path(SM[k],y),class:'cl',style:'stroke:'+C[k]},g);
for(i=n-1;i>=0;i--)if(S[k][i]!=null){el('circle',{cx:x(i),cy:y(SM[k][i]/10),r:3.5,class:'cd',style:'fill:'+C[k]},g);break}}
var cur=el('line',{y1:T,y2:H-B,class:'cc',visibility:'hidden'},g),dots=S.map(function(a,k){return el('circle',{r:3.5,class:'cd',style:'fill:'+C[k],visibility:'hidden'},g)});
var tip=document.getElementById('chtip');
function has(i){return S.some(function(a){return a[i]!=null})}
function at(ev){var b=g.getBoundingClientRect(),px=(ev.clientX-b.left)*W/b.width,i=Math.round((px-L)/(W-L-R)*(n-1));
if(i<0)i=0;if(i>n-1)i=n-1;while(i>0&&!has(i))i--;if(!has(i))return;
cur.setAttribute('x1',x(i));cur.setAttribute('x2',x(i));cur.setAttribute('visibility','visible');
var t=hm(t0+i*s);
S.forEach(function(a,k){var d=dots[k];if(a[i]==null){d.setAttribute('visibility','hidden');return}
d.setAttribute('cx',x(i));d.setAttribute('cy',y(SM[k][i]/10));d.setAttribute('visibility','visible');
t+='  '+N[k]+' '+(a[i]/10).toFixed(1)+'°C'});
tip.textContent=t}
function off(){cur.setAttribute('visibility','hidden');dots.forEach(function(d){d.setAttribute('visibility','hidden')});tip.textContent=tip.dataset.d}
g.addEventListener('pointermove',at);g.addEventListener('pointerdown',at);g.addEventListener('pointerleave',off);off()}
function load(){if(document.hidden)return;fetch('/hist',{cache:'no-store'}).then(function(r){return r.json()}).then(function(d){data=d;draw()}).catch(function(){})}
var rt;window.addEventListener('resize',function(){clearTimeout(rt);rt=setTimeout(function(){if(data)draw()},150)});
load();setInterval(load,300000);document.addEventListener('visibilitychange',load);
})();
)HISTJS";

/* Call once in setup(), before the first reading. */
static void HistBegin(void)
{
	HistClear();
	if (debug) TELNET.printf("History: %d slots of %d s per sensor, %u bytes of RAM\r\n", HIST_N, HIST_STEP, (unsigned)sizeof(histT));
	histFs = LittleFS.begin(false);
	if (!histFs) {
		/* first start on this partition (for example after the partition change): the area is not formatted yet */
		if (debug) TELNET.println(F("History: LittleFS mount failed, formatting the partition"));
		histFs = LittleFS.begin(true);
		if (debug) TELNET.println(histFs ? F("History: LittleFS formatted and mounted")
			: F("History: LittleFS still not mounted (no file system partition?), using NVS"));
	}
	else if (debug) TELNET.println(F("History: LittleFS mounted"));
	histNvs = histPrefs.begin(HIST_NS, false);		// for moving the 3.2.x copy, or as the store without LittleFS
	HistLogFs("at boot");
	HistLoad();
	uint32_t crc = esp_crc32_le(0, (const uint8_t*)HIST_JS, strlen(HIST_JS));
	snprintf(histRev, sizeof(histRev), "%08lx", (unsigned long)crc);
	if (debug) TELNET.printf("History: chart script /hist.js is %u bytes, version %s\r\n", (unsigned)strlen(HIST_JS), histRev);
	server.on("/hist.js", HTTP_GET, []() {
		if (debug) TELNET.printf("History: /hist.js sent to %s\r\n", server.client().remoteIP().toString().c_str());
		UiSendStatic("application/javascript", HIST_JS);
	});
	server.on("/hist", HTTP_GET, []() { HistSendJson(); });
}

#endif
