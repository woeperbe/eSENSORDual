#include <esp32/rom/rtc.h>
#include <esp_task_wdt.h>
#include <esp_system.h>
#include <freertos/idf_additions.h>
#include <time.h>
#include <esp_crc.h>
#include <TimeLib.h>
#include <WiFi.h>
#include <WiFiManager.h>
#include <ESPmDNS.h>
#include <ArduinoOTA.h>
#include <ArduinoJson.h>
#include <httpUpdate.h>
#include <WebServer.h>
#include <HTTPClient.h>
#include <TelnetSpy.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <EEPROM.h>
#include <SHA1Builder.h>
#include <Wire.h>
#include <ArduinoFTPClient.h> 
#include <MySQL_Connection.h>
#include <MySQL_Cursor.h>
#include <Ticker.h>
#include <freertos/task.h>
#include "secrets.h"						// passwords: not in git, copy secrets.example.h to secrets.h and fill it in

/******************************************************
******* VERSION NUMBER DEFINITION *********************
*******************************************************
*/

#define MAJOR_VERSION		3
#define MINOR_VERSION		3
#define PATCH_VERSION		2

#define LAN_US				1
#define LAN_NL				2
#define LAN_FR				3

#define READ				0
#define WRITE				1

#define EEPROM_START		0
#define EEPROM_SIGNATURE	0x55AA
#define EEPROM_LAYOUT		321		// number of the settings layout: raise it ONLY when the EEP struct changes (it used to follow the version, so every update reset all settings)

#define ONE_WIRE_BUS		5
#define SENSOR_PIN			5

#define PORT_SPEED			115200

struct parameters {
	uint8_t  language;
	char	 sensorname[2][41];
	float	 cor_tmp[2];
	float	 temp_min[2];
	float	 temp_max[2];
	time_t	 min_time[2];
	time_t	 max_time[2];
	uint16_t secureport;
	bool	 sqlactive;
	bool	 activesensor;
	bool	 defaultsensor;
	bool	 sensorswap;
	bool	 autoresetmm;
	time_t	 lastupdate;
	char	 description[41];
	char	 ntpserver[41];
	char	 sqltable[2][41];
	char	 sqltableM[2][41];
	char	 sqlserver[41];
	char	 sqluser[41];
	char	 sqlpswd[41];
	char	 timezone[41];
	bool	 updatestatus;
	bool	 resetwifi;
	bool	 updateenable;
	bool	 forceupdate;
	bool	 showtimeinhtml;
	char     htmlcolors[6][10];
	char	 ftpuser[41];
	char	 ftppswd[41];
	char	 ftpserver[41];
	int16_t  signature;
};

parameters EEP;





IPAddress	ip;

uint32_t	Pmillis;
uint32_t	freeheap;

uint16_t	Bootuptime_day;
uint8_t		Bootuptime_hour;
uint8_t		Bootuptime_min;
time_t		BootTime;

uint8_t		daylightsavingstate;

uint32_t	chipId = 0;
uint16_t	WifiReconnections = 0;

bool		minHit = false;
bool		maxHit = false;
bool		debug = false;
bool		allowblink = true;
bool		updateconfig = false;
bool		WiFiErrorReportingArmed = false;

int16_t		PreviousMinut;
int16_t		PreviousSecond;
int16_t		minutcount;
int16_t		s, t;
int16_t		sensortype;
int16_t		wifierror;
int16_t		LastWifiError;
uint16_t    EEPsignature;

float		temp[2];
float		temp_prev[2];
float		fi, fj, fk;

time_t		tme;

String		WorkString;
String		webString;
String		Parameter;
String		Value;
String		fileString;

char		Hostname[41];
char		arrayToStore[41];
char		datetimedsp[41];
char		RequestString[256];
char		nowTime[40];
char		subject[80];
char		workChar[80];
char		SavedSSID[40];
char		SavedPWD[40];
char		mDNSname[80];
char		MyID[80];
char		sunrisetime[] = "00:00";
char		sunsettime[] = "00:00";
char		resetreason[40] = "None";
char		sensor0[40];
char		sensor1[40];

OneWire				oneWire(ONE_WIRE_BUS);
DallasTemperature	sensors(&oneWire);
DeviceAddress		Thermometer[2];


WebServer			server(80);
WebServer			secure(EEP.secureport);

WiFiClient			client;
HTTPClient			update;
HTTPClient			http;

TelnetSpy			SerialAndTelnet;

/*
 * TELNET is a small wrapper that takes a lock around every write, because the network
 * worker task (core 0), loop() (core 1) and the Wi-Fi events all print debug output.
 */
SemaphoreHandle_t	logMutex = NULL;
class LockedLog : public Stream {
public:
	size_t write(uint8_t c) override { return write(&c, 1); }
	size_t write(const uint8_t* b, size_t n) override {
		if (logMutex) xSemaphoreTakeRecursive(logMutex, portMAX_DELAY);
		size_t r = SerialAndTelnet.write(b, n);
		if (logMutex) xSemaphoreGiveRecursive(logMutex);
		return r;
	}
	int available() override { return 0; }
	int read() override { return -1; }
	int peek() override { return -1; }
	using Print::write;
};
LockedLog			SafeLog;
#define TELNET  SafeLog

WiFiClient			cmd;
WiFiClient			data;
FTPClient			ftpclient(cmd, data);

MySQL_Connection	conn(&client);

Ticker				live;

uint32_t	sketchSpace = 0;		// read once at boot, see SendStatusPage()
uint32_t	sketchUsed = 0;

/*
 * Network worker (as in eSensor32). SQL logging, cloud backup / restore and the update check talk to servers
 * on the internet and can take seconds. They run in their own task on core 0, so loop() keeps answering
 * web requests. loop() only posts a job (NetJob) and goes on.
 */
#define JOB_SQL_LOG			(1UL << 0)	// 5 minute readings of both sensors
#define JOB_SQL_CONFIG		(1UL << 1)	// configuration report after an update
#define JOB_UPDATE			(1UL << 2)
#define JOB_UPDATE_FORCED	(1UL << 3)
#define JOB_CLOUD_SYNC		(1UL << 4)
#define JOB_SQL_DAY			(1UL << 5)	// daily summary (min, max, average, count) of both sensors

TaskHandle_t		netTask = NULL;
SemaphoreHandle_t	netMutex = NULL;	// network clients, fileString, workChar, WorkString, Parameter, Value
SemaphoreHandle_t	eepMutex = NULL;	// EEPROM library
volatile time_t		jobTime = 0;		// now() when the job was posted, so the worker never calls TimeLib

#define NET_LOCK()		xSemaphoreTakeRecursive(netMutex, portMAX_DELAY)
#define NET_UNLOCK()	xSemaphoreGiveRecursive(netMutex)

bool		sensorPending = false;	// a DS18B20 conversion is running (non-blocking read)
uint32_t	sensorStart = 0;
uint8_t		sensorFails = 0;

static void NetJob(uint32_t jobs);
static void NetWorker(void* arg);
static void SensorStart(void);
static void SensorPoll(void);
static void SensorStore(int i, float raw);
static void ReadSensorsBlocking(void);
static void TimeParts(time_t t, struct tm* tmv);

#define WDT_TIMEOUT		180000
#define CONFIG_FREERTOS_NUMBER_OF_CORES 2

esp_task_wdt_config_t twdt_config = {
		.timeout_ms = WDT_TIMEOUT,
		.idle_core_mask = (1 << CONFIG_FREERTOS_NUMBER_OF_CORES) - 1,
		.trigger_panic = true
};


#include "SetupPage.h"
#include "History.h"
#include "InfoPages.h"
#define FSB_UITHEME							// /fs pages in the same look as the other pages
#include "FsBackup.h"						// /fs: export and import of all LittleFS files
#include "Partitions.h"					// /partition: one-time change to the large update slots

/******************************************************
******* SETUP *****************************************
*******************************************************
*/
void setup(void) {
	WiFiManager wifiManager;

	logMutex = xSemaphoreCreateRecursiveMutex();
	netMutex = xSemaphoreCreateRecursiveMutex();
	eepMutex = xSemaphoreCreateRecursiveMutex();

	esp_task_wdt_deinit();
	esp_task_wdt_init(&twdt_config);
	esp_task_wdt_add(NULL);
	GetResetReason();
	updateconfig = true;						// force config updates to certain nodes
	debug = true;
	sprintf(workChar, "eSENDUAL32 (ESP32) WOEPER Ver %d.%d.%d\n\r", MAJOR_VERSION, MINOR_VERSION, PATCH_VERSION);
	SerialAndTelnet.setWelcomeMsg(workChar);
	SerialAndTelnet.setCallbackOnConnect(telnetConnected);
	SerialAndTelnet.setCallbackOnDisconnect(telnetDisconnected);
	SerialAndTelnet.setBufferSize(512);
	SerialAndTelnet.setDebugOutput(false);
	Serial.setTxBufferSize(2048);				// debug prints go to a buffer instead of waiting for the UART
	SerialAndTelnet.begin(PORT_SPEED);
	SerialAndTelnet.flush();
	EEPsignature = EEPROM_SIGNATURE + EEPROM_LAYOUT;	// 321 gives the same value as version 3.2.1 had, so updating from 3.2.1 keeps the settings
	for (int i = 0; i < 17; i = i + 8) {
		chipId |= ((ESP.getEfuseMac() >> (40 - i)) & 0xff) << i;
	};
	sprintf(Hostname, "eSENDUAL_%06lX", chipId);
	TELNET.printf("\r\n\r\n\r\nStartup Code: SensorDual hostname = %s\r\n", Hostname);
	TELNET.print("Startup Code: Booting version = " + String(MAJOR_VERSION) + "." + String(MINOR_VERSION) + "." + String(PATCH_VERSION) + "\r\n");
	TELNET.printf("Startup Code: Chip Speed : %d mHZ\r\n", ESP.getCpuFreqMHz());
	TELNET.printf("Startup Code: Chip model : %s\r\n", ESP.getChipModel());
	TELNET.printf("Startup Code: Chip info : %s.%d\r\n", ESP.getCoreVersion(), ESP.getChipRevision());
	TELNET.printf("Startup Code: Chip cores : %d\r\n", ESP.getChipCores());
	TELNET.printf("Startup Code: Chip SDK : %s\r\n", ESP.getSdkVersion());
	TELNET.printf("Startup Code: Reset reason : %s\r\n", resetreason);
	if (HandleEEPROM(READ)) {
		if (debug) 	TELNET.println(F("Startup Code: Reset full EEP storage"));
		memset(&EEP, 0, sizeof(EEP));
		ClearEEPROM();
		EEP.signature = EEPsignature;
		EEP.cor_tmp[0] = 0;
		EEP.cor_tmp[1] = 0;
		EEP.temp_min[0] = 100;
		EEP.temp_min[1] = 100;
		EEP.temp_max[0] = -100;
		EEP.temp_max[1] = -100;
		EEP.min_time[0] = now();
		EEP.min_time[1] = now();
		EEP.max_time[0] = now();
		EEP.max_time[1] = now();
		EEP.sqlactive = false;
		EEP.activesensor = false;
		EEP.secureport = 1060;
		EEP.updateenable = true;
		EEP.forceupdate = false;
		EEP.updatestatus = true;
		EEP.resetwifi = false;
		EEP.autoresetmm = false;
		EEP.showtimeinhtml = true;
		EEP.defaultsensor = 0;
		EEP.sensorswap = false;
		strcpy(EEP.htmlcolors[0], "#d9341f");		// chart line, sensor 0
		strcpy(EEP.htmlcolors[1], "#1a6fd6");		// chart line, sensor 1
		strcpy(EEP.htmlcolors[2], "#00ff00");
		strcpy(EEP.htmlcolors[3], "#0000ff");
		strcpy(EEP.htmlcolors[4], "#ff0000");
		strcpy(EEP.htmlcolors[5], "#ff8040");
		strcpy(EEP.description, "eSensor Dual");
		strcpy(EEP.ntpserver, "ntp.belnet.be");
		strcpy(EEP.sqlserver, "database.woeper.be");
		strcpy(EEP.sqltable[0], "sensors.demo0");
		strcpy(EEP.sqltable[1], "sensors.demo1");
		strcpy(EEP.sqltableM[0], "sensors.demo0M");
		strcpy(EEP.sqltableM[1], "sensors.demo1M");
		strcpy(EEP.sqluser, "public");
		strcpy(EEP.sqlpswd, SECRET_SQL_PASSWORD);
		strcpy(EEP.timezone, "CET-1CEST,M3.5.0,M10.5.0/3");
		strcpy(EEP.ftpserver, "ftp.woeper.be");
		strcpy(EEP.ftpuser, "ftpuser");
		strcpy(EEP.ftppswd, SECRET_FTP_PASSWORD);
		HandleEEPROM(WRITE);
	};
	strcpy(SavedSSID, "");
	strcpy(SavedPWD, "");
	if (updateconfig) {
		SetSpecificNodeParameters();
		HandleEEPROM(WRITE);
	};
	WiFi.mode(WIFI_STA);
	WiFi.persistent(true);
	WiFi.setTxPower(WIFI_POWER_21dBm);
	if (strcmp(SavedSSID, "") != 0) {
		wifiManager.preloadWiFi(SavedSSID, SavedPWD);
		if (debug) {
			TELNET.printf("Startup Code: Preset SSID = %s\r\n", SavedSSID);
			TELNET.printf("Startup Code: Preset password = %s\r\n", SavedPWD);
		};
	};
	wifiManager.setDebugOutput(debug, "Wifi Startup: ");
	wifiManager.setDebugOutput(debug);
	wifiManager.setClass("invert");
	wifiManager.setConfigPortalTimeout(180);
	wifiManager.setConnectRetries(5);
	wifiManager.setConnectTimeout(30);
	wifiManager.setCleanConnect(false);
	wifiManager.setWiFiAutoReconnect(false);
	wifiManager.setShowStaticFields(false);
	wifiManager.setShowDnsFields(false);
	wifiManager.setHostname(Hostname);
	if (EEP.resetwifi == 1) {
		wifiManager.resetSettings();
		EEP.resetwifi = 0;
		HandleEEPROM(WRITE);
	}
	wifiManager.setAPCallback(configModeCallback);
	if (!wifiManager.autoConnect("eSENDUAL-SETUP")) {
		ESP.restart();
	};
	WiFi.setSleep(false);						// no modem sleep: web replies no longer wait for the next beacon
	setSyncInterval(30);
	setSyncProvider(timesyncer);
	int counter = 0;
	while (timeStatus() != timeSet) {
		delay(100);
		counter++;
		if (counter > 300) { // Timeout after 30 seconds
			if (debug) TELNET.println("Startup Code: Time sync failed.");
			break;
		};
	};
	if (debug) TELNET.println("Startup Code: Time sync done.");
	BootTime = now();
	StartupLiveTime();
	ip = WiFi.localIP();
	strcpy(SavedSSID, wifiManager.getWiFiSSID(true).c_str());
	strcpy(SavedPWD, wifiManager.getWiFiPass(true).c_str());
	WiFi.onEvent(WiFiStationConnected, WiFiEvent_t::ARDUINO_EVENT_WIFI_STA_CONNECTED);
	WiFi.onEvent(WiFiGotIP, WiFiEvent_t::ARDUINO_EVENT_WIFI_STA_GOT_IP);
	WiFi.onEvent(WiFiStationDisconnected, WiFiEvent_t::ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
	sensors.begin();
	delay(2000);
	if (sensors.getDeviceCount() == 2) {
		sensors.getAddress(Thermometer[0], 0);
		WorkString = "0x";
		for (int t = 0; t < 8; t++) {
			sprintf(workChar, "%02X", Thermometer[0][t]);
			WorkString += String(workChar);
		};
		WorkString.toUpperCase();
		WorkString.replace("X", "x");
		if (debug) TELNET.printf("Dallas sensor address 0 = %s\r\n", WorkString.c_str());
		sensors.setResolution(Thermometer[0], 12);
		strcpy(sensor0, WorkString.c_str());

		sensors.getAddress(Thermometer[1], 1);
		WorkString = "0x";
		for (int t = 0; t < 8; t++) {
			sprintf(workChar, "%02X", Thermometer[1][t]);
			WorkString += String(workChar);
		};
		WorkString.toUpperCase();
		WorkString.replace("X", "x");
		if (debug) TELNET.printf("Dallas sensor address 1 = %s\r\n", WorkString.c_str());
		sensors.setResolution(Thermometer[1], 12);
		strcpy(sensor1, WorkString.c_str());
	};
	strcpy(mDNSname, "eSENDUAL[");
	strcat(mDNSname, EEP.description);
	strcat(mDNSname, "]");
	strcpy(MyID, Hostname);
	strcat(MyID, "[");
	strcat(MyID, EEP.description);
	strcat(MyID, "]");
	MDNS.begin(Hostname);
	MDNS.setInstanceName(mDNSname);
	MDNS.addService("http", "tcp", 80);
	MDNS.addServiceTxt("http", "tcp", F("Version"), String(MAJOR_VERSION) + "." + String(MINOR_VERSION) + "." + String(PATCH_VERSION));
	MDNS.addServiceTxt("http", "tcp", F("Manufacturer"), "WOEPER");
	MDNS.addServiceTxt("http", "tcp", F("MAC address"), WiFi.macAddress());
	MDNS.addServiceTxt("http", "tcp", F("SDK version"), String(ESP.getSdkVersion()));
	MDNS.addServiceTxt("http", "tcp", F("Temperature sensor"), F("Dual DS18B20"));
	MDNS.addServiceTxt("http", "tcp", F("Active Sensor"), EEP.activesensor ? F("Yes") : F("No"));
	BuildDateTimeString(BootTime, false);
	MDNS.addServiceTxt("http", "tcp", F("Boot Time"), nowTime);
	if (EEP.activesensor == true) {
		MDNS.addService("esensor", "tcp", 80);
		MDNS.addService("esensor", "tcp", EEP.secureport);
		MDNS.addServiceTxt("esensor", "tcp", "Port", String(EEP.secureport));
		MDNS.addServiceTxt("esensor", "tcp", "Status", "Active");
	};
	sketchSpace = ESP.getFreeSketchSpace();
	sketchUsed = ESP.getSketchSize();

	server.begin(80);
	secure.begin(EEP.secureport);				// both servers are handled in loop()
	ArduinoOTA.setHostname(Hostname);
	ArduinoOTA.setPasswordHash(SECRET_OTA_HASH);
	ArduinoOTA.begin();
	if (debug) TELNET.println("Startup Code: OTA service timeslot started.");
	for (int loop = 0; loop < 20; loop++) {		  // Try update OTA in case of crash loop
		ArduinoOTA.handle();
		delay(250);
	};
	if (debug) TELNET.println("Startup Code: OTA service timeslot ended.");

	HistBegin();								// 24 hour history for the chart (RAM + LittleFS), registers /hist and /hist.js
	ReadSensorsBlocking();						// first reading, waits for the sensors (also adds it to the history)
	Pmillis = millis();
	minHit = false;
	maxHit = false;
	http.setReuse(false);
	update.setReuse(false);
	PreviousMinut = minute();
	minutcount = 0;
	if (EEP.updatestatus) {
		EEP.lastupdate = now();
		if (RestoreConfigFromCloud(false) == false)
			HandleEEPROM(WRITE);
	};

	// *******   END OF SETUP *************************

	/**************************************************
	******* URL LIST FOR PORT 1060 ********************
	***************************************************
	*/
	secure.on("/jsond", []() {
		JsonDocument doc;
		secure.client().setNoDelay(true);
		DebugInfo("jsond", true);
		doc["description"] = EEP.description;
		doc["s0"]["cur_temp"] = String(temp[0], 1);
		doc["s0"]["min_temp"] = String(EEP.temp_min[0], 1);
		doc["s0"]["max_temp"] = String(EEP.temp_max[0], 1);
		doc["s1"]["cur_temp"] = String(temp[1], 1);
		doc["s1"]["min_temp"] = String(EEP.temp_min[1], 1);
		doc["s1"]["max_temp"] = String(EEP.temp_max[1], 1);
		serializeJsonPretty(doc, RequestString);
		secure.send(200, "text/plain", RequestString);
	});
	secure.on("/json", []() {
		JsonDocument doc;
		secure.client().setNoDelay(true);
		DebugInfo("json", true);
		doc["description"] = EEP.description;
		doc["cur_temp"] = String(temp[EEP.defaultsensor], 1);
		doc["min_temp"] = String(EEP.temp_min[EEP.defaultsensor], 1);
		doc["max_temp"] = String(EEP.temp_max[EEP.defaultsensor], 1);
		serializeJsonPretty(doc, RequestString);
		secure.send(200, "text/plain", RequestString);
	});

	/**************************************************
	******* URL LIST FOR PORT 80 **********************
	***************************************************
	*/
	UiRegisterAssets();							// /ui.css, /setup.css, /setup.js, /favicon.ico
	server.on("/hexdump", []() {
		DebugInfo("hexdump", false);
		SendHexdumpPage();
	});
	server.on("/live", []() {
		SendLiveJson();
	});
	server.on("/config", []() {
		DebugInfo("config", false);
		SendSetupPage();
	});
	server.on("/status", []() {
		DebugInfo("status", false);
		SendStatusPage();
	});
	server.on("/reset", []() {
		if (timeStatus() == timeSet) {
			tme = now();
			for (int i = 0; i < 2; i++) {
				EEP.temp_min[i] = temp[i];
				EEP.temp_max[i] = temp[i];
				EEP.min_time[i] = tme;
				EEP.max_time[i] = tme;
			};
			HandleEEPROM(WRITE);
			SendResultPage("Minimum and maximum", "Minimum and maximum are reset", "They start again from the current temperatures.", true);
		}
		else {
			SendResultPage("Minimum and maximum", "Not reset", "The device has no time sync yet.", false);
		};
	});
	server.on("/nice", []() {
		SendTemperaturePage();
	});
	server.on("/", []() {
		DebugInfo("", false);
		SendMainPage();
	});
	server.on("/maintenance", []() {
		SendMaintenancePage();
	});
	server.on("/cloudrestore", []() {
		NET_LOCK();
		bool ok = RestoreConfigFromCloud(false);
		NET_UNLOCK();
		if (ok)
			SendResultPage("Restore from the cloud", "Cloud restore finished", "Settings from the cloud copy are now stored on the device.", true, "/maintenance");
		else
			SendResultPage("Restore from the cloud", "Cloud restore failed", "Check the FTP settings in Setup, under Logging &amp; backup.", false, "/maintenance");
	});
	server.on("/cloudbackup", []() {
		NET_LOCK();
		bool ok = SaveConfigToCloud(false);
		NET_UNLOCK();
		if (ok)
			SendResultPage("Back up to the cloud", "Cloud backup finished", "Your settings were sent to the cloud.", true, "/maintenance");
		else
			SendResultPage("Back up to the cloud", "Cloud backup failed", "Check the FTP settings in Setup, under Logging &amp; backup.", false, "/maintenance");
	});
	server.on("/partition", HTTP_GET, []() {		// one-time change to the large update slots (checks first)
		SendPartitionPage();
	});
	server.on("/partition", HTTP_POST, []() {
		PartitionChange();
	});
	FsBackupBegin(server, HistSave);				// /fs, /fs/export, /fs/import: all LittleFS files (saves the chart history first)
	server.on("/restore", HTTP_GET, []() {
		SendRestorePage();
	});
	server.on("/restore", HTTP_POST, []() {
		SendResultPage("Restore from a file", "Restore complete", "The settings from the file are now stored on the device.", true, "/maintenance");
	}, [&]() {
		HTTPUpload& upload = server.upload();
		NET_LOCK();
		if (upload.totalSize != 0) {
			WorkString.clear();
			for (uint32_t i = 0; i < upload.totalSize; i++) {
				WorkString += char(upload.buf[i]);
				if (upload.buf[i] == '\n') {
					int s = WorkString.indexOf('=');
					Parameter = WorkString.substring(0, s);
					Value = WorkString.substring(s + 1, WorkString.indexOf('\n'));
					WorkString.clear();
					ProcessEntry(Parameter, Value);
				};
			};
		};
		NET_UNLOCK();
		HandleEEPROM(WRITE);
	});
	server.on("/backup", HTTP_GET, []() {
		SendBackupPage();
	});
	server.on("/backup", HTTP_POST, []() {
		NET_LOCK();
		BuildConfig();
		sprintf(workChar, "attachment; filename=%s.cnf", Hostname);
		server.sendHeader("Content-Disposition", workChar);
		UiNoDelay();
		server.send(200, "application/text", fileString);
		fileString.clear();
		NET_UNLOCK();
	});
	server.on("/setup", []() {
		int argnumb = 0;
		int offset;
		bool ajax = server.hasArg("ajax");			// the setup page saves in the background and only needs "OK"
		do {
			const String name = server.argName(argnumb);
			const String val = server.arg(argnumb);
			if (debug) {
				TELNET.print(F("SETUP:  |"));
				TELNET.print(name);
				TELNET.print("|=|");
				TELNET.print(val);
				TELNET.println("|");
			};
			if (name == "sqlactive") 		EEP.sqlactive = val.toInt();
			if (name == "language")			EEP.language = val.toInt();
			if (name == "tmpcor0") 			EEP.cor_tmp[0] = val.toFloat();
			if (name == "tmpcor1") 			EEP.cor_tmp[1] = val.toFloat();
			if (name == "secureport")		EEP.secureport = val.toInt();
			if (name == "resetwifi")			EEP.resetwifi = val.toInt();
			if (name == "updateenable")		EEP.updateenable = val.toInt();
			if (name == "forceupdate")		EEP.forceupdate = val.toInt();
			if (name == "showtimeinhtml")	EEP.showtimeinhtml = val.toInt();
			if (name == "autoresetmm")		EEP.autoresetmm = val.toInt();
			if (name == "defaultsensor")		EEP.defaultsensor = val.toInt();
			if (name == "sensorswap")		EEP.sensorswap = val.toInt();
			if (name == "ftpserver") 		val.toCharArray(EEP.ftpserver, sizeof(EEP.ftpserver));
			if (name == "ftpuser") 			val.toCharArray(EEP.ftpuser, sizeof(EEP.ftpuser));
			if (name == "ftppswd") 			val.toCharArray(EEP.ftppswd, sizeof(EEP.ftppswd));
			if (name == "ntp")				val.toCharArray(EEP.ntpserver, sizeof(EEP.ntpserver));
			if (name == "tz")				val.toCharArray(EEP.timezone, sizeof(EEP.timezone));
			if (name == "title") 			val.toCharArray(EEP.description, sizeof(EEP.description));
			if (name == "sqltable0") 		val.toCharArray(EEP.sqltable[0], sizeof(EEP.sqltable[0]));
			if (name == "sqltable1") 		val.toCharArray(EEP.sqltable[1], sizeof(EEP.sqltable[1]));
			if (name == "sqltableM0") 		val.toCharArray(EEP.sqltableM[0], sizeof(EEP.sqltableM[0]));
			if (name == "sqltableM1") 		val.toCharArray(EEP.sqltableM[1], sizeof(EEP.sqltableM[1]));
			if (name == "sqluser") 			val.toCharArray(EEP.sqluser, sizeof(EEP.sqluser));
			if (name == "sqlpswd") 			val.toCharArray(EEP.sqlpswd, sizeof(EEP.sqlpswd));
			if (name == "sensorname0") 		val.toCharArray(EEP.sensorname[0], sizeof(EEP.sensorname[0]));
			if (name == "sensorname1") 		val.toCharArray(EEP.sensorname[1], sizeof(EEP.sensorname[1]));
			if (name == "sqlserver") 		val.toCharArray(EEP.sqlserver, sizeof(EEP.sqlserver));
			if (name.startsWith("hcolor")) {
				int ci = name.charAt(6) - '0';
				if (ci >= 0 && ci < 6) val.toCharArray(EEP.htmlcolors[ci], sizeof(EEP.htmlcolors[0]));
			};
			if (name == "activesensor") {
				EEP.activesensor = val.toInt();
				MDNS.addServiceTxt("http", "tcp", F("Active Sensor"), EEP.activesensor ? F("Yes") : F("No"));

			};
			if (name == "reboot") {
				if (val.toInt() == 1) {
					HandleEEPROM(WRITE);
					if (ajax) {
						UiNoDelay();
						server.send(200, "text/plain", "OK");
					}
					else SendResultPage("Restart", "Restarting the device", "It is back in about 15 seconds.", true);
					HistSave();
					delay(1000);
					ESP.restart();
				};
			};
		} while (argnumb++ < (server.args() - 1));
		HandleEEPROM(WRITE);
		if (ajax) {
			UiNoDelay();
			server.send(200, "text/plain", "OK");
		}
		else SendResultPage("Setup", "Settings saved", "Your changes are stored on the device.", true);
	});
	ArduinoOTA.onStart([]() {
		if (debug) TELNET.print(F("OTA Update: Started\r\n"));
		HistSave();
	});
	ArduinoOTA.onEnd([]() {
		if (debug) TELNET.print(F("OTA Update: Ended\r\n"));
		delay(1000);
		EEP.lastupdate = now();
		EEP.updatestatus = true;
		HandleEEPROM(WRITE);
		delay(2000);
		if (debug) TELNET.print(F("OTA Update: Rebooting\r\n"));
		ESP.restart();
	});
	ArduinoOTA.onError([](ota_error_t error) {
		if (debug) TELNET.printf("OTA Update: Error = %d\r\n", error);
	});
	ArduinoOTA.onProgress([](unsigned int progress, unsigned int total) {
	});

	xTaskCreatePinnedToCore(NetWorker, "netjobs", 16384, NULL, 1, &netTask, 0);
}

/******************************************************
******* LOOP RESPOND TO USER REQUEST ******************
*******************************************************
*/
void loop() {

	secure.handleClient();
	server.handleClient();
	ArduinoOTA.handle();
	xSemaphoreTakeRecursive(logMutex, portMAX_DELAY);
	SerialAndTelnet.handle();
	xSemaphoreGiveRecursive(logMutex);
	SensorPoll();								// picks up the readings about 750 ms after SensorStart()
	if (PreviousSecond != second()) {
		PreviousSecond = second();
		if (EEP.forceupdate) {
			if (debug) TELNET.println(F("Main Loop: Force update is actived"));
			EEP.forceupdate = false;
			HandleEEPROM(WRITE);
			NetJob(JOB_UPDATE_FORCED);
		};
		if ((second() % 5) == 0) {
			freeheap = ESP.getFreeHeap();
		}
		if ((second() % 20) == 0) {
			if (!sensorPending) SensorStart();		// starts one conversion for both sensors, does not wait
			if (debug) {
				TELNET.print(F("Main Loop: Hostname = "));
				TELNET.println(WiFi.getHostname());
				TELNET.print(F("Main Loop: IP Address = "));
				TELNET.println(WiFi.localIP().toString());
				TELNET.print(F("Main Loop: Free heap = "));
				TELNET.println(freeheap);
				TELNET.print(F("Main Loop: Update status = "));
				TELNET.println((EEP.updatestatus == 1 ? "ACTIVE" : "DISABLED"));
				TELNET.print(F("Main Loop: Time status = "));
				if (timeStatus() == timeNotSet)  TELNET.println("NOT SET");
				if (timeStatus() == timeNeedsSync)  TELNET.println("NEED SYNC");
				if (timeStatus() == timeSet)  TELNET.println("SYNCED");
				TELNET.printf("Main Loop: Current time = %02d:%02d:%02d\r\n", hour(), minute(), second());
			};
		};
	};
	if (minute() != PreviousMinut) {
		PreviousMinut = minute();
		uint32_t jobs = 0;
		if (minute() == 0 && hour() != 0) jobs |= JOB_SQL_DAY;
		if (hour() == 23 && minute() == 59) {
			if (EEP.autoresetmm == true) {
				/* the daily summary is computed by the SQL server from the 5 minute rows,
				   so today's minimum and maximum can start again right away */
				jobs |= JOB_SQL_DAY;
				EEP.temp_min[0] = temp[0];
				EEP.temp_max[0] = temp[0];
				EEP.temp_max[1] = temp[1];
				EEP.temp_min[1] = temp[1];
				tme = now();
				EEP.min_time[0] = tme;
				EEP.min_time[1] = tme;
				EEP.max_time[0] = tme;
				EEP.max_time[1] = tme;
				HandleEEPROM(WRITE);
			};
		};
		if (EEP.sqlactive && ((minute() % 5) == 0) && (timeStatus() == timeSet)) jobs |= JOB_SQL_LOG;
		if (((minute() % 20) == 2) && EEP.updateenable && (Bootuptime_min > 5)) jobs |= JOB_UPDATE;
		if (((minute() % 20) == 4) && EEP.updatestatus && (Bootuptime_min > 1)) jobs |= JOB_SQL_CONFIG;
		if ((minute() % 20) == 8) jobs |= JOB_CLOUD_SYNC;
		if (minute() == 30) {						// hourly: what the chart history holds, and the LittleFS partition
			HistLogState("hourly");
			HistLogFs("hourly");
		};
		if (jobs) NetJob(jobs);
	};
	esp_task_wdt_reset();
}

/******************************************************
******* NETWORK WORKER ********************************
*******************************************************
*/
static void NetJob(uint32_t jobs)
{
	jobTime = now();
	if (debug) TELNET.printf("NetJob: posted jobs 0x%02lX\r\n", (unsigned long)jobs);
	if (netTask) xTaskNotify(netTask, jobs, eSetBits);
}

static void NetWorker(void* arg)
{
	uint32_t jobs;

	for (;;) {
		xTaskNotifyWait(0, 0xFFFFFFFFUL, &jobs, portMAX_DELAY);
		uint32_t ms = millis();
		NET_LOCK();
		if (jobs & JOB_SQL_LOG) {
			writeToSQL(0, false);
			writeToSQL(1, false);
		};
		if (jobs & JOB_SQL_DAY) {
			writeToSQL(0, true);
			writeToSQL(1, true);
		};
		if (jobs & (JOB_UPDATE | JOB_UPDATE_FORCED))
			CheckIfUpdatePossible((jobs & JOB_UPDATE_FORCED) != 0);
		if (jobs & JOB_SQL_CONFIG) {
			SendConfigToSQL();
			EEP.updatestatus = false;
			HandleEEPROM(WRITE);
		};
		if (jobs & JOB_CLOUD_SYNC) {
			RestoreConfigFromCloud(true);
			SaveConfigToCloud(true);
		};
		NET_UNLOCK();
		if (debug) TELNET.printf("NetWorker: jobs 0x%02lX done in %lu ms (web pages kept answering meanwhile)\r\n",
			(unsigned long)jobs, (unsigned long)(millis() - ms));
	};
}

/* Date and time parts of a TimeLib time (local time counted as if it were UTC), without TimeLib's shared cache,
   so the network worker can use it while loop() also works with dates. */
static void TimeParts(time_t t, struct tm* tmv)
{
	gmtime_r(&t, tmv);
}

/******************************************************
******* TELNET CONNECTION STARTED *********************
*******************************************************
*/
static void telnetConnected() {
	TELNET.flush();
	debug = true;
}

/******************************************************
******* TELNET CONNECTION STOPED **********************
*******************************************************
*/
static void telnetDisconnected() {
	debug = false;
}

/******************************************************
******* READ SENSOR VALUES AND REPORT ERROR RECOVERY **
*******************************************************
*/
/*
 * Both DS18B20 are on one bus, so one conversion request covers both. In the main loop SensorStart() only
 * starts the conversion and SensorPoll() reads both results about 750 ms later, so the web servers keep
 * answering instead of waiting two seconds every 20 seconds. EEP.sensorswap swaps the two modules.
 */
static void SensorStart(void)
{
	sensors.setWaitForConversion(false);
	sensors.requestTemperatures();
	sensorStart = millis();
	sensorPending = true;
}

static void SensorPoll(void)
{
	if (!sensorPending) return;
	if (millis() - sensorStart < (uint32_t)(800 >> (12 - sensors.getResolution()))) return;
	sensorPending = false;
	float r[2];
	for (int i = 0; i < 2; i++) r[i] = sensors.getTempC(Thermometer[EEP.sensorswap ? 1 - i : i]);
	if (r[0] == DEVICE_DISCONNECTED_C || r[1] == DEVICE_DISCONNECTED_C) {
		if (debug) TELNET.printf("ReadSensor: sensor %s not answering, retry %d\r\n",
			(r[0] == DEVICE_DISCONNECTED_C) ? "0" : "1", sensorFails + 1);
		if (++sensorFails > 20) ESP.restart();
		SensorStart();								// try again straight away, without blocking
		return;
	};
	sensorFails = 0;
	SensorStore(0, r[0]);
	SensorStore(1, r[1]);
	HistAdd(temp[0], temp[1]);
}

/* Once at boot: waits for the sensors, with the same retries as before. */
static void ReadSensorsBlocking(void)
{
	int counter = 0;
	float r[2];
	do {
		sensors.setWaitForConversion(true);
		sensors.requestTemperatures();
		for (int i = 0; i < 2; i++) r[i] = sensors.getTempC(Thermometer[EEP.sensorswap ? 1 - i : i]);
		if (counter++ > 10) delay(3000);
		if (counter > 20) ESP.restart();
	} while (r[0] == DEVICE_DISCONNECTED_C || r[1] == DEVICE_DISCONNECTED_C);
	SensorStore(0, r[0]);
	SensorStore(1, r[1]);
	HistAdd(temp[0], temp[1]);
}

/* One good reading: correction, minimum and maximum tracking, debug output. */
static void SensorStore(int i, float raw)
{
	float t = raw + EEP.cor_tmp[i];
	temp[i] = t;
	LedSet(i, t);									// the 7-segment picture (LedSegments.h), for the main page and add-ons
	if (timeStatus() == timeSet) {
		bool save = false;
		if (t < EEP.temp_min[i]) {
			EEP.temp_min[i] = t;
			EEP.min_time[i] = now();
			save = true;
		};
		if (t > EEP.temp_max[i]) {
			EEP.temp_max[i] = t;
			EEP.max_time[i] = now();
			save = true;
		};
		if (save) HandleEEPROM(WRITE);
	};
	temp_prev[i] = t;
	if (debug) TELNET.printf("ReadSensor: Current temperature sensor %d = %.1f\xC2\xB0" "C\r\n", i, t);
}

/******************************************************
** BUILD CONFIG FILE **********************************
*******************************************************
*/
static void BuildConfig(void) {
	int offset;
	char schedule[25]{};

	fileString = "HOSTNAME=" + String(Hostname);
	fileString += "\nPAGETITLE=" + String(EEP.description);
	fileString += "\nSENSORNAME0=" + String(EEP.sensorname[0]);
	fileString += "\nSENSORNAME1=" + String(EEP.sensorname[1]);
	fileString += "\nVERSION=";
	fileString += String(int(MAJOR_VERSION));
	fileString += ".";
	fileString += String(int(MINOR_VERSION));
	fileString += ".";
	fileString += String(int(PATCH_VERSION));
	fileString += "\nACTIVESENSOR=" + String(EEP.activesensor);
	fileString += "\nUPDATEENABLE=" + String(EEP.updateenable);
	fileString += "\nCORTMP0=" + String(EEP.cor_tmp[0]);
	fileString += "\nCORTMP1=" + String(EEP.cor_tmp[1]);
	if (EEP.autoresetmm == false) {
		fileString += "\nTEMPMIN0=" + String(EEP.temp_min[0]);
		fileString += "\nTEMPMIN1=" + String(EEP.temp_min[1]);
		fileString += "\nTEMPMAX0=" + String(EEP.temp_max[0]);
		fileString += "\nTEMPMAX1=" + String(EEP.temp_max[1]);
		fileString += ConvertFromTimeElement(EEP.min_time[0], "TIMEMIN0");
		fileString += ConvertFromTimeElement(EEP.min_time[1], "TIMEMIN1");
		fileString += ConvertFromTimeElement(EEP.max_time[0], "TIMEMAX0");
		fileString += ConvertFromTimeElement(EEP.max_time[1], "TIMEMAX1");
	};
	fileString += "\nAUTORESETMM=" + String(EEP.autoresetmm);
	fileString += "\nDEFAULTSENSOR=" + String(EEP.defaultsensor);
	fileString += "\nSENSORSWAP=" + String(EEP.sensorswap);
	fileString += "\nLANGUAGE=" + String(EEP.language);
	fileString += "\nHCOLOR0=" + String(EEP.htmlcolors[0]);
	fileString += "\nHCOLOR1=" + String(EEP.htmlcolors[1]);
	fileString += "\nHCOLOR2=" + String(EEP.htmlcolors[2]);
	fileString += "\nHCOLOR3=" + String(EEP.htmlcolors[3]);
	fileString += "\nHCOLOR4=" + String(EEP.htmlcolors[4]);
	fileString += "\nHCOLOR5=" + String(EEP.htmlcolors[5]);
	fileString += "\nSHOWTIMEINHTML=" + String(EEP.showtimeinhtml);
	fileString += "\nSQLACTIVE=" + String(EEP.sqlactive);
	fileString += "\nSECUREPORT=" + String(EEP.secureport);
	fileString += "\nNTPSERVER=" + String(EEP.ntpserver);
	fileString += "\nTIMEZONE=" + String(EEP.timezone);
	fileString += "\nFTPSERVER=" + String(EEP.ftpserver);
	fileString += "\nFTPUSER=" + String(EEP.ftpuser);
	fileString += "\nFTPPSWD=" + String(EEP.ftppswd);
	fileString += "\nSQLSERVER=" + String(EEP.sqlserver);
	fileString += "\nSQLTABLE0=" + String(EEP.sqltable[0]);
	fileString += "\nSQLTABLE1=" + String(EEP.sqltable[1]);
	fileString += "\nSQLTABLE0M=" + String(EEP.sqltableM[0]);
	fileString += "\nSQLTABLE1M=" + String(EEP.sqltableM[1]);
	fileString += "\nSQLUSER=" + String(EEP.sqluser);
	fileString += "\nSQLPWD=" + String(EEP.sqlpswd);
	fileString += "\n";
}


/******************************************************
** CONVERT TIMESTRING TO TIME ELEMENT *****************
*******************************************************
*/

static time_t ConvertToTimeElement(char* tempstr)
{
	tmElements_t ttm{};
	int dd, mm, yy, HH, MM, SS;

	int r = sscanf(tempstr, "%d/%d/%d %d:%d:%d", &dd, &mm, &yy, &HH, &MM, &SS);
	if (r == 6) {
		ttm.Year = yy - 1970;
		ttm.Month = mm;
		ttm.Day = dd;
		ttm.Hour = HH;
		ttm.Minute = MM;
		ttm.Second = SS;
		return(makeTime(ttm));
	};
	return((time_t)0);
};


/******************************************************
** CONVERT TIMESTRING FROM TIME ELEMENT ***************
*******************************************************
*/

static char* ConvertFromTimeElement(time_t timestamp, const char* sel) {

	struct tm tp;
	TimeParts(timestamp, &tp);
	sprintf(workChar, "\n%s=%d/%d/%4d %02d:%02d:%02d",
		sel,
		tp.tm_mday,
		tp.tm_mon + 1,
		tp.tm_year + 1900,
		tp.tm_hour,
		tp.tm_min,
		tp.tm_sec);
	return(workChar);
};

/******************************************************
******* BUILD DATE TIME STRING ************************
*******************************************************
*/
static void BuildDateTimeString(time_t dtime, bool shortmode)
{
	char TempString[40];
	if (shortmode) {
		sprintf(TempString, "%3s %d %3s %4d %02d:%02d:%02d",
			CalculateWeekDay(weekday(dtime)),
			day(dtime),
			CalculateMonth(month(dtime)),
			year(dtime),
			hour(dtime),
			minute(dtime),
			second(dtime));
	};
	if (!shortmode) {
		sprintf(TempString, "%d %3s %4d %02d:%02d",
			day(dtime),
			CalculateMonth(month(dtime)),
			year(dtime),
			hour(dtime),
			minute(dtime));
	};
	strcpy(nowTime, TempString);
}


/*******************************************************
 ******* WEEKDAY CALCULATION ***************************
 *******************************************************
*/
static const char* CalculateWeekDay(int WeekDay)
{
	const char* WeekDays_US[] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
	const char* WeekDays_FR[] = { "Dim", "Lun", "Mar", "Mer", "Jeu", "Ven", "Sam" };
	const char* WeekDays_NL[] = { "Zon", "Maa", "Din", "Woe", "Don", "Vri", "Zat" };
	if (EEP.language < 1 || EEP.language > 3) EEP.language = 1;
	if (EEP.language == LAN_US) return WeekDays_US[WeekDay - 1];
	if (EEP.language == LAN_FR) return WeekDays_FR[WeekDay - 1];
	if (EEP.language == LAN_NL) return WeekDays_NL[WeekDay - 1];
	return(NULL);
}

/******************************************************
 ******* CALCULATE MONTH STRING ***********************
 ******************************************************
*/
static const char* CalculateMonth(int Month)
{
	const char* MonthDays_US[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
	const char* MonthDays_FR[] = { "Jan", "Fev", "Mar", "Avr", "Mai", "Jun", "Jul", "Aou", "Sep", "Oct", "Nov", "Dec" };
	const char* MonthDays_NL[] = { "Jan", "Feb", "Mrt", "Arp", "Mei", "Jun", "Jul", "Aug", "Sep", "Okt", "Nov", "Dec" };
	if (EEP.language < 1 || EEP.language > 3) EEP.language = 1;
	if (EEP.language == LAN_US) return MonthDays_US[Month - 1];
	if (EEP.language == LAN_FR) return MonthDays_FR[Month - 1];
	if (EEP.language == LAN_NL) return MonthDays_NL[Month - 1];
	return(NULL);
}


/******************************************************
**** GET NTP TIME PROCESSOR ***************************
*******************************************************
*/
static time_t timesyncer(void) {
	tmElements_t timeinfo{};
	tm timel;
	configTzTime(EEP.timezone, EEP.ntpserver);
	if (!getLocalTime(&timel)) {
		return((time_t)NULL);
	}
	timeinfo.Day = timel.tm_mday;
	timeinfo.Month = timel.tm_mon + 1;
	timeinfo.Year = timel.tm_year - 70;
	timeinfo.Hour = timel.tm_hour;
	timeinfo.Minute = timel.tm_min;
	timeinfo.Second = timel.tm_sec;
	daylightsavingstate = timel.tm_isdst;
	return(makeTime(timeinfo));
}

/******************************************************
** CALLED WHEN ENTERING WIFI SETUP ********************
*******************************************************
*/
static void configModeCallback(WiFiManager* myWiFiManager) {}

/******************************************************
******* SEND CONFIG to SQL*****************************
*******************************************************
*/
static void SendConfigToSQL(void) {

	if (debug) Serial.println("WriteToSQL: Start report to MySQL");
	char REPORT_DATA[] = "INSERT INTO woeper.updates (time,hostname,title,ssid,pwd,version,ip,gw,dns) VALUES ('%s','%s','%s','%s','%s','%s','%s','%s','%s')";
	char query[2048];
	char ver[8];
	char ipa[16];
	char ipg[16];
	char ipd[16];
	char updtime[40];
	IPAddress sql_server;

	WiFi.hostByName(EEP.sqlserver, sql_server);
	if (conn.connect(sql_server, 3306, EEP.sqluser, EEP.sqlpswd, NULL)) {
		if (debug) Serial.println("WriteToSQL: Connection opened to MySQL");
		delay(500);
		MySQL_Cursor* cur_mem = new MySQL_Cursor(&conn);
		sprintf(ver, "%d.%d.%d", MAJOR_VERSION, MINOR_VERSION, PATCH_VERSION);
		strcpy(ipa, WiFi.localIP().toString().c_str());
		strcpy(ipg, WiFi.gatewayIP().toString().c_str());
		strcpy(ipd, WiFi.dnsIP(0).toString().c_str());
		struct tm tp;
		TimeParts(EEP.lastupdate, &tp);
		sprintf(updtime, "%04d-%02d-%02d %02d:%02d:%02d", tp.tm_year + 1900, tp.tm_mon + 1, tp.tm_mday, tp.tm_hour, tp.tm_min, tp.tm_sec);
		sprintf(query, REPORT_DATA, updtime, Hostname, EEP.description, SavedSSID, SavedPWD, ver, ipa, ipg, ipd);
		if (debug) Serial.printf("WriteToSQL: %s\n\r", query);
		bool result = cur_mem->execute(query);
		delete cur_mem;
		if (debug) TELNET.printf("WriteToSQL: Data write %s.\r\n", result ? "successful" : "failed");
	}
	else {
		if (debug) Serial.println("WriteToSQL: Connection failed.");
	};
	conn.close();
	fileString.clear();
}


/******************************************************
 ** CLEAR FULL EEPROM *********************************
 ******************************************************
 */
static void ClearEEPROM(void) {
	bool result;
	xSemaphoreTakeRecursive(eepMutex, portMAX_DELAY);
	EEPROM.begin(sizeof(EEP) + 4);
	for (uint32_t offset = 0; offset < sizeof(EEP); offset++)
		EEPROM.write(EEPROM_START + offset, 0);
	result = EEPROM.commit();
	EEPROM.end();
	xSemaphoreGiveRecursive(eepMutex);
	if (debug) {
		TELNET.print(F("ClearEEPROM: Erase "));
		TELNET.println(result ? F("completed") : F("failed"));
	};
}


/******************************************************
 ** HANDLE EEPROM TRANSFER   **************************
 ******************************************************
 */
static bool HandleEEPROM(bool RW) {

	uint32_t crc32c, crc32r;
	byte EEPCRC[sizeof(EEP)]{};
	uint32_t offset;

	crc32c = 0;
	crc32r = 0;
	xSemaphoreTakeRecursive(eepMutex, portMAX_DELAY);
	EEPROM.begin(sizeof(EEP) + 4);
	if (RW) {
		if (debug) TELNET.println(F("HandleEEPROM: Writing request."));
		EEPROM.put(EEPROM_START, EEP);
		for (offset = 0; offset < sizeof(EEP); offset++)
			EEPCRC[offset] = EEPROM.read(EEPROM_START + offset);
		crc32c = esp_crc32_be(0, EEPCRC, sizeof(EEP));
		if (crc32c == 0) crc32c++;
		EEPROM.get(EEPROM_START + sizeof(EEP), crc32r);
		if (crc32r != crc32c) {
			EEPROM.put(EEPROM_START + sizeof(EEP), crc32c);
			bool rt = EEPROM.commit();
			if (debug) TELNET.printf("HandleEEPROM: Updated : %s\r\n", rt ? "OK" : "ERROR");
			crc32r = crc32c;
		}
		else if (debug) TELNET.println(F("HandleEEPROM: Nothing changed"));
	}
	else {
		if (debug) TELNET.println(F("HandleEEPROM: Reading request."));
		EEPROM.get(EEPROM_START, EEP);
		EEPROM.get(EEPROM_START + sizeof(EEP), crc32r);
		for (offset = 0; offset < sizeof(EEP); offset++)
			EEPCRC[offset] = EEPROM.read(EEPROM_START + offset);
		crc32c = esp_crc32_be(0, EEPCRC, sizeof(EEP));
		if (EEP.signature != EEPsignature) {
			crc32c = 1;
			if (debug) TELNET.println(F("HandleEEPROM: Signature not found need reset."));
		};
	};
	EEPROM.end();
	xSemaphoreGiveRecursive(eepMutex);
	if (debug) {
		if (!RW) {
			TELNET.printf("HandleEEPROM: CRC readed = %04X\r\n", crc32r);
			TELNET.printf("HandleEEPROM: CRC calculated = %04X\r\n", crc32c);
		};
		TELNET.printf("HandleEEPROM: Returning : %s\r\n", crc32r != crc32c ? "ERROR" : "OK");
	};
	return(crc32r != crc32c);
}

/******************************************************
 *** RESTORE CONFIG FROM CLOUD ************************
 ******************************************************
 */
static bool RestoreConfigFromCloud(bool forced)
{
	int retcode;
	char url[160];
	char buffer[256];
	char ftpfilename[80];
	IPAddress ftpip;

	update.setUserAgent(MyID);
	if (forced) {
		sprintf(url, "http://update.woeper.be/Configs/%s.setup", Hostname);
		update.begin(client, url);
		int httpCode = update.GET();
		if (httpCode != HTTP_CODE_OK) {
			if (debug) TELNET.print(F("Load Config: No request found!\r\n"));
			return(false);
		};
		if (debug) TELNET.print(F("Load Config: Request found!\r\n"));
		if (debug) {
			FTPLogger::setOutput(TELNET);
			FTPLogger::setLogLevel(LOG_INFO);
		};
		WiFi.hostByName(EEP.ftpserver, ftpip);
		if (ftpclient.begin(ftpip, EEP.ftpuser, EEP.ftppswd)) {
			sprintf(ftpfilename, "%s.setup", Hostname);
			ftpclient.remove(ftpfilename);
			ftpclient.end();
		};
	};
	if (debug) TELNET.println(F("Cloud Restore: Started."));
	sprintf(url, "http://update.woeper.be/Configs/%s.cnf", Hostname);
	if (!update.begin(client, url)) return(false);
	retcode = update.GET();
	if (retcode > 0) {
		if (retcode == HTTP_CODE_OK) {
			int len = update.getSize();
			WiFiClient* stream = update.getStreamPtr();
			while (update.connected() && (len > 0 || len == -1)) {
				size_t size = stream->available();
				if (size > 0) {
					int c = stream->readBytesUntil('\n', buffer, 256);
					buffer[c] = '\0';
					WorkString = buffer;
					int s = WorkString.indexOf('=');
					Parameter = WorkString.substring(0, s);
					Value = WorkString.substring(s + 1, WorkString.length());
					WorkString.clear();
					ProcessEntry(Parameter, Value);
					size -= c;
				}
				else {
					stream->stop();
					update.end();
					break;
				};
			};
		}
		else return(false);
	}
	else return(false);
	if (debug) TELNET.println(F("Cloud Restore: Terminated."));
	HandleEEPROM(WRITE);
	return(true);
}

/******************************************************
** PROCESS ENTRY IN STORAGE****************************
*******************************************************
*/
static void ProcessEntry(String Parameter, String Value) {

	int offset;
	char schedule[25];

	if (debug) TELNET.printf("Process Entry : |%s|=|%s|\r\n", Parameter.c_str(), Value.c_str());

	if (Parameter.equals("CORTMP0")) EEP.cor_tmp[0] = Value.toFloat();
	if (Parameter.equals("CORTMP1")) EEP.cor_tmp[1] = Value.toFloat();
	if (Parameter.equals("TEMPMIN0")) EEP.temp_min[0] = Value.toFloat();
	if (Parameter.equals("TEMPMAX0")) EEP.temp_max[0] = Value.toFloat();
	if (Parameter.equals("TEMPMIN1")) EEP.temp_min[1] = Value.toFloat();
	if (Parameter.equals("TEMPMAX1")) EEP.temp_max[1] = Value.toFloat();
	if (Parameter.equals("TIMEMIN0")) {
		Value.toCharArray(workChar, Value.length());
		EEP.min_time[0] = ConvertToTimeElement(workChar);
	};
	if (Parameter.equals("TIMEMAX0")) {
		Value.toCharArray(workChar, Value.length());
		EEP.max_time[0] = ConvertToTimeElement(workChar);
	};
	if (Parameter.equals("TIMEMIN1")) {
		Value.toCharArray(workChar, Value.length());
		EEP.min_time[1] = ConvertToTimeElement(workChar);
	};
	if (Parameter.equals("TIMEMAX1")) {
		Value.toCharArray(workChar, Value.length());
		EEP.max_time[1] = ConvertToTimeElement(workChar);
	};
	if (Parameter.equals("LANGUAGE")) EEP.language = Value.toInt();
	if (Parameter.equals("SQLACTIVE")) EEP.sqlactive = Value.toInt();
	if (Parameter.equals("ACTIVESENSOR")) EEP.activesensor = Value.toInt();
	if (Parameter.equals("SENSORSWAP")) EEP.sensorswap = Value.toInt();
	if (Parameter.equals("DEFAULTSENSOR")) EEP.defaultsensor = Value.toInt();
	if (Parameter.equals("SECUREPORT")) EEP.secureport = Value.toInt();
	if (Parameter.equals("UPDATEENABLE")) EEP.updateenable = Value.toInt();
	if (Parameter.equals("AUTORESETMM")) EEP.autoresetmm = Value.toInt();
	if (Parameter.equals("FTPSERVER")) Value.toCharArray(EEP.ftpserver, Value.length() + 1);
	if (Parameter.equals("FTPUSER")) Value.toCharArray(EEP.ftpuser, Value.length() + 1);
	if (Parameter.equals("FTPPSWD")) Value.toCharArray(EEP.ftppswd, Value.length() + 1);
	if (Parameter.equals("PAGETITLE")) Value.toCharArray(EEP.description, Value.length() + 1);
	if (Parameter.equals("HCOLOR0")) Value.toCharArray(EEP.htmlcolors[0], Value.length() + 1);
	if (Parameter.equals("HCOLOR1")) Value.toCharArray(EEP.htmlcolors[1], Value.length() + 1);
	if (Parameter.equals("HCOLOR2")) Value.toCharArray(EEP.htmlcolors[2], Value.length() + 1);
	if (Parameter.equals("HCOLOR3")) Value.toCharArray(EEP.htmlcolors[3], Value.length() + 1);
	if (Parameter.equals("HCOLOR4")) Value.toCharArray(EEP.htmlcolors[4], Value.length() + 1);
	if (Parameter.equals("HCOLOR5")) Value.toCharArray(EEP.htmlcolors[5], Value.length() + 1);
	if (Parameter.equals("SHOWTIMEINHTML")) EEP.showtimeinhtml = Value.toInt();
	if (Parameter.equals("NTPSERVER")) Value.toCharArray(EEP.ntpserver, Value.length() + 1);
	if (Parameter.equals("TIMEZONE")) Value.toCharArray(EEP.timezone, Value.length() + 1);
	if (Parameter.equals("SQLSERVER")) Value.toCharArray(EEP.sqlserver, Value.length() + 1);
	if (Parameter.equals("SQLTABLE0")) Value.toCharArray(EEP.sqltable[0], Value.length() + 1);
	if (Parameter.equals("SQLTABLE1")) Value.toCharArray(EEP.sqltable[1], Value.length() + 1);
	if (Parameter.equals("SQLTABLE0M")) Value.toCharArray(EEP.sqltableM[0], Value.length() + 1);
	if (Parameter.equals("SQLTABLE1M")) Value.toCharArray(EEP.sqltableM[1], Value.length() + 1);
	if (Parameter.equals("SQLUSER")) Value.toCharArray(EEP.sqluser, Value.length() + 1);
	if (Parameter.equals("SQLPWD")) Value.toCharArray(EEP.sqlpswd, Value.length() + 1);
	if (Parameter.equals("SENSORNAME0")) Value.toCharArray(EEP.sensorname[0], Value.length() + 1);
	if (Parameter.equals("SENSORNAME1")) Value.toCharArray(EEP.sensorname[1], Value.length() + 1);
};



/******************************************************
 **  SAVE CONFIG TO CLOUD *****************************
 ******************************************************
 */
static bool SaveConfigToCloud(bool request) {

	char ftpfilename[80];
	char url[160];
	IPAddress ftpip;

	update.setUserAgent(MyID);
	if (request) {
		sprintf(url, "http://update.woeper.be/Configs/%s.request", Hostname);
		update.begin(client, url);
		int httpCode = update.GET();
		if (httpCode != HTTP_CODE_OK) {
			if (debug) TELNET.print(F("Save Config: No request found!\r\n"));
			return(false);
		};
	};
	if (debug) {
		FTPLogger::setOutput(TELNET);
		FTPLogger::setLogLevel(LOG_INFO);
	};
	WiFi.hostByName(EEP.ftpserver, ftpip);
	if (ftpclient.begin(ftpip, EEP.ftpuser, EEP.ftppswd)) {
		if (request) {
			sprintf(ftpfilename, "%s.request", Hostname);
			ftpclient.remove(ftpfilename);
		};
		sprintf(ftpfilename, "%s.cnf", Hostname);
		ftpclient.remove(ftpfilename);
		FTPFile ftpfile = ftpclient.open(ftpfilename, WRITE_MODE);
		BuildConfig();
		size_t writelen = ftpfile.print(fileString);
		if (debug) TELNET.printf("FTP INFO - %d bytes written\r\n", writelen);
		if (writelen != fileString.length()) {
			if (debug) TELNET.print("FTP ERROR: File not fully written\r\n");
			return(false);
		};
		ftpfile.close();
	}
	else return(false);
	ftpclient.end();
	return(true);
};


/******************************************************
 ** START UPTIME COUNTER ******************************
 ******************************************************
 */
static void StartupLiveTime(void) {
	Bootuptime_day = 0;
	Bootuptime_hour = 0;
	Bootuptime_min = 0;
	live.attach(60, LiveTicker);
}

/******************************************************
 ** GET UPTIME COUNTER ********************************
 ******************************************************
 */
static String GetLiveTime(void) {

	char LiveTime[40];

	sprintf(LiveTime, "%d Days %d Hours %d Minutes", Bootuptime_day, Bootuptime_hour, Bootuptime_min);
	return(LiveTime);
}


/******************************************************
******* WIFI IS CONNECTED *****************************
*******************************************************
*/
static void WiFiStationConnected(WiFiEvent_t event, WiFiEventInfo_t info) {
	TELNET.println("WiFi Event: Connected to AP successfully!");
}

/******************************************************
******* WIFI GOT IP ***********************************
*******************************************************
*/
static void WiFiGotIP(WiFiEvent_t event, WiFiEventInfo_t info) {
	TELNET.println(F("WiFi Event: WiFi connected"));
	TELNET.print(F("WiFi Event: IP address: "));
	TELNET.println(WiFi.localIP());
	WiFiErrorReportingArmed = false;
	WiFi.setSleep(false);
}

/*******************************************************
******* WIFI LOST CONNECTION ***************************
********************************************************
*/
static void WiFiStationDisconnected(WiFiEvent_t event, WiFiEventInfo_t info) {
	TELNET.println(F("WiFi Event: Disconnected from WiFi"));
	TELNET.printf("WiFi Event: Reason: %d, %s\r\n", info.wifi_sta_disconnected.reason, WiFiReasonText(info.wifi_sta_disconnected.reason));
	if (WiFiErrorReportingArmed != true) {
		WifiReconnections++;
		WiFiErrorReportingArmed = true;
		LastWifiError = info.wifi_sta_disconnected.reason;
	};
	TELNET.println(F("WiFi Event: Trying to Reconnect"));
	WiFi.begin(SavedSSID, SavedPWD);
}

/******************************************************
 **  UPTIME COUNTER TICKER ****************************
 ******************************************************
 */
static void LiveTicker(void) {
	Bootuptime_min++;
	if (Bootuptime_min == 60) {
		Bootuptime_min = 0;
		Bootuptime_hour++;
	};
	if (Bootuptime_hour == 24) {
		Bootuptime_hour = 0;
		Bootuptime_day++;
	};
}


/******************************************************
 **  HEX DUMP EEP STORAGE *****************************
 ******************************************************
 */
static void HexDumpEEP(void) {

	int row = 0;
	unsigned int x;
	int offset = 0;
	char ascii[17];
	int asciioffset = 0;
	char subs[40];

	xSemaphoreTakeRecursive(eepMutex, portMAX_DELAY);
	EEPROM.begin(sizeof(EEP) + 4);
	sprintf(subs, "\r\n%04X", 0);
	webString += subs;
	for (offset = 0; offset < (sizeof(EEP) + 4); offset++) {
		x = EEPROM.read(EEPROM_START + offset);
		sprintf(subs, " %02X", x);
		webString += subs;
		if (x > 0x7e) x = '.';
		if (x < 0x20) x = '.';
		if (x == 0x3c) x = '.';
		if (x == 0x3e) x = '.';
		ascii[asciioffset++] = x;
		row++;
		if (row == 16) {
			row = 0;
			asciioffset = 0;
			ascii[16] = '\0';
			sprintf(subs, " %s\r\n%04X", ascii, offset + 1);
			webString += subs;
			SFlush();								// sends a packet when about 1.4 KB is ready
		};
	};
	ascii[asciioffset] = '\0';
	while (row < 16) {
		row++;
		webString += "   ";
	};
	for (int sl = strlen(ascii); sl < 16; sl++) strcat(ascii, " ");
	sprintf(subs, " %s\r\n", ascii);
	webString += subs;
	EEPROM.end();
	xSemaphoreGiveRecursive(eepMutex);
};

/******************************************************
 ** WRITE DATA TO SQL SERVER **************************
 ******************************************************
 */
static void writeToSQL(uint8_t selected_sensor, bool is_min_max)
{
	char INSERT_DATA[] = "INSERT INTO %s (time, temp, min, max) VALUES ('%s',%.1f,%.1f,%.1f)";
	char INSERT_DATA_M[] = "INSERT INTO %s "
		"(`time`, `min`, `max`, `average`, `count`) "
		"SELECT "
		"new.`time`, "
		"new.`min`, "
		"new.`max`, "
		"new.`average`, "
		"new.`count` "
		"FROM( "
		"SELECT "
		"DATE(`time`) AS `time`, "
		"MIN(`temp`) AS `min`, "
		"MAX(`temp`) AS `max`, "
		"ROUND(AVG(`temp`), 1) AS `average`, "
		"COUNT(`temp`) AS `count` "
		"FROM %s "
		"WHERE `time` >= '%s' "
		"AND `time` < '%s' "
		"GROUP BY DATE(`time`) "
		") AS new "
		"ON DUPLICATE KEY UPDATE "
		"`min` = new.`min`, "
		"`max` = new.`max`, "
		"`average` = new.`average`, "
		"`count` = new.`count`;";

	char query[600];
	char sqldatetime[20];
	char sqldatestr[20];
	char sqldateend[20];

	IPAddress sql_server;
	bool writeok = false;
	row_values* row = NULL;
	column_names* cols = NULL;

	WiFi.hostByName(EEP.sqlserver, sql_server);
	if (conn.connect(sql_server, 3306, EEP.sqluser, EEP.sqlpswd)) {
		delay(500);
		MySQL_Cursor* cur_mem = new MySQL_Cursor(&conn);

		if (is_min_max) {
			struct tm d0, d1;
			TimeParts(jobTime, &d0);
			TimeParts(jobTime + 86400, &d1);			// next day
			sprintf(sqldatestr, "%04d-%02d-%02d 00:00:00", d0.tm_year + 1900, d0.tm_mon + 1, d0.tm_mday);
			sprintf(sqldateend, "%04d-%02d-%02d 00:00:00", d1.tm_year + 1900, d1.tm_mon + 1, d1.tm_mday);
			sprintf(query, INSERT_DATA_M, EEP.sqltableM[selected_sensor], EEP.sqltable[selected_sensor], sqldatestr, sqldateend);
			TELNET.println(strlen(query));
			if (debug) TELNET.printf("WriteToSQL: %s\r\n", query);
			writeok = cur_mem->execute(query);
			if (debug) TELNET.printf("WriteToSQL: Write data %s.\r\n", writeok ? "successful" : "failed");
			delete cur_mem;
		}
		else {
			struct tm tp;
			TimeParts(jobTime, &tp);
			sprintf(sqldatetime, "%04d-%02d-%02d %02d:%02d:00", tp.tm_year + 1900, tp.tm_mon + 1, tp.tm_mday, tp.tm_hour, tp.tm_min);
			sprintf(query, INSERT_DATA, EEP.sqltable[selected_sensor], sqldatetime, temp[selected_sensor], EEP.temp_min[selected_sensor], EEP.temp_max[selected_sensor]);
			if (debug) TELNET.printf("WriteToSQL: %s\r\n", query);
			writeok = cur_mem->execute(query);
			if (debug) TELNET.printf("WriteToSQL: Data write %s.\r\n", writeok ? "successful" : "failed");
			delete cur_mem;
		}
	}
	else {
		if (debug) TELNET.print("WriteToSQL: Connection failed.\r\n");
	}
	conn.close();
}

/******************************************************
 **  AUTO UPDATE PROCESS   ****************************
 ******************************************************
 */
static void CheckIfUpdatePossible(bool forced) {

	WiFiClient client;
	char cvh[41];
	char cvr[41];
	char nv[6];
	char cv[6];
	int major_u;
	int minor_u;
	int patch_u;

	char url[160];

	if (debug) TELNET.print(F("UpdateCheck: Http update check\r\n"));
	update.setUserAgent(MyID);
	sprintf(url, "http://update.woeper.be/$eSensorDual32/Hosts/%s", Hostname);
	update.begin(client, url);
	int httpCode = update.GET();
	update.end();
	if (httpCode > 0)
		if (httpCode != HTTP_CODE_OK) {
			if (debug) TELNET.print("UpdateCheck: Http update not allowed\r\n");
			return;
		};
	update.begin(client, "http://update.woeper.be/$eSensorDual32/version.txt");
	httpCode = update.GET();
	if (httpCode > 0) {
		if (httpCode == HTTP_CODE_OK) {
			strcpy(nv, update.getString().c_str());
			update.end();
			if (strlen(nv) != 5) {
				strcpy(nv, "");
				return;
			};
		};
	};
	sscanf(nv, "%d.%d.%d", &major_u, &minor_u, &patch_u);
	if (debug) {
		TELNET.printf("UpdateCheck: old version = %d.%d.%d\r\n", MAJOR_VERSION, MINOR_VERSION, PATCH_VERSION);
		TELNET.printf("UpdateCheck: new version = %d.%d.%d\r\n", major_u, minor_u, patch_u);
	};
	SHA1Builder sha;
	sha.begin();
	sha.add(String(nv));
	sha.calculate();

	String result = sha.toString();
	strcpy(cvh, result.c_str());

	update.begin(client, "http://update.woeper.be/$eSensorDual32/version.sha");
	httpCode = update.GET();
	if (httpCode > 0) {
		if (httpCode == HTTP_CODE_OK) {
			strcpy(cvr, update.getString().c_str());
			update.end();
			if (strlen(cvr) != 40) {
				return;
			};
		};
	};
	if (debug) {
		TELNET.printf("UpdateCheck: Readed   hash = %s\r\n", cvr);
		TELNET.printf("UpdateCheck: Computed hash = %s\r\n", cvh);
	};
	if (strncmp(cvr, cvh, 40) != 0) {		// Check if SHA key is correct
		if (debug) TELNET.println(F("OTA Update: Hash not correct"));
		return;
	};
	if (forced == false)
		if (major_u == MAJOR_VERSION && minor_u == MINOR_VERSION && patch_u == PATCH_VERSION)
			return;
	if (debug) {
		TELNET.println(F("UpdateCheck: Updating now !"));
	};

	httpUpdate.rebootOnUpdate(false);
	httpUpdate.onStart(update_started);
	httpUpdate.onEnd(update_finished);
	httpUpdate.onProgress(update_progress);
	httpUpdate.onError(update_error);
	t_httpUpdate_return ret = httpUpdate.update(client, "http://update.woeper.be/$eSensorDual32/eSensorDual32.bin");
	if (ret == HTTP_UPDATE_OK) {
		EEP.lastupdate = jobTime;
		EEP.updatestatus = 1;
		HandleEEPROM(WRITE);
		ESP.restart();
	}
}

/******************************************************
 **  AUTO UPDATE PROCESS   ****************************
 ******************************************************
 */
static void GetResetReason(void) {

	const char* r = "Unknown";
	switch (esp_reset_reason()) {
	case ESP_RST_POWERON:    r = "Power-on"; break;
	case ESP_RST_EXT:        r = "External reset"; break;
	case ESP_RST_SW:         r = "Software reset"; break;
	case ESP_RST_PANIC:      r = "Panic (crash)"; break;
	case ESP_RST_INT_WDT:    r = "Interrupt watchdog"; break;
	case ESP_RST_TASK_WDT:   r = "Task watchdog"; break;
	case ESP_RST_WDT:        r = "Other watchdog"; break;
	case ESP_RST_DEEPSLEEP:  r = "Woke from deep sleep"; break;
	case ESP_RST_BROWNOUT:   r = "Brownout (power too low)"; break;
	case ESP_RST_SDIO:       r = "Reset over SDIO"; break;
	case ESP_RST_USB:        r = "Reset by USB"; break;
	case ESP_RST_JTAG:       r = "Reset by JTAG"; break;
	case ESP_RST_EFUSE:      r = "Efuse error"; break;
	case ESP_RST_PWR_GLITCH: r = "Power glitch"; break;
	case ESP_RST_CPU_LOCKUP: r = "CPU lock-up"; break;
	default: break;
	};
	snprintf(resetreason, sizeof(resetreason), "%s (%d)", r, (int)esp_reset_reason());
};

/* Text for a Wi-Fi disconnect reason (wifi_err_reason_t). Unknown codes give "Other", never a read past a table. */
static const char* WiFiReasonText(int r)
{
	switch (r) {
	case 0:   return "None";
	case 1:   return "Unspecified";
	case 2:   return "Authentication expired";
	case 3:   return "Access point left (deauthenticated)";
	case 4:   return "Disconnected for inactivity";
	case 5:   return "Access point full";
	case 6:   return "Not authenticated";
	case 7:   return "Not associated";
	case 8:   return "Left the access point";
	case 13:  return "Invalid information element";
	case 14:  return "Message integrity failure";
	case 15:  return "4-way handshake timeout";
	case 16:  return "Group key update timeout";
	case 23:  return "802.1X authentication failed";
	case 24:  return "Cipher suite rejected";
	case 200: return "Beacon timeout (access point not heard)";
	case 201: return "No access point found";
	case 202: return "Authentication failed (password?)";
	case 203: return "Association failed";
	case 204: return "Handshake timeout";
	case 205: return "Connection failed";
	case 206: return "Access point TSF reset";
	case 207: return "Roaming";
	default:  return "Other";
	}
}

/******************************************************
 **  HTTP SERVER CLIENT REPORTING *********************
 ******************************************************
 */
static void DebugInfo(char* msg, bool sec) {
	if (debug) {
		TELNET.printf("HTTP %s: /%s client -> IP=", sec ? "Secure" : "Server", msg);
		TELNET.print(sec ? secure.client().remoteIP().toString() : server.client().remoteIP().toString());
		TELNET.print("\r\n");
	};
}

/******************************************************
 **  HTTP OTA UPDATE CALLBACK FUNCTIONS ***************
 ******************************************************
 */
static void update_started() { HistSave(); }
static void update_finished() {}
static void update_progress(int progress, int total) {}
static void update_error(int err) {}


/******************************************************
 **  SPECIFIC NODE SETTINGS ***************************
 ******************************************************
 */
static void SetSpecificNodeParameters(void) {

	strcpy(EEP.sqlserver, "database.woeper.be");
	strcpy(EEP.sqluser, "public");
	strcpy(EEP.sqlpswd, SECRET_SQL_PASSWORD);
	strcpy(EEP.ntpserver, "ntp.belnet.be");
	strcpy(EEP.timezone, "CET-1CEST,M3.5.0,M10.5.0/3");
	strcpy(EEP.ftpserver, "ftp.woeper.be");
	strcpy(EEP.ftpuser, "ftpuser");
	strcpy(EEP.ftppswd, SECRET_FTP_PASSWORD);

	/**************************************************
	 **** LOCAL DEBUG eSENSOR *************************
	 **************************************************
	 */
	if (strcmp(Hostname, "eSENDUAL_49C514") == 0) {
		strcpy(EEP.description, "eSensor Dual Development");
		strcpy(SavedSSID, SECRET_DEV_WIFI_SSID);
		strcpy(SavedPWD, SECRET_DEV_WIFI_PASSWORD);
		strcpy(EEP.sqltable[0], "localsensors.demo0");
		strcpy(EEP.sqltable[1], "localsensors.demo1");
		strcpy(EEP.sqltableM[0], "localsensors.demoM0");
		strcpy(EEP.sqltableM[1], "localsensors.demoM1");
		EEP.activesensor = false;
		EEP.defaultsensor = 0;
		EEP.sensorswap = true;
	};
	if (strcmp(Hostname, "eSENDUAL_A2131C") == 0) {
		strcpy(EEP.description, "eSensor Dual Monedoir");
		strcpy(EEP.sqltable[0], "sensors.kortenbergout0");
		strcpy(EEP.sqltable[1], "sensors.kortenbergout1");
		strcpy(EEP.sqltableM[0], "sensors.kortenbergoutM0");
		strcpy(EEP.sqltableM[1], "sensors.kortenbergoutM1");
		EEP.defaultsensor = 0;
		EEP.sensorswap = true;
	};
}
