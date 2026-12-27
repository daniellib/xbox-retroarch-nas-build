/* coretest: runs a libretro core with no window, as fast as it can, and saves
   a strip of small pictures plus the core's log. Used to check a whole list of
   games quickly on a PC before trying them on the Xbox.
   coretest <core> <game> <out prefix> <seconds> <pictures> [start=N,N,..] [key=value ...] */
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "libretro.h"
#ifdef _WIN32
#include <windows.h>
#define LIB HMODULE
#define OPEN(p) LoadLibraryA(p)
#define SYM(l,n) ((void*)GetProcAddress(l,n))
#else
#include <dlfcn.h>
#define LIB void*
#define OPEN(p) dlopen(p,RTLD_NOW)
#define SYM(l,n) dlsym(l,n)
#endif

static FILE *lg; static unsigned long frame; static int fmt = RETRO_PIXEL_FORMAT_0RGB1555;
static char dir[1024]; static bool stop;
static unsigned pressed;               /* joypad mask, player 1 */
static struct { char k[96], v[128]; } var[600]; static int nvar;
static struct { char k[96], v[128]; } ovr[64]; static int novr;
static uint8_t *pic; static unsigned pw, ph;   /* last frame as RGB */
static unsigned long changed, dupes; static uint32_t lasthash; static double aabs; static unsigned long an;

static void logf_(enum retro_log_level l, const char *f, ...) {
	static unsigned long lines; char b[2048]; va_list a; if (++lines > 60000) return;
	va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a);
	fprintf(lg, "%lu.%02lu %c %s%s", frame / 60, frame % 60 * 100 / 60, "DIWE?"[l > 4 ? 4 : l], b, strchr(b, '\n') ? "" : "\n");
}
static const char *getv(const char *k) {
	for (int i = 0; i < novr; i++) if (!strcmp(ovr[i].k, k)) return ovr[i].v;
	for (int i = 0; i < nvar; i++) if (!strcmp(var[i].k, k)) return var[i].v;
	return NULL;
}
static bool env(unsigned c, void *d) {
	switch (c) {
	case RETRO_ENVIRONMENT_GET_CAN_DUPE: *(bool*)d = true; return true;
	case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: fmt = *(int*)d; return true;
	case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
	case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY: *(const char**)d = dir; return true;
	case RETRO_ENVIRONMENT_GET_LOG_INTERFACE: ((struct retro_log_callback*)d)->log = logf_; return true;
	case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE: *(bool*)d = false; return true;
	case RETRO_ENVIRONMENT_GET_INPUT_BITMASKS: return true;
	case RETRO_ENVIRONMENT_SHUTDOWN: stop = true; return true;
	case RETRO_ENVIRONMENT_SET_VARIABLES: {
		const struct retro_variable *v = d;
		for (; v && v->key && nvar < 600; v++) {
			const char *p = v->value ? strchr(v->value, ';') : NULL; if (!p) continue; p++; while (*p == ' ') p++;
			size_t n = strcspn(p, "|"); if (n > 127) n = 127;
			snprintf(var[nvar].k, 96, "%s", v->key); memcpy(var[nvar].v, p, n); var[nvar].v[n] = 0; nvar++;
		}
		return true; }
	case RETRO_ENVIRONMENT_GET_VARIABLE: {
		struct retro_variable *v = d; v->value = getv(v->key); return v->value != NULL; }
	case RETRO_ENVIRONMENT_SET_MESSAGE: logf_(RETRO_LOG_INFO, "MESSAGE %s", ((struct retro_message*)d)->msg); return true;
	case RETRO_ENVIRONMENT_SET_GEOMETRY: case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO:
	case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS: case RETRO_ENVIRONMENT_SET_CONTROLLER_INFO:
	case RETRO_ENVIRONMENT_SET_SUPPORT_NO_GAME: case RETRO_ENVIRONMENT_SET_SUBSYSTEM_INFO:
	case RETRO_ENVIRONMENT_SET_PERFORMANCE_LEVEL: case RETRO_ENVIRONMENT_SET_MEMORY_MAPS: return true;
	}
	return false;
}
static void video(const void *data, unsigned w, unsigned h, size_t pitch) {
	if (!data) { dupes++; return; }
	if (w * h > pw * ph || !pic) { pic = realloc(pic, (size_t)w * h * 3); }
	pw = w; ph = h; uint32_t hash = 2166136261u;
	for (unsigned y = 0; y < h; y++) {
		const uint8_t *s = (const uint8_t*)data + y * pitch; uint8_t *o = pic + (size_t)y * w * 3;
		for (unsigned x = 0; x < w; x++, o += 3) {
			unsigned r, g, b;
			if (fmt == RETRO_PIXEL_FORMAT_XRGB8888) { uint32_t p = ((const uint32_t*)s)[x]; r = p >> 16 & 255; g = p >> 8 & 255; b = p & 255; }
			else if (fmt == RETRO_PIXEL_FORMAT_RGB565) { unsigned p = ((const uint16_t*)s)[x]; r = (p >> 11) * 255 / 31; g = (p >> 5 & 63) * 255 / 63; b = (p & 31) * 255 / 31; }
			else { unsigned p = ((const uint16_t*)s)[x]; r = (p >> 10 & 31) * 255 / 31; g = (p >> 5 & 31) * 255 / 31; b = (p & 31) * 255 / 31; }
			o[0] = r; o[1] = g; o[2] = b; hash = (hash ^ (r << 16 | g << 8 | b)) * 16777619u;
		}
	}
	if (hash != lasthash) { changed++; lasthash = hash; }
}
static void audio(int16_t l, int16_t r) { aabs += abs(l) + abs(r); an += 2; }
static size_t audiob(const int16_t *d, size_t n) { for (size_t i = 0; i < n * 2; i++) aabs += abs(d[i]); an += n * 2; return n; }
static void poll(void) {}
static int16_t input(unsigned p, unsigned dev, unsigned ix, unsigned id) {
	(void)ix; if (p || (dev & 255) != RETRO_DEVICE_JOYPAD) return 0;
	if (id == RETRO_DEVICE_ID_JOYPAD_MASK) return (int16_t)pressed;
	return pressed >> id & 1;
}
#define TW 240
#define TH 180
static uint8_t *strip; static int npic, cols;
static void snap(int i) {
	if (!pic) return;
	for (int y = 0; y < TH; y++) for (int x = 0; x < TW - 4; x++) {
		unsigned x0 = x * pw / (TW - 4), x1 = (x + 1) * pw / (TW - 4), y0 = y * ph / TH, y1 = (y + 1) * ph / TH, n = 0, c[3] = {0,0,0};
		if (x1 <= x0) { x1 = x0 + 1; }
		if (y1 <= y0) { y1 = y0 + 1; }
		for (unsigned yy = y0; yy < y1; yy++) for (unsigned xx = x0; xx < x1; xx++, n++) for (int k = 0; k < 3; k++) c[k] += pic[(yy * pw + xx) * 3 + k];
		uint8_t *o = strip + ((size_t)y * cols * TW + i * TW + x) * 3; for (int k = 0; k < 3; k++) o[k] = c[k] / n;
	}
}
static void bmp(const char *f, const uint8_t *rgb, int w, int h) {
	FILE *o = fopen(f, "wb"); if (!o) return; int row = (w * 3 + 3) & ~3; uint32_t v;
	uint8_t hd[54] = { 'B','M' }; v = 54 + row * h; memcpy(hd + 2, &v, 4); v = 54; memcpy(hd + 10, &v, 4); v = 40; memcpy(hd + 14, &v, 4);
	memcpy(hd + 18, &w, 4); memcpy(hd + 22, &h, 4); hd[26] = 1; hd[28] = 24; fwrite(hd, 1, 54, o);
	uint8_t *l = calloc(1, row);
	for (int y = h - 1; y >= 0; y--) { for (int x = 0; x < w; x++) { const uint8_t *s = rgb + ((size_t)y * w + x) * 3; l[x*3] = s[2]; l[x*3+1] = s[1]; l[x*3+2] = s[0]; } fwrite(l, 1, row, o); }
	free(l); fclose(o);
}
int main(int argc, char **argv) {
	if (argc < 6) { puts("coretest core game out seconds pictures [start=s,s,...] [key=value]"); return 2; }
	int secs = atoi(argv[4]); npic = atoi(argv[5]); cols = npic; double starts[64]; int ns = 0; char tmp[1100];
	snprintf(tmp, sizeof tmp, "%s.log", argv[3]); lg = fopen(tmp, "w"); if (!lg) return 3;
	snprintf(dir, sizeof dir, "%s", argv[3]); { char *a = strrchr(dir, '/'), *b = strrchr(dir, '\\'); char *q = a > b ? a : b; if (q) *q = 0; else strcpy(dir, "."); }
	for (int i = 6; i < argc; i++) {
		char *e = strchr(argv[i], '='); if (!e) continue;
		if (!strncmp(argv[i], "start=", 6)) { for (char *p = argv[i] + 6; *p && ns < 64;) { starts[ns++] = strtod(p, &p); if (*p == ',') p++; else break; } continue; }
		snprintf(ovr[novr].k, 96, "%.*s", (int)(e - argv[i]), argv[i]); snprintf(ovr[novr].v, 128, "%s", e + 1); novr++;
	}
	LIB l = OPEN(argv[1]); if (!l) {
#ifndef _WIN32
		printf("%s\n", dlerror());
#endif
		printf("cannot load core\n"); fprintf(lg, "cannot load core\n"); return 4; }
#define F(r,n,a) r (*n) a = (r (*) a)SYM(l, #n); if (!n) { printf("no " #n "\n"); return 5; }
	F(void, retro_set_environment, (retro_environment_t)) F(void, retro_set_video_refresh, (retro_video_refresh_t))
	F(void, retro_set_audio_sample, (retro_audio_sample_t)) F(void, retro_set_audio_sample_batch, (retro_audio_sample_batch_t))
	F(void, retro_set_input_poll, (retro_input_poll_t)) F(void, retro_set_input_state, (retro_input_state_t))
	F(void, retro_init, (void)) F(void, retro_deinit, (void)) F(void, retro_run, (void)) F(void, retro_unload_game, (void))
	F(bool, retro_load_game, (const struct retro_game_info*)) F(void, retro_get_system_info, (struct retro_system_info*)) F(void, retro_get_system_av_info, (struct retro_system_av_info*))
	retro_set_environment(env); retro_set_video_refresh(video); retro_set_audio_sample(audio); retro_set_audio_sample_batch(audiob); retro_set_input_poll(poll); retro_set_input_state(input);
	retro_init(); struct retro_game_info gi = { argv[2], NULL, 0, NULL }; struct retro_system_info si; memset(&si, 0, sizeof si); retro_get_system_info(&si);
	if (!si.need_fullpath) { FILE *f = fopen(argv[2], "rb"); if (f) { fseek(f, 0, SEEK_END); long n = ftell(f); rewind(f); void *b = malloc(n); gi.size = fread(b, 1, n, f); gi.data = b; fclose(f); } }
	if (!retro_load_game(&gi)) { printf("%s LOAD FAILED\n", argv[3]); fprintf(lg, "LOAD FAILED\n"); fclose(lg); return 6; }
	struct retro_system_av_info av; memset(&av, 0, sizeof av); retro_get_system_av_info(&av);
	strip = calloc(3, (size_t)cols * TW * TH); unsigned long total = secs * 60ul; int done = 0; unsigned long lastch = 0, seen = 0;
	for (frame = 0; frame < total && !stop; frame++) {
		pressed = 0; for (int i = 0; i < ns; i++) if (frame >= starts[i] * 60 && frame < starts[i] * 60 + 8) pressed = 1u << RETRO_DEVICE_ID_JOYPAD_START;
		retro_run(); if (changed != seen) { seen = changed; lastch = frame; }
		if (frame + 1 == total * (done + 1) / npic) { snap(done++); fflush(lg); }
	}
	snprintf(tmp, sizeof tmp, "%s.bmp", argv[3]); bmp(tmp, strip, cols * TW, TH);
	printf("%s ok changed=%lu last=%lus loud=%.0f %ux%u\n", argv[3], changed, lastch / 60, an ? aabs / an : 0, pw, ph);
	fprintf(lg, "END changed=%lu last=%lus loud=%.0f\n", changed, lastch / 60, an ? aabs / an : 0);
	retro_unload_game(); retro_deinit(); fclose(lg); return 0;
}
