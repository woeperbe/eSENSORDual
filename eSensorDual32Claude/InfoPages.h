/*
 * InfoPages.h
 * Main page (/), status (/status) and temperatures (/nice) in the same
 * look and feel as the setup page. Needs UiTheme.h.
 */
#ifndef INFOPAGES_H
#define INFOPAGES_H

#include "UiTheme.h"
#include "LedSegments.h"
#include <esp_ota_ops.h>
#include <esp_partition.h>

/* These are defined further down in eSensorDual32.ino, after this file is included. */
static void BuildDateTimeString(time_t dtime, bool shortmode);
static String GetLiveTime(void);
static void GetResetReason(void);
static void HexDumpEEP(void);
static const char* WiFiReasonText(int r);

/******************************************************************************************************
** SHARED PIECES **************************************************************************************
*******************************************************************************************************
*/

/* Sensor name for display: the name you gave it, or "Sensor 0" / "Sensor 1". */
static String UiSensorName(int i)
{
	if (EEP.sensorname[i][0]) return SEsc(EEP.sensorname[i]);
	return String(i ? "Sensor 1" : "Sensor 0");
}

/* One LED display drawn from ledSeg[i]: per digit the segments a..g and the point, in that order, so the page script
   can switch them on and off from "seg0"/"seg1" in /live (bit n of the digit = the n-th shape). */
static void UiLed(int i)
{
	static const char* const SEG[7] = {
		"M10 6l5-5h26l5 5-5 5h-26z",	"M50 10l5 5v28l-5 5-5-5v-28z",	"M50 52l5 5v28l-5 5-5-5v-28z",
		"M10 94l5-5h26l5 5-5 5h-26z",	"M6 52l5 5v28l-5 5-5-5v-28z",	"M6 10l5 5v28l-5 5-5-5v-28z",
		"M10 50l5-5h26l5 5-5 5h-26z" };
	char b[80];

	webString += F("<div class=\"led\" id=\"seg");
	webString += i;
	webString += F("\" role=\"img\" aria-label=\"");
	webString += String(temp[i], 1);
	webString += F(" &deg;C\"><svg viewBox=\"0 0 280 102\" aria-hidden=\"true\"><g transform=\"translate(12 1) skewX(-6)\">");
	for (int d = 0; d < LED_DIGITS; d++) {
		uint8_t m = ledSeg[i][d];
		snprintf(b, sizeof(b), "<g transform=\"translate(%d 0)\">", d * 66);
		webString += b;
		for (int k = 0; k < 7; k++) {
			webString += (m >> k & 1) ? F("<path class=\"s on\" d=\"") : F("<path class=\"s\" d=\"");
			webString += SEG[k];
			webString += F("\"/>");
		}
		webString += (m & LED_DP) ? F("<circle class=\"s on\" cx=\"58\" cy=\"94\" r=\"5\"/></g>") : F("<circle class=\"s\" cx=\"58\" cy=\"94\" r=\"5\"/></g>");
	}
	webString += F("</g></svg></div>");
}

/* Both current temperatures side by side, each with a range bar between its minimum and maximum.
   led: the temperatures as red 7-segment displays (main page) instead of big text. */
static void UiDuoHero(bool led = false)
{
	webString += F("<section class=\"duo\">");
	for (int i = 0; i < 2; i++) {
		float mn = EEP.temp_min[i];
		float mx = EEP.temp_max[i];
		if (led) {
			webString += F("<div>");
			UiLed(i);
		}
		else {
			webString += F("<div><div class=\"big\"><span class=\"tc\" style=\"--tc:");
			webString += UiColor(EEP.htmlcolors[2]);
			webString += F("\"><span id=\"vnow");
			webString += i;
			webString += F("\">");
			webString += String(temp[i], 1);
			webString += F("</span><small>&deg;C</small></span></div>");
		}
		webString += F("<div class=\"cap\"><i style=\"--c:");
		webString += UiColor(EEP.htmlcolors[5]);
		webString += F("\"></i>");
		webString += UiSensorName(i);
		webString += F("</div>");
		if (mx > mn) {
			float p = (temp[i] - mn) / (mx - mn);
			if (p < 0) p = 0;
			if (p > 1) p = 1;
			webString += F("<div class=\"range\" style=\"--c:");
			webString += UiColor(EEP.htmlcolors[2]);
			webString += F("\" role=\"img\" aria-label=\"Current temperature between the minimum and the maximum\"><span id=\"rmin");
			webString += i;
			webString += F("\">");
			webString += String(mn, 1);
			webString += F("&deg;</span><div class=\"track\"><i id=\"vpos");
			webString += i;
			webString += F("\" style=\"left:");
			webString += String(p * 100, 0);
			webString += F("%\"></i></div><span id=\"rmax");
			webString += i;
			webString += F("\">");
			webString += String(mx, 1);
			webString += F("&deg;</span></div>");
		}
		webString += F("</div>");
	}
	webString += F("</section>");
}

/* One reading. colorIndex picks the colour you chose on the setup page for this value. */
/* vid / sid: element ids, so the page script can update the value and the sub line in place from /live. */
static void UiReading(const char* label, const String& value, const char* unit, int colorIndex, const char* sub = nullptr,
	const char* vid = nullptr, const char* sid = nullptr)
{
	webString += F("<div class=\"rd\" style=\"--c:");
	webString += UiColor(EEP.htmlcolors[colorIndex]);
	webString += F("\"><div class=\"k\"><i></i>");
	webString += label;
	webString += F("</div><div class=\"v\"><span");
	if (vid) {
		webString += F(" id=\"");
		webString += vid;
		webString += '"';
	}
	webString += '>';
	webString += value;
	webString += F("</span><small>");
	webString += unit;
	webString += F("</small></div>");
	if (sub && *sub) {
		webString += F("<div class=\"s\"");
		if (sid) {
			webString += F(" id=\"");
			webString += sid;
			webString += '"';
		}
		webString += '>';
		webString += sub;
		webString += F("</div>");
	}
	webString += F("</div>");
}

static void UiGroup(const char* title)
{
	webString += F("<div class=\"sh g\"><h3>");
	webString += title;
	webString += F("</h3></div>");
}

static void UiSensorGroup(int i)
{
	webString += F("<div class=\"sh g\"><h3><i class=\"key\" style=\"--c:");
	webString += UiColor(EEP.htmlcolors[5]);
	webString += F("\"></i>");
	webString += UiSensorName(i);
	webString += F("</h3></div>");
}

static void UiKV(const char* label, const String& value)
{
	webString += F("<div class=\"kv\"><span>");
	webString += label;
	webString += F("</span><b>");
	webString += SEsc(value.c_str());
	webString += F("</b></div>");
}

/* Chart of the last 24 hours with both sensors, each line in the colour chosen in Setup > Info page
   (htmlcolors[0] for sensor 0, htmlcolors[1] for sensor 1). Drawn by /hist.js from /hist. */
static void UiChart(void)
{
	webString += F("<section class=\"chartbox\"><div class=\"chhead\"><b>Last 24 hours</b><span id=\"chtip\" data-d=\"\"></span></div>"
		"<div id=\"chart\"");
	for (int i = 0; i < 2; i++) {
		webString += F(" data-c");
		webString += i;
		webString += F("=\"");
		webString += UiColor(EEP.htmlcolors[i]);
		webString += F("\" data-n");
		webString += i;
		webString += F("=\"");
		webString += UiSensorName(i);
		webString += '"';
	}
	webString += F("></div><div class=\"chleg\">");
	for (int i = 0; i < 2; i++) {
		webString += F("<span><i style=\"--c:");
		webString += UiColor(EEP.htmlcolors[i]);
		webString += F("\"></i>");
		webString += UiSensorName(i);
		webString += F("</span>");
	}
	webString += F("</div></section><script src=\"/hist.js?v=");
	webString += histRev;
	webString += F("\" defer></script>");
}

static void UiPill(const char* text, int level)
{
	webString += F("<span class=\"pill");
	webString += (level == 2) ? F(" ok") : (level == 1) ? F("") : F(" n");
	webString += F("\">");
	webString += text;
	webString += F("</span>");
}

/******************************************************************************************************
** TEMPERATURES (/nice) *******************************************************************************
*******************************************************************************************************
*/
static void SendTemperaturePage(void)
{
	char id[4][8];

	UiPageStart(EEP.description, 10);			// 10 = reload interval when JavaScript is off; with JavaScript the values update in place
	UiTopBar(EEP.description, "Temperatures", "<a class=\"ghost\" href=\"/status\">Status</a>", true);

	UiDuoHero(true);
	if (EEP.showtimeinhtml) {
		BuildDateTimeString(now(), true);
		webString += F("<p class=\"now\">Now, <span id=\"vtime\">");
		webString += nowTime;
		webString += F("</span></p>");
	}
	UiChart();
	for (int i = 0; i < 2; i++) {
		UiSensorGroup(i);
		snprintf(id[0], 8, "vmin%d", i);
		snprintf(id[1], 8, "smin%d", i);
		snprintf(id[2], 8, "vmax%d", i);
		snprintf(id[3], 8, "smax%d", i);
		String sub;
		if (EEP.showtimeinhtml) {
			BuildDateTimeString(EEP.min_time[i], true);
			sub = nowTime;
		}
		UiReading("Minimum", String(EEP.temp_min[i], 1), "&deg;C", 3, sub.c_str(), id[0], id[1]);
		sub = "";
		if (EEP.showtimeinhtml) {
			BuildDateTimeString(EEP.max_time[i], true);
			sub = nowTime;
		}
		UiReading("Maximum", String(EEP.temp_max[i], 1), "&deg;C", 4, sub.c_str(), id[2], id[3]);
	}
	UiPageEnd();
}

/******************************************************************************************************
** STATUS (/status) ***********************************************************************************
*******************************************************************************************************
*/
static void SendStatusPage(void)
{
	String w;

	UiPageStart(EEP.description, 0);
	UiTopBar(EEP.description, "Status", nullptr, true);

	int signal = abs(WiFi.RSSI());
	String quality;
	if (signal < 67) quality = "Amazing";
	else if (signal < 70) quality = "Very good";
	else if (signal < 80) quality = "Good";
	else if (signal > 80) quality = "Bad";
	else quality = "Not Good";
	bool wifiok = (signal < 80);
	bool synced = (timeStatus() == timeSet);

	webString += F("<div class=\"pills\">");
	UiPill(synced ? "Time synced" : (timeStatus() == timeNeedsSync ? "Time needs sync" : "Time not set"), synced ? 2 : 1);
	w = "Wi-Fi " + quality;
	UiPill(w.c_str(), wifiok ? 2 : 1);
	w = "Up " + GetLiveTime();
	UiPill(w.c_str(), 0);
	webString += F("</div>");

	UiGroup("Firmware");
	UiKV("Firmware version", String(MAJOR_VERSION) + "." + String(MINOR_VERSION) + "." + String(PATCH_VERSION));
	BuildDateTimeString(EEP.lastupdate, true);
	UiKV("Last update", nowTime);
	UiKV("Auto update", EEP.updateenable ? "Enabled" : "Disabled");
	/* Sizes are read once at boot: ESP.getSketchSize() hashes the whole firmware and takes a long time. */
	UiKV("Total sketch space", String(sketchSpace / 1024) + " Kb");
	UiKV("Used sketch size", String(sketchUsed / 1024) + " Kb");
	UiKV("Free sketch size", String((sketchSpace - sketchUsed) / 1024) + " Kb");
	float used = sketchSpace ? (float)sketchUsed * 100.0f / (float)sketchSpace : 0;
	UiKV("Used sketch space", String(used, 2) + "%");
	UiKV("Settings in EEPROM", String(sizeof(EEP)) + " bytes");
	{
		/* which update slot the firmware runs from, and where the next update goes (they swap at every update) */
		const esp_partition_t* run = esp_ota_get_running_partition();
		const esp_partition_t* nxt = esp_ota_get_next_update_partition(NULL);
		char b[64];
		snprintf(b, sizeof(b), "ota_%d (%s) at 0x%06lX, %lu KB", run->subtype - ESP_PARTITION_SUBTYPE_APP_OTA_0,
			run->label, (unsigned long)run->address, (unsigned long)(run->size / 1024));
		UiKV("Running from", b);
		if (nxt) snprintf(b, sizeof(b), "ota_%d (%s) at 0x%06lX, %lu KB", nxt->subtype - ESP_PARTITION_SUBTYPE_APP_OTA_0,
			nxt->label, (unsigned long)nxt->address, (unsigned long)(nxt->size / 1024));
		else strcpy(b, "none (no update slot)");
		UiKV("Next update goes to", b);
	}
	SFlush();

	UiGroup("Hardware");
	UiKV("CPU frequency", String(ESP.getCpuFreqMHz()) + " MHz");
	UiKV("SDK version", String(ESP.getSdkVersion()));
	w = "0x" + String(chipId, HEX);
	w.toUpperCase();
	w.replace("X", "x");
	UiKV("ESP32 chip ID", w);
	UiKV("Web servers run on core", xPortGetCoreID() ? "CPU1" : "CPU0");
	UiKV("Network jobs (SQL, cloud, updates) run on core", "CPU0");
	UiKV("Free heap", String(freeheap) + " bytes");
	SFlush();

	UiGroup("Sensors");
	UiKV("Sensor 0 address", String(sensor0));
	UiKV("Sensor 1 address", String(sensor1));
	UiKV("Modules swapped", EEP.sensorswap ? "Yes" : "No");
	UiKV("Default sensor", EEP.defaultsensor ? EEP.sensorname[1] : EEP.sensorname[0]);
	UiKV("Active outside sensor", EEP.activesensor ? "Yes" : "No");
	SFlush();

	UiGroup("Running");
	GetResetReason();
	UiKV("Reset reason", String(resetreason));
	BuildDateTimeString(BootTime, true);
	UiKV("Booted", nowTime);
	UiKV("Up time", GetLiveTime());
	UiKV("Debug mode", debug ? "On" : "Off");
	SFlush();

	UiGroup("Network");
	UiKV("Network name", WiFi.SSID());
	UiKV("Signal", quality + " (-" + String(signal) + " dB)");
	UiKV("Reconnects", String(WifiReconnections));
	UiKV("Last Wi-Fi error", LastWifiError ? String((int)LastWifiError) + ", " + WiFiReasonText(LastWifiError) : String("None"));
	UiKV("IP address", WiFi.localIP().toString());
	UiKV("Gateway", WiFi.gatewayIP().toString());
	UiKV("Subnet mask", WiFi.subnetMask().toString());
	UiKV("DNS 1", WiFi.dnsIP(0).toString());
	UiKV("DNS 2", WiFi.dnsIP(1).toString());
	UiKV("Hostname", String(WiFi.getHostname()));
	UiKV("MAC address", WiFi.macAddress());
	UiKV("Secure port", String(EEP.secureport));

	UiPageEnd();
}

/******************************************************************************************************
** LIVE VALUES (/live) ********************************************************************************
*******************************************************************************************************
* A few hundred bytes of JSON. The main and temperature pages fetch it every 10 seconds and update
* their numbers in place, instead of reloading the whole page. Each key is the id of the element it fills.
*/
static void SendLiveJson(void)
{
	char buf[900];
	char tnow[40] = "", tm[4][40] = { "", "", "", "" };
	float p[2] = { 0, 0 };
	char sg[2][2 * LED_DIGITS + 1];

	LedHex(0, sg[0]);
	LedHex(1, sg[1]);
	for (int i = 0; i < 2; i++)
		if (EEP.temp_max[i] > EEP.temp_min[i])
			p[i] = constrain((temp[i] - EEP.temp_min[i]) / (EEP.temp_max[i] - EEP.temp_min[i]), 0.0f, 1.0f);
	if (EEP.showtimeinhtml) {
		BuildDateTimeString(now(), true);				strlcpy(tnow, nowTime, sizeof(tnow));
		BuildDateTimeString(EEP.min_time[0], true);		strlcpy(tm[0], nowTime, sizeof(tm[0]));
		BuildDateTimeString(EEP.max_time[0], true);		strlcpy(tm[1], nowTime, sizeof(tm[1]));
		BuildDateTimeString(EEP.min_time[1], true);		strlcpy(tm[2], nowTime, sizeof(tm[2]));
		BuildDateTimeString(EEP.max_time[1], true);		strlcpy(tm[3], nowTime, sizeof(tm[3]));
	}
	snprintf(buf, sizeof(buf),
		"{\"vnow0\":\"%.1f\",\"vnow1\":\"%.1f\",\"seg0\":\"%s\",\"seg1\":\"%s\","
		"\"rmin0\":\"%.1f\\u00b0\",\"rmax0\":\"%.1f\\u00b0\",\"vpos0\":%.0f,"
		"\"rmin1\":\"%.1f\\u00b0\",\"rmax1\":\"%.1f\\u00b0\",\"vpos1\":%.0f,"
		"\"vmin0\":\"%.1f\",\"vmax0\":\"%.1f\",\"vmin1\":\"%.1f\",\"vmax1\":\"%.1f\","
		"\"vtime\":\"%s\",\"smin0\":\"%s\",\"smax0\":\"%s\",\"smin1\":\"%s\",\"smax1\":\"%s\"}",
		temp[0], temp[1], sg[0], sg[1],
		EEP.temp_min[0], EEP.temp_max[0], p[0] * 100,
		EEP.temp_min[1], EEP.temp_max[1], p[1] * 100,
		EEP.temp_min[0], EEP.temp_max[0], EEP.temp_min[1], EEP.temp_max[1],
		tnow, tm[0], tm[1], tm[2], tm[3]);
	UiNoDelay();
	server.sendHeader(F("Cache-Control"), F("no-store"));
	server.send(200, "application/json", buf);
}

/******************************************************************************************************
** MAIN PAGE (/) **************************************************************************************
*******************************************************************************************************
*/
static void UiAction(const char* title, const char* hint, const char* href, const char* confirmText = nullptr)
{
	webString += F("<a class=\"act\" href=\"");
	webString += href;
	webString += '"';
	if (confirmText) {
		webString += F(" data-confirm=\"");
		webString += confirmText;
		webString += '"';
	}
	webString += F("><span><b>");
	webString += title;
	webString += F("</b><small>");
	webString += hint;
	webString += F("</small></span><i class=\"go\"></i></a>");
}

static void SendMainPage(void)
{
	char sub[48];

	snprintf(sub, sizeof(sub), "%s %d.%d.%d", UI_PRODUCT, MAJOR_VERSION, MINOR_VERSION, PATCH_VERSION);
	UiPageStart(EEP.description, 0);
	UiTopBar(EEP.description, sub, nullptr, false);

	UiDuoHero(true);
	UiChart();

	UiAction("Setup", "Sensors, time, logging and info page", "/config");
	UiAction("Temperatures", "Current, minimum and maximum of both sensors", "/nice?mode=1");
	UiAction("Status", "Hardware, network, memory and up time", "/status");
	UiGroup("Maintenance");
	UiAction("Reset minimum and maximum", "Start the minimum and maximum over from now", "/reset", "Reset the minimum and maximum temperatures?");
	UiAction("Backup and restore", "Save your settings to a file or to the cloud", "/maintenance");
	UiAction("Settings hex dump", "The raw settings stored in EEPROM", "/hexdump");

	webString += F("<p class=\"foot\">Reachable at ");
	webString += WiFi.localIP().toString();
	webString += F("</p>");
	UiPageEnd();
}

/******************************************************************************************************
** MAINTENANCE, BACKUP, RESTORE, HEX DUMP AND RESULT PAGES ********************************************
*******************************************************************************************************
*/
static void SendMaintenancePage(void)
{
	UiPageStart(EEP.description, 0);
	UiTopBar(EEP.description, "Backup and restore", nullptr, true);
	UiGroup("Local file");
	UiAction("Download a backup", "Save every setting to a file on this computer", "/backup");
	UiAction("Restore from a file", "Load a backup file and apply it to the clock", "/restore");
	UiGroup("Cloud copy");
	UiAction("Back up to the cloud", "Send your settings to the FTP server set in Setup", "/cloudbackup");
	UiAction("Restore from the cloud", "Replace the current settings with the cloud copy", "/cloudrestore",
		"Replace the current settings with the cloud copy?");
	UiGroup("Files");
	UiAction("LittleFS files", "List, export and import the files in LittleFS (the chart history)", "/fs");
	UiGroup("Diagnostics");
	UiAction("Settings hex dump", "The raw settings stored in EEPROM", "/hexdump");
	UiGroup("Partition table");
	UiAction("Update slot size", "Check the layout, and change it once to the large update slots", "/partition");
	UiPageEnd();
}

static void SendHexdumpPage(void)
{
	UiPageStart(EEP.description, 0);
	UiTopBar(EEP.description, "Settings hex dump", "<a class=\"ghost\" href=\"/maintenance\">Back</a>", true);
	webString += F("<p class=\"lead\" style=\"margin-top:26px\">The raw settings stored in EEPROM, in hex, with the matching text on the right.</p><pre class=\"hex\">");
	HexDumpEEP();
	webString += F("</pre>");
	UiPageEnd();
}


static void SendBackupPage(void)
{
	UiPageStart(EEP.description, 0);
	UiTopBar(EEP.description, "Download a backup", "<a class=\"ghost\" href=\"/maintenance\">Back</a>", true);
	webString += F("<div class=\"panel\"><p>Saves every setting of this clock to one text file. "
		"Load it back later with Restore from a file.</p>"
		"<form method=\"post\" action=\"\" enctype=\"multipart/form-data\">"
		"<input type=\"submit\" name=\"SAVE\" value=\"Download backup\" class=\"btn pri\"></form></div>");
	UiPageEnd();
}

static void SendRestorePage(void)
{
	UiPageStart(EEP.description, 0);
	UiTopBar(EEP.description, "Restore from a file", "<a class=\"ghost\" href=\"/maintenance\">Back</a>", true);
	webString += F("<div class=\"panel\"><p>Choose a backup file made with Download a backup. "
		"Its settings are written to the clock as soon as the file is uploaded.</p>"
		"<form method=\"post\" action=\"\" enctype=\"multipart/form-data\">"
		"<input type=\"file\" name=\"filename\" accept=\".cnf,.txt,text/plain\" aria-label=\"Backup file\">"
		"<input type=\"submit\" value=\"Upload and restore\" class=\"btn pri\"></form></div>");
	UiPageEnd();
}


/* A finished-action page. backHref adds a link back, for example to /maintenance. */
static void SendResultPage(const char* title, const char* headline, const char* detail, bool ok, const char* backHref = nullptr)
{
	UiPageStart(EEP.description, 0);
	UiTopBar(EEP.description, title, nullptr, true);
	webString += F("<section class=\"res\"><span class=\"pill");
	webString += ok ? F(" ok\">Done") : F("\">Did not work");
	webString += F("</span><h2>");
	webString += headline;
	webString += F("</h2><p>");
	webString += detail;
	webString += F("</p>");
	if (backHref) {
		webString += F("<a class=\"btn\" href=\"");
		webString += backHref;
		webString += F("\">Back to maintenance</a>");
	}
	webString += F("</section>");
	UiPageEnd();
}

#endif
