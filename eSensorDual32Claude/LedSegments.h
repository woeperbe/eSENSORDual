/*
 * LedSegments.h
 * The two temperatures as 7-segment digits: one byte per digit, kept up to date with every reading.
 * The main page draws its LED displays from this buffer, and /live sends it as "seg0" and "seg1" (8 hex digits),
 * so an add-on (a real 7-segment display, a stream for an app, ...) can use exactly the same picture.
 *
 *   ledSeg[sensor][digit]   digit 0 is the left one, LED_DIGITS digits, right aligned (unused digits are 0 = dark)
 *   bit 0..6                segments a..g:      aaa
 *   bit 7                   decimal point      f   b
 *                                               ggg
 *                                              e   c
 *                                               ddd  .
 *
 * -7.4 gives { 0x00, 0x40, 0x87, 0x66 }: blank, minus, 7 with its point, 4.
 * A value that does not fit in LED_DIGITS digits loses its decimal first (-127.0 -> -127), then shows ----.
 * ledSegChanged counts every change of the buffer, so an add-on only has to redraw when it moved.
 */
#ifndef LEDSEGMENTS_H
#define LEDSEGMENTS_H

#include <math.h>
#include <string.h>

#define LED_DIGITS		4
#define LED_DP			0x80
#define LED_MINUS		0x40

static const uint8_t LED_FONT[10] = { 0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F };	// 0..9

static uint8_t			ledSeg[2][LED_DIGITS];			// the picture of both displays
static volatile uint32_t ledSegChanged = 0;				// +1 at every change

/* One value as LED_DIGITS segment bytes, with one decimal like everywhere else on the pages. */
static void LedEncode(float v, uint8_t* out)
{
	uint8_t c[16];
	char s[16];
	int n = 0;

	if (isnan(v) || isinf(v)) n = 99;
	else {
		if (fabsf(v) < 0.05f) v = 0;					// no "-0.0"
		snprintf(s, sizeof(s), "%.1f", v);
		for (const char* p = s; *p && n < (int)sizeof(c); p++) {
			if (*p == '.') { if (n) c[n - 1] |= LED_DP; }
			else if (*p == '-') c[n++] = LED_MINUS;
			else if (*p >= '0' && *p <= '9') c[n++] = LED_FONT[*p - '0'];
		}
		if (n > LED_DIGITS) {							// too long: drop the decimal
			for (int i = 0; i < n; i++) if (c[i] & LED_DP) { c[i] &= ~LED_DP; n = i + 1; break; }
		}
	}
	if (n > LED_DIGITS) {
		memset(out, LED_MINUS, LED_DIGITS);
		return;
	}
	memset(out, 0, LED_DIGITS - n);
	memcpy(out + LED_DIGITS - n, c, n);
}

/* Call with every new temperature of a sensor. */
static void LedSet(int sensor, float v)
{
	uint8_t b[LED_DIGITS];
	LedEncode(v, b);
	if (memcmp(b, ledSeg[sensor], LED_DIGITS) == 0) return;
	memcpy(ledSeg[sensor], b, LED_DIGITS);
	ledSegChanged++;
}

/* The buffer of one sensor as hex text, for example "00408766" (out: at least 2 * LED_DIGITS + 1 bytes). */
static void LedHex(int sensor, char* out)
{
	for (int i = 0; i < LED_DIGITS; i++) sprintf(out + 2 * i, "%02x", ledSeg[sensor][i]);
}

#endif
