/* secrets.example.h - copy this file to secrets.h and fill in your own values. secrets.h is not in git. */
#pragma once

#define SECRET_SQL_PASSWORD		"your-mysql-password"		// default MySQL password (Setup can change it per sensor)
#define SECRET_FTP_PASSWORD		"your-ftp-password"			// default FTP password for the cloud backup
#define SECRET_OTA_HASH			"sha256-hash-of-your-ota-password"	// ArduinoOTA.setPasswordHash()
#define SECRET_DEV_WIFI_SSID	"your-wifi"					// only used by the development sensor block in SetSpecificNodeParameters()
#define SECRET_DEV_WIFI_PASSWORD	"your-wifi-password"
