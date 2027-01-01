/*
Copyright (C) 2026 NZ:P Team

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.

See the GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
*/
#include "../../nzportable_def.h"
#include "sdl_local.h"
#ifdef __EMSCRIPTEN__
#include <SDL_mixer.h>
#endif

#define SDL_DMA_SAMPLES 32768
#ifndef SDL_AUDIO_BUFFER_FRAMES
#define SDL_AUDIO_BUFFER_FRAMES 1024
#endif
#ifdef __EMSCRIPTEN__
static qboolean web_audio_open;
#else
static SDL_AudioDeviceID audio_device;
#endif
static unsigned int audio_position;

static void SDLCALL AudioCallback(void *userdata, Uint8 *stream, int length)
{
	int bytes = shm->samples * (shm->samplebits / 8);
	int offset = (audio_position * (shm->samplebits / 8)) % bytes;
	int first = length < bytes - offset ? length : bytes - offset;
	(void)userdata;
#ifdef __EMSCRIPTEN__
	SDL_MixAudioFormat(stream, shm->buffer + offset, AUDIO_S16SYS, first, SDL_MIX_MAXVOLUME);
	memset(shm->buffer + offset, 0, first);
	if (first < length) {
		SDL_MixAudioFormat(stream + first, shm->buffer, AUDIO_S16SYS, length - first, SDL_MIX_MAXVOLUME);
		memset(shm->buffer, 0, length - first);
	}
#else
	memcpy(stream, shm->buffer + offset, first);
	if (first < length)
		memcpy(stream + first, shm->buffer, length - first);
#endif
	audio_position = (audio_position + length / (shm->samplebits / 8)) % shm->samples;
}

qboolean SNDDMA_Init(void)
{
	SDL_AudioSpec wanted, obtained;
#ifdef __EMSCRIPTEN__
	int channels;
#endif

	memset(&wanted, 0, sizeof(wanted));
	wanted.freq = 44100;
	wanted.format = AUDIO_S16SYS;
	wanted.channels = 2;
	wanted.samples = SDL_AUDIO_BUFFER_FRAMES;
	wanted.callback = AudioCallback;
#ifdef __EMSCRIPTEN__
	if (Mix_OpenAudio(wanted.freq, wanted.format, wanted.channels, wanted.samples) < 0) {
		Con_Printf("SDL audio disabled: %s\n", Mix_GetError());
		return false;
	}
	web_audio_open = true;
	Mix_QuerySpec(&obtained.freq, &obtained.format, &channels);
	obtained.channels = channels;
#else
	audio_device = SDL_OpenAudioDevice(NULL, 0, &wanted, &obtained, 0);
	if (!audio_device) {
		Con_Printf("SDL audio disabled: %s\n", SDL_GetError());
		return false;
	}
#endif
	shm = &sn;
	shm->splitbuffer = 0;
	shm->samplebits = 16;
	shm->speed = obtained.freq;
	shm->channels = obtained.channels;
	shm->samples = SDL_DMA_SAMPLES;
	shm->samplepos = 0;
	shm->submission_chunk = 1;
	audio_position = 0;
	shm->buffer = calloc(SDL_DMA_SAMPLES * (shm->samplebits / 8), sizeof(*shm->buffer));
	if (!shm->buffer) {
#ifdef __EMSCRIPTEN__
		Mix_CloseAudio();
		web_audio_open = false;
#else
		SDL_CloseAudioDevice(audio_device);
		audio_device = 0;
#endif
		return false;
	}
#ifdef __EMSCRIPTEN__
	Mix_SetPostMix(AudioCallback, NULL);
#else
	SDL_PauseAudioDevice(audio_device, 0);
#endif
	return true;
}

int SNDDMA_GetDMAPos(void) { return (int)audio_position; }
void SNDDMA_Submit(void) {}

void SNDDMA_Shutdown(void)
{
#ifdef __EMSCRIPTEN__
	if (web_audio_open) {
		Mix_SetPostMix(NULL, NULL);
		Mix_CloseAudio();
		web_audio_open = false;
	}
#else
	if (audio_device)
		SDL_CloseAudioDevice(audio_device);
	audio_device = 0;
#endif
	free(shm ? shm->buffer : NULL);
}
