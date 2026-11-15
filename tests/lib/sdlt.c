/* sdlt.c - SDL3 on Gem-X (X4): the lib0 gate's checks of SDL3 before it has a screen of its own
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Each check prints "SDLT ok: ..." or "SDLT FAIL: ..."; it ends with "SDLT done, N failed" and
 * that count as its status.  SDL3 is built without X11, Wayland, KMS or a sound server (GEM's
 * backend comes in X5, KMS in X7): its offscreen video driver gives a window whose surface is
 * filled and read back, and the dummy audio driver opens a stream; its timer and threads run.
 */
#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>

static int failed;

static void check(int ok, const char *what)
{
	printf("SDLT %s: %s\n", ok ? "ok" : "FAIL", what);
	fflush(stdout);
	if (!ok)
		failed++;
}

static int SDLCALL count(void *data)
{
	SDL_AtomicInt *n = data;

	for (int i = 0; i < 1000; i++)
		SDL_AddAtomicInt(n, 1);
	return 7;
}

int main(void)
{
	char what[200];
	int v = SDL_GetVersion();

	snprintf(what, sizeof(what), "SDL %d.%d.%d linked", SDL_VERSIONNUM_MAJOR(v), SDL_VERSIONNUM_MINOR(v),
		 SDL_VERSIONNUM_MICRO(v));
	check(SDL_VERSIONNUM_MAJOR(v) == 3, what);
	SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
	SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy");
	check(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_EVENTS), "SDL_Init: video, audio, events");
	check(SDL_GetCurrentVideoDriver() && !strcmp(SDL_GetCurrentVideoDriver(), "offscreen"), "video driver: offscreen");

	SDL_Window *w = SDL_CreateWindow("Gem-X", 64, 32, 0);
	SDL_Surface *s = w ? SDL_GetWindowSurface(w) : NULL;
	check(w && s, "a window and its surface");
	if (s) {
		SDL_Rect r = { 8, 8, 16, 8 };
		Uint8 cr = 0, cg = 0, cb = 0, ca = 0;

		SDL_FillSurfaceRect(s, NULL, SDL_MapSurfaceRGB(s, 0, 0, 0));
		SDL_FillSurfaceRect(s, &r, SDL_MapSurfaceRGB(s, 255, 0, 0));
		check(SDL_ReadSurfacePixel(s, 10, 10, &cr, &cg, &cb, &ca) && cr == 255 && cg == 0 && cb == 0,
		      "the surface filled and read back: red inside");
		check(SDL_ReadSurfacePixel(s, 40, 20, &cr, &cg, &cb, &ca) && cr == 0 && cg == 0 && cb == 0,
		      "black outside");
		check(SDL_UpdateWindowSurface(w), "SDL_UpdateWindowSurface");
	}

	SDL_AudioSpec spec = { SDL_AUDIO_S16, 2, 48000 };
	SDL_AudioStream *as = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, NULL, NULL);
	check(as != NULL && !strcmp(SDL_GetCurrentAudioDriver(), "dummy"), "audio: the dummy driver opens a stream");
	if (as)
		SDL_DestroyAudioStream(as);

	SDL_AtomicInt n;
	int st = 0;
	SDL_SetAtomicInt(&n, 0);
	SDL_Thread *a = SDL_CreateThread(count, "a", &n), *b = SDL_CreateThread(count, "b", &n);
	SDL_WaitThread(a, &st);
	SDL_WaitThread(b, NULL);
	check(SDL_GetAtomicInt(&n) == 2000 && st == 7, "two threads counting atomically, a thread's code");

	Uint64 t0 = SDL_GetTicks();
	SDL_Delay(50);
	Uint64 dt = SDL_GetTicks() - t0;
	snprintf(what, sizeof(what), "SDL_Delay(50): %llu ms", (unsigned long long)dt);
	check(dt >= 45 && dt < 500, what);

	if (w)
		SDL_DestroyWindow(w);
	SDL_Quit();
	printf("SDLT done, %d failed\n", failed);
	return failed;
}
