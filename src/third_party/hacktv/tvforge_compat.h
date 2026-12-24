/* TVForge: small portability layer so that the hacktv core also builds with
 * Microsoft Visual C++ (C11 mode) and MinGW. */
#ifndef _TVFORGE_COMPAT_H
#define _TVFORGE_COMPAT_H

#include <string.h>
#include <time.h>

#ifdef _WIN32
static inline struct tm *_tvforge_gmtime_r(const time_t *t, struct tm *r)
{
	return(gmtime_s(r, t) == 0 ? r : NULL);
}
static inline struct tm *_tvforge_localtime_r(const time_t *t, struct tm *r)
{
	return(localtime_s(r, t) == 0 ? r : NULL);
}
#define gmtime_r _tvforge_gmtime_r
#define localtime_r _tvforge_localtime_r
#endif

/* Offset of local time from UTC in seconds (struct tm has no tm_gmtoff on
 * Windows) */
static inline long _tvforge_gmtoff(const struct tm *local, time_t t)
{
#ifdef _WIN32
	struct tm g;
	gmtime_s(&g, &t);
	g.tm_isdst = local->tm_isdst;
	return((long) (t - mktime(&g)));
#else
	(void) t;
	return(local->tm_gmtoff);
#endif
}

#ifdef _MSC_VER
#define strcasecmp _stricmp
#define strncasecmp _strnicmp
#endif

#endif
