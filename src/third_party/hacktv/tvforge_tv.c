/* TVForge - thin C interface to the hacktv signal generator.
 * The configuration follows what hacktv.c does for its command line options.
 *
 * Copyright TVForge Contributors, GPL-3.0-or-later. */
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "tvforge_tv.h"
#include "hacktv.h"
#include "video.h"

extern const vid_config_t vid_config_pal_bg;
extern const vid_config_t vid_config_secam_l;
extern const vid_config_t vid_config_pal_fm;

struct tvforge_tv {
	vid_t vid;
	tvforge_tv_read_video rv;
	tvforge_tv_read_audio ra;
	void *ctx;
	char *teletext;
	char *label;
	char *wss;
};

static uint32_t *_read_video(void *p, float *ratio)
{
	tvforge_tv *tv = p;
	return (uint32_t *) tv->rv(tv->ctx, ratio);
}

static int16_t *_read_audio(void *p, size_t *samples)
{
	tvforge_tv *tv = p;
	return (int16_t *) tv->ra(tv->ctx, samples);
}

static void _no_sound(vid_config_t *c)
{
	c->fm_mono_level = 0;
	c->fm_left_level = 0;
	c->fm_right_level = 0;
	c->am_audio_level = 0;
	c->nicam_level = 0;
	c->dance_level = 0;
	c->fm_mono_carrier = 0;
	c->fm_left_carrier = 0;
	c->fm_right_carrier = 0;
	c->nicam_carrier = 0;
	c->dance_carrier = 0;
	c->am_mono_carrier = 0;
}

static char *_dup(const char *s)
{
	return s ? strdup(s) : NULL;
}

/* RF levels of ITU-R BT.1701 (table 1) and EN 300 163 (NICAM), in place of
 * hacktv's: hacktv uses the System I peak white (20 %) for B/G, no residual
 * carrier for L, and its sound / NICAM carriers are lower than the
 * standards. Carrier ratios are to the peak vision power (sync tips for
 * B/G, peak white for L). hacktv's carrier amplitudes: FM = fm_mono_level,
 * AM (unmodulated) = am_audio_level / 2, NICAM (RMS) = 0.905 nicam_level. */
static void _bt1701_levels(vid_config_t *conf, const tvforge_tv_config *cfg)
{
	if(cfg->system == TVFORGE_TV_SECAM_L)
	{
		/* Sync: residual carrier 5 +/- 2 %; blanking 30 %, white 100 % */
		conf->sync_level = 0.05;
		
		if(cfg->nicam)
		{
			/* Vision / AM sound 40:1, vision / NICAM 500:1 */
			conf->video_level = 0.70;
			conf->am_audio_level = 2.0 * 0.70 / sqrt(40.0);
			conf->nicam_level = 0.70 / sqrt(500.0) / 0.905;
		}
		else
		{
			/* Vision / AM sound 10:1; the video is lowered to leave
			 * room for the stronger sound carrier */
			conf->video_level = 0.60;
			conf->am_audio_level = 2.0 * 0.60 / sqrt(10.0);
		}
	}
	else
	{
		/* Peak white 10 to 15 % of the sync tip carrier */
		conf->white_level = 0.125;
		
		/* Vision / FM sound 20:1, vision / NICAM 100:1 */
		conf->fm_mono_level = conf->video_level / sqrt(20.0);
		conf->nicam_level = conf->video_level / sqrt(100.0) / 0.905;
	}
}

/* FM-ATV, from hacktv's satellite PAL-FM configuration: CCIR 405-1 625-line
 * video pre-emphasis (hacktv's 20 MHz filter), deviation as given (8 MHz per
 * volt at the cross-over in ITU-R F.276), one FM sound subcarrier with 50 us
 * pre-emphasis and +/-50 kHz deviation, injected so that its first pair of
 * sidebands is 20 dB below the carrier (modulation index 0.2). */
static void _fm_atv(vid_config_t *conf, const tvforge_tv_config *cfg)
{
	conf->fm_deviation = cfg->fm_deviation > 0 ? cfg->fm_deviation : 8e6;
	conf->fm_mono_carrier = cfg->fm_subcarrier > 0 ? cfg->fm_subcarrier : 6.5e6;
	conf->fm_mono_deviation = 50000;
	conf->fm_mono_preemph = VID_50US;
	conf->fm_mono_level = 0.2 * conf->fm_mono_carrier / conf->fm_deviation;
	conf->nicam_level = 0;
	conf->nicam_carrier = 0;
}

tvforge_tv *tvforge_tv_open(const tvforge_tv_config *cfg, tvforge_tv_read_video rv,
                          tvforge_tv_read_audio ra, void *ctx)
{
	vid_config_t conf;
	tvforge_tv *tv = calloc(1, sizeof(tvforge_tv));
	if(!tv) return NULL;

	const int fm = cfg->system == TVFORGE_TV_PAL_FM;
	memcpy(&conf, fm ? &vid_config_pal_fm :
	              cfg->system == TVFORGE_TV_SECAM_L ? &vid_config_secam_l : &vid_config_pal_bg,
	       sizeof(vid_config_t));
	if(fm)
	{
		_fm_atv(&conf, cfg);
		conf.fm_external = cfg->fm_external ? 1 : 0;
	}
	else
	{
		_bt1701_levels(&conf, cfg);
	}

	if(!cfg->colour)
	{
		conf.colour_mode = VID_NONE;
	}
	if(!cfg->sound || cfg->render == TVFORGE_TV_VIDEO_ONLY)
	{
		_no_sound(&conf);
	}
	if(!cfg->nicam)
	{
		conf.nicam_level = 0;
		conf.nicam_carrier = 0;
	}
	if(cfg->render == TVFORGE_TV_AUDIO_ONLY)
	{
		conf.audio_only = 1;
	}
	else
	{
		tv->teletext = _dup(cfg->teletext);
		tv->label = _dup(cfg->teletext_label);
		tv->wss = _dup(cfg->wss);
		conf.teletext = tv->teletext;
		conf.teletext_label = tv->label;
		conf.wss = tv->wss;
		/* FM: the video filter is the (mandatory) pre-emphasis */
		conf.vfilter = fm || cfg->vsb_filter ? 1 : 0;
	}

	tv->rv = rv;
	tv->ra = ra;
	tv->ctx = ctx;

	if(vid_init(&tv->vid, cfg->sample_rate, cfg->sample_rate, &conf) != VID_OK)
	{
		free(tv->teletext);
		free(tv->label);
		free(tv->wss);
		free(tv);
		return NULL;
	}

	tv->vid.av_private = tv;
	tv->vid.av_read_video = rv ? _read_video : NULL;
	tv->vid.av_read_audio = ra ? _read_audio : NULL;
	tv->vid.av_eof = NULL;
	tv->vid.av_close = NULL;

	return tv;
}

void tvforge_tv_close(tvforge_tv *tv)
{
	if(!tv) return;
	vid_free(&tv->vid);
	free(tv->teletext);
	free(tv->label);
	free(tv->wss);
	free(tv);
}

const int16_t *tvforge_tv_next_line(tvforge_tv *tv, size_t *samples)
{
	return vid_next_line(&tv->vid, samples);
}

void tvforge_tv_fm_modulate(tvforge_tv *tv, int16_t *iq, size_t samples)
{
	vid_fm_modulate(&tv->vid, iq, samples);
}

int tvforge_tv_line_width(const tvforge_tv *tv) { return tv->vid.width; }
int tvforge_tv_active_width(const tvforge_tv *tv) { return tv->vid.active_width; }
int tvforge_tv_min_envelope(const tvforge_tv *tv)
{
	/* Negative modulation: colours brighter than peak white would take
	 * the carrier below zero (phase reversal); like a transmitter's white
	 * clipper, keep a residual carrier of 3 % of the sync tip. */
	const vid_config_t *c = &tv->vid.conf;
	if(c->sync_level > c->white_level)
	{
		return (int) lround(0.03 * c->video_level * c->level * INT16_MAX);
	}
	return INT16_MIN;
}

int tvforge_tv_active_lines(const tvforge_tv *tv) { return tv->vid.conf.active_lines; }
int tvforge_tv_lines(const tvforge_tv *tv) { return tv->vid.conf.lines; }
int tvforge_tv_frame(const tvforge_tv *tv) { return tv->vid.frame; }
int tvforge_tv_line(const tvforge_tv *tv) { return tv->vid.line; }

double tvforge_tv_sound_carrier(int system)
{
	return system == TVFORGE_TV_SECAM_L ? vid_config_secam_l.am_mono_carrier
	                                   : vid_config_pal_bg.fm_mono_carrier;
}

double tvforge_tv_nicam_carrier(int system)
{
	return system == TVFORGE_TV_SECAM_L ? vid_config_secam_l.nicam_carrier
	                                   : vid_config_pal_bg.nicam_carrier;
}
