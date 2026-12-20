#ifndef THEMEHOSPI9_MAC9_AUDIO_H
#define THEMEHOSPI9_MAC9_AUDIO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

bool Mac9Audio_Init(int sample_rate, int channels);
void Mac9Audio_Shutdown(void);
bool Mac9Audio_IsReady(void);
int  Mac9Audio_GetSampleRate(void);

/* SFX voices (16-bit signed stereo/mono or 8-bit unsigned PCM) */
int  Mac9Audio_PlayPCM(const uint8_t *pcm, size_t byte_len,
                       int sample_rate, int channels, int bits_per_sample,
                       int volume_0_128, int channel_hint);
void Mac9Audio_StopChannel(int channel);
void Mac9Audio_StopAllSFX(void);
bool Mac9Audio_IsChannelPlaying(int channel);

/* Movie audio streaming ring buffer (PCM fed by libsmacker) */
void Mac9Audio_MovieStart(int sample_rate, int channels, int bits_per_sample);
void Mac9Audio_MovieFeed(const uint8_t *pcm, size_t byte_len);
void Mac9Audio_MovieStop(void);

/* Polls finished channels from main thread and posts MAC9_EV_SOUND_OVER */
void Mac9Audio_PollFinished(void);

#ifdef __cplusplus
}
#endif

#endif
