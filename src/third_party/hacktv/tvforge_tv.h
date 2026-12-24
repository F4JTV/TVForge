/* TVForge - thin C interface to the hacktv signal generator, so that the
 * C++ application does not have to include the hacktv headers.
 *
 * Copyright TVForge Contributors, GPL-3.0-or-later. */
#ifndef TVFORGE_TV_H
#define TVFORGE_TV_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct tvforge_tv tvforge_tv;

/* Systems */
#define TVFORGE_TV_PAL_BG  0
#define TVFORGE_TV_SECAM_L 1
#define TVFORGE_TV_PAL_FM  2 /* FM-ATV: PAL video frequency modulated, sound subcarrier */

/* What one instance renders */
#define TVFORGE_TV_ALL         0 /* picture and sound, as hacktv */
#define TVFORGE_TV_VIDEO_ONLY  1 /* picture (real vision envelope), no sound carriers */
#define TVFORGE_TV_AUDIO_ONLY  2 /* sound carriers only */

typedef struct {
	int system;
	int render;
	int sample_rate;          /* Hz, the pixel rate is the same */
	int colour;               /* 0 = monochrome */
	int sound;                /* 0 = no sound carriers at all */
	int nicam;                /* 0 = no NICAM carrier */
	int vsb_filter;           /* hacktv's own VSB filter (for comparisons) */
	const char *teletext;     /* .tti file or directory, NULL = none */
	const char *teletext_label;
	const char *wss;          /* hacktv WSS mode ("auto", "4:3", "16:9"...), NULL = none */
	/* TVFORGE_TV_PAL_FM only (rendered with TVFORGE_TV_ALL): */
	double fm_deviation;      /* Hz peak-to-peak for 1 V (sync tip to white) at the
	                           * CCIR 405-1 pre-emphasis cross-over frequency */
	double fm_subcarrier;     /* sound subcarrier frequency, Hz */
	int fm_external;          /* lines are the baseband (I); the caller calls
	                           * tvforge_tv_fm_modulate() (from another thread) */
} tvforge_tv_config;

/* Picture: 0x00RRGGBB pixels, active_width x active_lines, valid until the
 * next call. ratio: display aspect ratio of the picture (4/3, 16/9). */
typedef const uint32_t *(*tvforge_tv_read_video)(void *ctx, float *ratio);
/* Sound: interleaved stereo 16-bit samples at 32 kHz, valid until the next call. */
typedef const int16_t *(*tvforge_tv_read_audio)(void *ctx, size_t *frames);

tvforge_tv *tvforge_tv_open(const tvforge_tv_config *cfg, tvforge_tv_read_video rv,
                          tvforge_tv_read_audio ra, void *ctx);
void tvforge_tv_close(tvforge_tv *tv);

/* Next line: interleaved I/Q 16-bit samples, *samples complex samples. */
const int16_t *tvforge_tv_next_line(tvforge_tv *tv, size_t *samples);

/* FM-ATV with fm_external: frequency-modulates interleaved I/Q samples in
 * place (I is the baseband input), in the order of the lines */
void tvforge_tv_fm_modulate(tvforge_tv *tv, int16_t *iq, size_t samples);

int tvforge_tv_line_width(const tvforge_tv *tv);
int tvforge_tv_active_width(const tvforge_tv *tv);
int tvforge_tv_active_lines(const tvforge_tv *tv);
int tvforge_tv_lines(const tvforge_tv *tv);
/* Frame and line number (1-based) of the last line returned */
int tvforge_tv_frame(const tvforge_tv *tv);
int tvforge_tv_line(const tvforge_tv *tv);

/* Carrier frequencies relative to the vision carrier (Hz), 0 = absent */
/* Lowest vision envelope sample to transmit (int16 units): 3 % of the sync
 * tip for negative modulation, INT16_MIN (no limit) otherwise */
int tvforge_tv_min_envelope(const tvforge_tv *tv);

double tvforge_tv_sound_carrier(int system);
double tvforge_tv_nicam_carrier(int system);

#ifdef __cplusplus
}
#endif

#endif
