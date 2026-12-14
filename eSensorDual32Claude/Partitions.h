/*
 * Partitions.h
 * One-time change of the partition table over the network, from the default layout (two update slots of 1280 KB)
 * to the Minimal SPIFFS layout (two update slots of 1920 KB). Nothing happens by itself:
 *
 *   /partition (GET)    shows the partition table, the flash size, the slot the firmware runs from, and every check
 *   /partition (POST)   does the change, only when all checks pass and the box is ticked, then restarts
 *
 * Why it is safe when the checks pass:
 * - The firmware must run from app0 at 0x10000. app0 starts at the same address in both layouts, so the running
 *   firmware stays where it is and the device starts it again after the restart.
 * - nvs (settings, Wi-Fi, chart history) and otadata keep their address and size, so nothing stored is lost.
 * - The old app1 and spiffs areas become the new, larger app1 and a smaller spiffs area. Nothing in them is needed:
 *   app1 only holds the previous firmware, and this firmware keeps nothing in LittleFS/SPIFFS.
 * - Only the table itself (one 4 KB block at 0x8000) is erased and written; it is read back and compared.
 * The risk that stays: a power cut or crash during the fraction of a second that block is erased and written.
 * The device then no longer starts and can only be repaired over USB.
 *
 * Writing at 0x8000: the ESP32 core protects the bootloader and the partition table, so a normal esp_flash_write()
 * there is refused (core setting SPI_FLASH_DANGEROUS_WRITE). The esp_flash driver asks a "region_protected" function
 * before every write. Only during the change, PtApply() gives the driver a copy of its own OS functions without that
 * question, and puts the original back right after. Everything else (stopping the other core, turning the flash cache
 * off, erasing, writing) is the normal driver.
 *
 * Table format (ESP-IDF): 32-byte entries (magic 0x50AA, type, subtype, offset, size, label[16], flags),
 * then an MD5 entry (0xEBEB, 14 x 0xFF, MD5 of all entries before it), the rest 0xFF.
 */
#ifndef PARTITIONS_H
#define PARTITIONS_H

#include <esp_flash.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <MD5Builder.h>
#include <sdkconfig.h>

#define PT_ADDR			0x8000		// the partition table
#define PT_LEN			0xC00		// its maximum size (3072 bytes); the rest of the 4 KB block stays 0xFF
#define PT_MAGIC		0x50AA
#define PT_MD5_MAGIC	0xEBEB
#define PT_MAXN			(PT_LEN / 32)

/* the layouts: default (from) and Minimal SPIFFS (to) */
#define PT_APP0			0x10000
#define PT_SMALL		0x140000	// 1280 KB
#define PT_APP1_SMALL	0x150000
#define PT_SPIFFS_OLD	0x290000
#define PT_LARGE		0x1E0000	// 1920 KB
#define PT_APP1_LARGE	0x1F0000
#define PT_SPIFFS_NEW	0x3D0000

struct PtEntry {
	uint16_t	magic;
	uint8_t		type;
	uint8_t		subtype;
	uint32_t	offset;
	uint32_t	size;
	char		label[16];
	uint32_t	flags;
};
static_assert(sizeof(PtEntry) == 32, "partition entry must be 32 bytes");

static esp_flash_os_functions_t ptOsNoCheck;	// copy of the driver's OS functions, without the address check
static uint8_t	ptOld[PT_LEN];				// static: 2 x 3 KB, not on a task stack
static uint8_t	ptNew[PT_LEN];

static void PtLog(const char* s)
{
	if (debug) TELNET.printf("Partition: %s\r\n", s);
}

/* Number of entries in a table, and whether it ends with a correct MD5 entry. */
static int PtCount(const uint8_t* t, bool* hasMd5, bool* md5ok)
{
	int n = 0;
	*hasMd5 = false;
	*md5ok = false;
	while (n < PT_MAXN) {
		PtEntry e;
		memcpy(&e, t + n * 32, 32);
		if (e.magic != PT_MAGIC) break;
		n++;
	}
	if (n < PT_MAXN) {
		uint16_t m;
		memcpy(&m, t + n * 32, 2);
		if (m == PT_MD5_MAGIC) {
			*hasMd5 = true;
			MD5Builder md5;
			uint8_t d[16];
			md5.begin();
			md5.add(t, n * 32);
			md5.calculate();
			md5.getBytes(d);
			*md5ok = (memcmp(d, t + n * 32 + 16, 16) == 0);
		}
	}
	return n;
}

/*
 * Reads the table and runs every check. When all pass, ptNew holds the new table and nullptr is returned,
 * otherwise the reason it cannot be done. Each check is added to rep as one line "ok|text" or "no|text".
 */
static const char* PtPlan(String* rep)
{
	char b[120];
	const char* fail = nullptr;
#define PT_CHECK(ok, ...) do { snprintf(b, sizeof(b), __VA_ARGS__); if (rep) { *rep += (ok) ? "ok|" : "no|"; *rep += b; *rep += '\n'; } \
	if (!(ok) && !fail) fail = "A check did not pass."; } while (0)

	/* 1. the flash driver can be used for the table (protection is lifted only during the change) */
	PT_CHECK(esp_flash_default_chip && esp_flash_default_chip->os_func,
#if defined(CONFIG_SPI_FLASH_DANGEROUS_WRITE_ALLOWED)
		"Flash driver ready (the core allows writing the table)"
#else
		"Flash driver ready (table protection is lifted only during the change)"
#endif
	);

	/* 2. 4 MB flash */
	uint32_t fsz = 0;
	esp_flash_get_size(NULL, &fsz);
	PT_CHECK(fsz == 0x400000, "Flash size is 4 MB (found %lu KB)", (unsigned long)(fsz / 1024));

	/* 3. the table can be read and is intact */
	bool rd = (esp_flash_read(NULL, ptOld, PT_ADDR, PT_LEN) == ESP_OK);
	bool hasMd5 = false, md5ok = false;
	int n = rd ? PtCount(ptOld, &hasMd5, &md5ok) : 0;
	PT_CHECK(rd && n >= 4 && (!hasMd5 || md5ok), "Partition table read, %d entries%s", n,
		hasMd5 ? (md5ok ? ", checksum correct" : ", checksum WRONG") : ", no checksum");
	if (fail) return fail;

	/* 4. it is the default layout: app0 0x10000 and app1 0x150000 of 1280 KB, spiffs at 0x290000 */
	int i0 = -1, i1 = -1, is = -1;
	uint32_t spEnd = 0;
	bool overlap = false;
	for (int i = 0; i < n; i++) {
		PtEntry e;
		memcpy(&e, ptOld + i * 32, 32);
		if (e.type == 0 && e.subtype == 0x10) i0 = i;
		else if (e.type == 0 && e.subtype == 0x11) i1 = i;
		else if (e.type == 1 && (e.subtype == 0x82 || e.subtype == 0x83) && e.offset == PT_SPIFFS_OLD) { is = i; spEnd = e.offset + e.size; }
	}
	for (int i = 0; i < n; i++) {						// any other partition inside the area that changes (0x10000 .. end of spiffs)?
		if (i == i0 || i == i1 || i == is) continue;
		PtEntry e;
		memcpy(&e, ptOld + i * 32, 32);
		if (e.offset < spEnd && e.offset + e.size > PT_APP0) overlap = true;
	}
	PtEntry a0 = {}, a1 = {};
	if (i0 >= 0) memcpy(&a0, ptOld + i0 * 32, 32);
	if (i1 >= 0) memcpy(&a1, ptOld + i1 * 32, 32);
	if (i0 >= 0 && a0.size == PT_LARGE) {
		PT_CHECK(false, "The update slots are already 1920 KB: nothing to change");
		return "The partition table already has the large update slots.";
	}
	PT_CHECK(i0 >= 0 && a0.offset == PT_APP0 && a0.size == PT_SMALL, "app0 at 0x010000, 1280 KB");
	PT_CHECK(i1 >= 0 && a1.offset == PT_APP1_SMALL && a1.size == PT_SMALL, "app1 at 0x150000, 1280 KB");
	PT_CHECK(is >= 0 && spEnd > PT_SPIFFS_NEW && spEnd <= fsz, "spiffs at 0x290000, ends at 0x%06lX", (unsigned long)spEnd);
	PT_CHECK(!overlap, "No other partition in the area that changes");

	/* 5. the firmware runs from app0 */
	const esp_partition_t* run = esp_ota_get_running_partition();
	PT_CHECK(run && run->address == PT_APP0 && run->subtype == ESP_PARTITION_SUBTYPE_APP_OTA_0,
		"Firmware runs from ota_0 at 0x010000 (now %s at 0x%06lX)", run ? run->label : "?", run ? (unsigned long)run->address : 0UL);
	if (fail) return fail;

	/* build the new table: same entries, only app0, app1 and spiffs change */
	memset(ptNew, 0xFF, PT_LEN);
	memcpy(ptNew, ptOld, n * 32);
	PtEntry e;
	memcpy(&e, ptNew + i0 * 32, 32);
	e.size = PT_LARGE;
	memcpy(ptNew + i0 * 32, &e, 32);
	memcpy(&e, ptNew + i1 * 32, 32);
	e.offset = PT_APP1_LARGE;
	e.size = PT_LARGE;
	memcpy(ptNew + i1 * 32, &e, 32);
	memcpy(&e, ptNew + is * 32, 32);
	e.offset = PT_SPIFFS_NEW;
	e.size = spEnd - PT_SPIFFS_NEW;
	memcpy(ptNew + is * 32, &e, 32);
	if (hasMd5) {
		uint8_t* m = ptNew + n * 32;
		m[0] = 0xEB;
		m[1] = 0xEB;									// 14 x 0xFF follow (already from memset)
		MD5Builder md5;
		md5.begin();
		md5.add(ptNew, n * 32);
		md5.calculate();
		md5.getBytes(m + 16);
	}
	snprintf(b, sizeof(b), "New table: app0 1920 KB, app1 at 0x1F0000 1920 KB, spiffs at 0x3D0000 %lu KB",
		(unsigned long)((spEnd - PT_SPIFFS_NEW) / 1024));
	if (rep) {
		*rep += "ok|";
		*rep += b;
		*rep += '\n';
	}
	return nullptr;
#undef PT_CHECK
}

/* Writes ptNew. Returns nullptr when it worked. If the read-back differs, the old table is written back. */
static const char* PtApply(void)
{
	static uint8_t chk[PT_LEN];
	esp_flash_t* chip = esp_flash_default_chip;
	const esp_flash_os_functions_t* orig = chip->os_func;

	/* lift the table protection: same driver functions, only the address check removed */
	ptOsNoCheck = *orig;
	ptOsNoCheck.region_protected = NULL;
	chip->os_func = &ptOsNoCheck;

	PtLog("erasing the partition table block at 0x8000");
	esp_err_t er = esp_flash_erase_region(chip, PT_ADDR, 0x1000);
	if (er != ESP_OK) {
		chip->os_func = orig;
		if (debug) TELNET.printf("Partition: erase FAILED (error 0x%x), nothing was changed\r\n", (unsigned)er);
		return "Erasing the partition table failed. Nothing was changed.";
	}
	esp_err_t w = esp_flash_write(chip, ptNew, PT_ADDR, PT_LEN);
	bool same = (w == ESP_OK) && (esp_flash_read(chip, chk, PT_ADDR, PT_LEN) == ESP_OK) && (memcmp(chk, ptNew, PT_LEN) == 0);
	const char* res = nullptr;
	if (same) PtLog("new partition table written and checked");
	else {
		PtLog("write or check FAILED, writing the old table back");
		esp_flash_erase_region(chip, PT_ADDR, 0x1000);
		esp_flash_write(chip, ptOld, PT_ADDR, PT_LEN);
		bool back = (esp_flash_read(chip, chk, PT_ADDR, PT_LEN) == ESP_OK) && (memcmp(chk, ptOld, PT_LEN) == 0);
		PtLog(back ? "old table is back" : "old table could NOT be written back");
		res = back ? "Writing the new table failed. The old table was written back; nothing changed."
			: "Writing failed and the old table could not be written back. Do NOT restart: flash it over USB.";
	}
	chip->os_func = orig;							// protection back on
	return res;
}

/******************************************************************************************************
** PAGES **********************************************************************************************
*/
static void SendPartitionPage(void)
{
	String rep;
	char k[48], v[96];

	const char* why = PtPlan(&rep);
	UiPageStart(EEP.description, 0);
	UiTopBar(EEP.description, "Partition table", "<a class=\"ghost\" href=\"/maintenance\">Back</a>", true);

	UiGroup("Now");
	esp_partition_iterator_t it = esp_partition_find(ESP_PARTITION_TYPE_ANY, ESP_PARTITION_SUBTYPE_ANY, NULL);
	for (; it; it = esp_partition_next(it)) {
		const esp_partition_t* p = esp_partition_get(it);
		snprintf(k, sizeof(k), "%s", p->label);
		snprintf(v, sizeof(v), "0x%06lX, %lu KB", (unsigned long)p->address, (unsigned long)(p->size / 1024));
		UiKV(k, v);
	}
	esp_partition_iterator_release(it);
	SFlush();

	UiGroup("Checks");
	int s = 0;
	while (s < (int)rep.length()) {
		int e = rep.indexOf('\n', s);
		if (e < 0) e = rep.length();
		String line = rep.substring(s, e);
		bool ok = line.startsWith("ok|");
		webString += F("<div class=\"kv\"><span>");
		webString += SEsc(line.substring(3).c_str());
		webString += F("</span><b>");
		webString += ok ? F("OK") : F("No");
		webString += F("</b></div>");
		s = e + 1;
	}
	SFlush();

	if (why) {
		webString += F("<div class=\"panel\"><p><b>The change is not possible now.</b> ");
		webString += SEsc(why);
		webString += F("</p></div>");
	}
	else {
		webString += F("<div class=\"panel\"><p>All checks pass. The change rewrites the partition table and restarts the sensor. "
			"Settings, Wi-Fi and the chart history stay. Afterwards the update slots are 1920 KB.</p>"
			"<p><b>If the power fails during the second it takes, the sensor no longer starts and can only be repaired over USB.</b> "
			"Download a settings backup and the chart history first.</p>"
			"<form method=\"post\" action=\"/partition\">"
			"<label style=\"display:flex;gap:8px;align-items:center\"><input type=\"checkbox\" name=\"confirm\" value=\"yes\" required>"
			"I have a backup and the power is stable</label>"
			"<input type=\"submit\" value=\"Change the partition table\" class=\"btn pri\"></form></div>");
	}
	UiPageEnd();
}

static void PartitionChange(void)
{
	if (server.arg("confirm") != "yes") {
		SendResultPage("Partition table", "Nothing changed", "The confirmation box was not ticked.", false, "/partition");
		return;
	}
	const char* why = PtPlan(nullptr);					// checked again: things may have changed since the page was opened
	if (why) {
		SendResultPage("Partition table", "Nothing changed", why, false, "/partition");
		return;
	}
	HistSave();											// the last minutes of the chart, before the restart
	PtLog("all checks passed, changing the partition table");
	NET_LOCK();											// no update or other network job writes flash meanwhile
	const char* err = PtApply();
	NET_UNLOCK();
	if (err) {
		SendResultPage("Partition table", "The change did not work", err, false, "/partition");
		return;
	}
	SendResultPage("Partition table", "Partition table changed",
		"The sensor restarts now. Afterwards the Status page shows update slots of 1920 KB.", true);
	delay(500);
	ESP.restart();
}

#endif
