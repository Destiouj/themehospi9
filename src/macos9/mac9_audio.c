/* Native Mac OS 9 Sound Manager PCM mixer (SFX voices + Smacker movie stream).
 *
 * Uses FunkyMac's proven interrupt-safe 4-buffer pattern:
 *   - The Sound Manager callback ONLY sets a bit in g_cb.done_mask (no Toolbox calls at interrupt time!).
 *   - The main thread calls Mac9Audio_PollFinished() / Mac9Audio_Pump() to mix & queue buffers safely. */
#include "mac9_audio.h"
#include "mac9_sys.h"

#include <stdlib.h>
#include <string.h>

extern pascal OSErr HoldMemory(void *address, unsigned long count);
extern pascal OSErr UnholdMemory(void *address, unsigned long count);

enum {
    kAudDefaultRate = 22050,
    kAudHwBufs = 4,
    kAudHwFrames = 1024, /* ~46 ms at 22050 Hz */
    kMaxSfxVoices = 16,
    kMovieRingFrames = 32768,

    kRecSampledSynth = 5,
    kRecInitStereo = 0x00C0L,
    kRecQuietCmd = 3,
    kRecFlushCmd = 4,
    kRecCallBackCmd = 13,
    kRecBufferCmd = 81,
    kRecExtSH = 0xFF,
    kRecMiddleC = 60,
    kRecSndCbProcInfo = 0x000003C0UL,
    kRecPowerPCISA = 1
};

typedef struct ThSndCommand {
    uint16_t cmd;
    int16_t param1;
    int32_t param2;
} ThSndCommand;

typedef struct __attribute__((packed)) ThExtSoundHeader {
    Ptr samplePtr;
    uint32_t numChannels;
    uint32_t sampleRate;
    uint32_t loopStart;
    uint32_t loopEnd;
    uint8_t encode;
    uint8_t baseFrequency;
    uint32_t numFrames;
    uint8_t AIFFSampleRate[10];
    Ptr markerChunk;
    Ptr instrumentChunks;
    Ptr AESRecording;
    uint16_t sampleSize;
    uint16_t futureUse1;
    uint32_t futureUse2;
    uint32_t futureUse3;
    uint32_t futureUse4;
} ThExtSoundHeader;

typedef void *ThSndChanPtr;
typedef void *ThUPP;

typedef pascal OSErr (*SndNewChannelFn)(ThSndChanPtr *chan, short synth, long init, ThUPP userRoutine);
typedef pascal OSErr (*SndDisposeChannelFn)(ThSndChanPtr chan, Boolean quietNow);
typedef pascal OSErr (*SndDoCommandFn)(ThSndChanPtr chan, const ThSndCommand *cmd, Boolean noWait);
typedef pascal OSErr (*SndDoImmediateFn)(ThSndChanPtr chan, const ThSndCommand *cmd);
typedef pascal ThUPP (*NewRoutineDescFn)(void *theProc, uint32_t theProcInfo, int8_t theISA);
typedef pascal void (*DisposeRoutineDescFn)(ThUPP theProcPtr);

static struct {
    bool tried, ok;
    SndNewChannelFn SndNewChannel;
    SndDisposeChannelFn SndDisposeChannel;
    SndDoCommandFn SndDoCommand;
    SndDoImmediateFn SndDoImmediate;
    NewRoutineDescFn NewRoutineDesc;
    DisposeRoutineDescFn DisposeRoutineDesc;
} g_sm;

typedef struct CbState {
    volatile uint32_t done_mask;
    volatile uint32_t generation;
} CbState;

static CbState g_cb;
static bool g_slot_busy[kAudHwBufs];

typedef struct SfxVoice {
    bool active;
    bool finished_pending;
    const uint8_t *pcm;
    uint32_t total_frames;
    uint32_t pos_fp;   /* 16.16 fixed point frame position */
    uint32_t step_fp;  /* 16.16 fixed point step */
    int channels;
    int bits;
    int volume;        /* 0..128 */
} SfxVoice;

static SfxVoice g_voices[kMaxSfxVoices];

/* Movie PCM ring buffer (stereo 16-bit signed host-endian = big-endian on PPC) */
static int16_t g_movie_ring[kMovieRingFrames * 2];
static uint32_t g_movie_r = 0;
static uint32_t g_movie_w = 0;
static bool g_movie_active = false;
static int g_movie_src_rate = 22050;
static int g_movie_src_ch = 1;
static int g_movie_src_bits = 8;

static int g_out_rate = kAudDefaultRate;
static bool g_ready = false;
static ThSndChanPtr g_chan = NULL;
static ThUPP g_cb_upp = NULL;
static int16_t g_hw_pcm[kAudHwBufs][kAudHwFrames * 2];
static ThExtSoundHeader g_hw_hdr[kAudHwBufs];

static inline void mem_barrier(void)
{
#if defined(__powerpc__) || defined(__ppc__)
    __asm__ __volatile__("sync" ::: "memory");
#else
    __asm__ __volatile__("" ::: "memory");
#endif
}

/* Interrupt-time callback: ONLY flips a bit in g_cb.done_mask. Never calls Toolbox! */
static pascal void snd_callback(ThSndChanPtr chan, ThSndCommand *cmd)
{
    (void)chan;
    if (!cmd)
        return;
    uint32_t gen = (uint32_t)((uint16_t)cmd->param1 >> 4);
    uint32_t slot = (uint32_t)((uint16_t)cmd->param1 & 0x0Fu);
    if (gen != g_cb.generation || slot >= kAudHwBufs)
        return;
    g_cb.done_mask |= (1u << slot);
    mem_barrier();
}

static Ptr find_sm_sym(ConnectionID conn, const unsigned char *name)
{
    Ptr sym = NULL;
    SymClass cls;
    if (FindSymbol(conn, (ConstStr255Param)name, &sym, &cls) != noErr)
        return NULL;
    return sym;
}

static bool resolve_sound_manager(void)
{
    if (g_sm.tried)
        return g_sm.ok;
    g_sm.tried = true;

    ConnectionID conn;
    Ptr main_addr = NULL;
    Str255 err_name;
    OSErr err = GetSharedLibrary((ConstStr63Param)"\pInterfaceLib",
                                 kPowerPCArch, kReferenceCFrag,
                                 &conn, &main_addr, err_name);
    if (err != noErr)
        return false;

    g_sm.SndNewChannel = (SndNewChannelFn)find_sm_sym(conn, (const unsigned char *)"\pSndNewChannel");
    g_sm.SndDisposeChannel = (SndDisposeChannelFn)find_sm_sym(conn, (const unsigned char *)"\pSndDisposeChannel");
    g_sm.SndDoCommand = (SndDoCommandFn)find_sm_sym(conn, (const unsigned char *)"\pSndDoCommand");
    g_sm.SndDoImmediate = (SndDoImmediateFn)find_sm_sym(conn, (const unsigned char *)"\pSndDoImmediate");
    g_sm.NewRoutineDesc = (NewRoutineDescFn)find_sm_sym(conn, (const unsigned char *)"\pNewRoutineDescriptor");
    g_sm.DisposeRoutineDesc = (DisposeRoutineDescFn)find_sm_sym(conn, (const unsigned char *)"\pDisposeRoutineDescriptor");

    g_sm.ok = g_sm.SndNewChannel && g_sm.SndDisposeChannel && g_sm.SndDoCommand &&
              g_sm.SndDoImmediate && g_sm.NewRoutineDesc && g_sm.DisposeRoutineDesc;
    return g_sm.ok;
}

static inline int16_t read_sample_le(const uint8_t *pcm, uint32_t frame, int ch, int channels, int bits)
{
    uint32_t idx = frame * (uint32_t)channels + (uint32_t)(ch < channels ? ch : 0);
    if (bits == 8) {
        return (int16_t)(((int)pcm[idx] - 128) << 8);
    } else {
        const uint8_t *b = pcm + idx * 2;
        return (int16_t)((uint16_t)b[0] | ((uint16_t)b[1] << 8));
    }
}

/* libsmacker outputs 16-bit PCM in host byte order (big-endian on PowerPC). */
static inline int16_t read_sample_host(const uint8_t *pcm, uint32_t frame, int ch, int channels, int bits)
{
    uint32_t idx = frame * (uint32_t)channels + (uint32_t)(ch < channels ? ch : 0);
    if (bits == 8) {
        return (int16_t)(((int)pcm[idx] - 128) << 8);
    } else {
        return ((const int16_t *)pcm)[idx];
    }
}

static void mix_buffer(int16_t *dst, int frames)
{
    for (int i = 0; i < frames; ++i) {
        int32_t L = 0;
        int32_t R = 0;

        if (g_movie_active && g_movie_r != g_movie_w) {
            uint32_t slot = g_movie_r & (kMovieRingFrames - 1);
            L += g_movie_ring[slot * 2];
            R += g_movie_ring[slot * 2 + 1];
            g_movie_r++;
        }

        for (int v = 0; v < kMaxSfxVoices; ++v) {
            SfxVoice *sv = &g_voices[v];
            if (!sv->active)
                continue;
            uint32_t frame = sv->pos_fp >> 16;
            if (frame >= sv->total_frames) {
                sv->active = false;
                sv->finished_pending = true;
                continue;
            }
            int32_t sL = read_sample_le(sv->pcm, frame, 0, sv->channels, sv->bits);
            int32_t sR = (sv->channels > 1)
                       ? read_sample_le(sv->pcm, frame, 1, sv->channels, sv->bits)
                       : sL;
            L += (sL * sv->volume) >> 7;
            R += (sR * sv->volume) >> 7;
            sv->pos_fp += sv->step_fp;
        }

        if (L > 32767) L = 32767;
        else if (L < -32768) L = -32768;
        if (R > 32767) R = 32767;
        else if (R < -32768) R = -32768;

        dst[i * 2] = (int16_t)L;
        dst[i * 2 + 1] = (int16_t)R;
    }
}

static void pump_hw_buffers(void)
{
    if (!g_ready || !g_chan)
        return;

    uint32_t mask = g_cb.done_mask;
    if (mask) {
        g_cb.done_mask = 0;
        mem_barrier();
        for (int i = 0; i < kAudHwBufs; ++i) {
            if (mask & (1u << i))
                g_slot_busy[i] = false;
        }
    }

    bool any_work = (g_movie_active && g_movie_r != g_movie_w);
    if (!any_work) {
        for (int v = 0; v < kMaxSfxVoices; ++v) {
            if (g_voices[v].active) {
                any_work = true;
                break;
            }
        }
    }
    if (!any_work)
        return;

    for (int i = 0; i < kAudHwBufs; ++i) {
        if (g_slot_busy[i])
            continue;
        mix_buffer(g_hw_pcm[i], kAudHwFrames);
        g_hw_hdr[i].numFrames = kAudHwFrames;

        ThSndCommand bcmd;
        bcmd.cmd = kRecBufferCmd;
        bcmd.param1 = 0;
        bcmd.param2 = (int32_t)(uintptr_t)&g_hw_hdr[i];

        ThSndCommand ccmd;
        ccmd.cmd = kRecCallBackCmd;
        ccmd.param1 = (int16_t)((g_cb.generation << 4) | (uint32_t)i);
        ccmd.param2 = kAudHwFrames;

        if (g_sm.SndDoCommand(g_chan, &bcmd, true) == noErr) {
            g_sm.SndDoCommand(g_chan, &ccmd, true);
            g_slot_busy[i] = true;
        }
    }
}

bool Mac9Audio_Init(int sample_rate, int channels)
{
    (void)channels;
    if (g_ready)
        return true;
    if (!resolve_sound_manager())
        return false;

    g_out_rate = (sample_rate > 0) ? sample_rate : kAudDefaultRate;
    memset(g_voices, 0, sizeof(g_voices));
    memset(g_hw_pcm, 0, sizeof(g_hw_pcm));
    memset(g_slot_busy, 0, sizeof(g_slot_busy));
    g_cb.done_mask = 0;
    g_cb.generation = 1;
    g_movie_r = 0;
    g_movie_w = 0;
    g_movie_active = false;

    HoldMemory(&g_cb, sizeof(g_cb));
    HoldMemory(g_hw_pcm, sizeof(g_hw_pcm));
    HoldMemory(g_hw_hdr, sizeof(g_hw_hdr));

    g_cb_upp = g_sm.NewRoutineDesc((void *)snd_callback, kRecSndCbProcInfo, kRecPowerPCISA);
    if (!g_cb_upp)
        return false;

    OSErr err = g_sm.SndNewChannel(&g_chan, kRecSampledSynth, kRecInitStereo, g_cb_upp);
    if (err != noErr || !g_chan) {
        g_sm.DisposeRoutineDesc(g_cb_upp);
        g_cb_upp = NULL;
        return false;
    }

    for (int i = 0; i < kAudHwBufs; ++i) {
        memset(&g_hw_hdr[i], 0, sizeof(g_hw_hdr[i]));
        g_hw_hdr[i].samplePtr = (Ptr)g_hw_pcm[i];
        g_hw_hdr[i].numChannels = 2;
        g_hw_hdr[i].sampleRate = ((uint32_t)g_out_rate) << 16;
        g_hw_hdr[i].encode = kRecExtSH;
        g_hw_hdr[i].baseFrequency = kRecMiddleC;
        g_hw_hdr[i].numFrames = kAudHwFrames;
        g_hw_hdr[i].sampleSize = 16;
    }

    g_ready = true;
    return true;
}

void Mac9Audio_Shutdown(void)
{
    if (!g_ready)
        return;
    g_cb.generation = (g_cb.generation + 1u) & 0x0FFFu;
    mem_barrier();
    if (g_chan) {
        ThSndCommand cmd;
        cmd.cmd = kRecFlushCmd;
        cmd.param1 = 0;
        cmd.param2 = 0;
        g_sm.SndDoImmediate(g_chan, &cmd);
        cmd.cmd = kRecQuietCmd;
        g_sm.SndDoImmediate(g_chan, &cmd);
        g_sm.SndDisposeChannel(g_chan, true);
        g_chan = NULL;
    }
    if (g_cb_upp) {
        g_sm.DisposeRoutineDesc(g_cb_upp);
        g_cb_upp = NULL;
    }
    UnholdMemory(&g_cb, sizeof(g_cb));
    UnholdMemory(g_hw_pcm, sizeof(g_hw_pcm));
    UnholdMemory(g_hw_hdr, sizeof(g_hw_hdr));
    g_ready = false;
}

bool Mac9Audio_IsReady(void) { return g_ready; }
int Mac9Audio_GetSampleRate(void) { return g_out_rate; }

int Mac9Audio_PlayPCM(const uint8_t *pcm, size_t byte_len,
                      int sample_rate, int channels, int bits_per_sample,
                      int volume_0_128, int channel_hint)
{
    if (!g_ready || !pcm || byte_len == 0 || sample_rate <= 0)
        return -1;
    if (channels < 1) channels = 1;
    if (bits_per_sample != 8 && bits_per_sample != 16)
        return -1;

    int slot = -1;
    if (channel_hint >= 0 && channel_hint < kMaxSfxVoices) {
        slot = channel_hint;
    } else {
        for (int i = 0; i < kMaxSfxVoices; ++i) {
            if (!g_voices[i].active) {
                slot = i;
                break;
            }
        }
    }
    if (slot < 0)
        return -1;

    uint32_t bytes_per_frame = (uint32_t)(channels * (bits_per_sample / 8));
    uint32_t total_frames = (uint32_t)(byte_len / bytes_per_frame);
    if (total_frames == 0)
        return -1;

    SfxVoice *sv = &g_voices[slot];
    sv->active = false;
    sv->finished_pending = false;
    sv->pcm = pcm;
    sv->total_frames = total_frames;
    sv->pos_fp = 0;
    sv->step_fp = (uint32_t)(((uint64_t)sample_rate << 16) / (uint64_t)g_out_rate);
    if (sv->step_fp == 0)
        sv->step_fp = 1;
    sv->channels = channels;
    sv->bits = bits_per_sample;
    if (volume_0_128 < 0) volume_0_128 = 0;
    if (volume_0_128 > 128) volume_0_128 = 128;
    sv->volume = volume_0_128;
    sv->active = true;

    pump_hw_buffers();
    return slot;
}

void Mac9Audio_StopChannel(int channel)
{
    if (channel >= 0 && channel < kMaxSfxVoices) {
        g_voices[channel].active = false;
        g_voices[channel].finished_pending = false;
    }
}

void Mac9Audio_StopAllSFX(void)
{
    for (int i = 0; i < kMaxSfxVoices; ++i) {
        g_voices[i].active = false;
        g_voices[i].finished_pending = false;
    }
}

bool Mac9Audio_IsChannelPlaying(int channel)
{
    if (channel < 0 || channel >= kMaxSfxVoices)
        return false;
    return g_voices[channel].active;
}

void Mac9Audio_MovieStart(int sample_rate, int channels, int bits_per_sample)
{
    g_movie_active = false;
    g_movie_r = 0;
    g_movie_w = 0;
    g_movie_src_rate = (sample_rate > 0) ? sample_rate : 22050;
    g_movie_src_ch = (channels >= 2) ? 2 : 1;
    g_movie_src_bits = (bits_per_sample == 16) ? 16 : 8;
    g_movie_active = true;
}

void Mac9Audio_MovieFeed(const uint8_t *pcm, size_t byte_len)
{
    if (!g_ready || !g_movie_active || !pcm || byte_len == 0)
        return;

    uint32_t bpf = (uint32_t)(g_movie_src_ch * (g_movie_src_bits / 8));
    uint32_t src_frames = (uint32_t)(byte_len / bpf);
    if (src_frames == 0)
        return;

    /* Fast path: exact rate match (e.g. 22050 Hz Smacker -> 22050 Hz Sound Manager) */
    if (g_movie_src_rate == g_out_rate) {
        for (uint32_t sf = 0; sf < src_frames; ++sf) {
            if ((g_movie_w - g_movie_r) >= (kMovieRingFrames - 1))
                break;
            int16_t sL = read_sample_host(pcm, sf, 0, g_movie_src_ch, g_movie_src_bits);
            int16_t sR = (g_movie_src_ch > 1)
                       ? read_sample_host(pcm, sf, 1, g_movie_src_ch, g_movie_src_bits)
                       : sL;
            uint32_t slot = g_movie_w & (kMovieRingFrames - 1);
            g_movie_ring[slot * 2] = sL;
            g_movie_ring[slot * 2 + 1] = sR;
            g_movie_w++;
        }
        pump_hw_buffers();
        return;
    }

    uint32_t dst_frames = (uint32_t)(((uint64_t)src_frames * (uint64_t)g_out_rate) / (uint64_t)g_movie_src_rate);
    if (dst_frames == 0)
        return;

    uint32_t step_fp = (uint32_t)(((uint64_t)src_frames << 16) / (uint64_t)dst_frames);
    uint32_t pos_fp = 0;

    for (uint32_t i = 0; i < dst_frames; ++i) {
        if ((g_movie_w - g_movie_r) >= (kMovieRingFrames - 1))
            break;
        uint32_t sf = pos_fp >> 16;
        if (sf >= src_frames)
            sf = src_frames - 1;
        int16_t sL = read_sample_host(pcm, sf, 0, g_movie_src_ch, g_movie_src_bits);
        int16_t sR = (g_movie_src_ch > 1)
                   ? read_sample_host(pcm, sf, 1, g_movie_src_ch, g_movie_src_bits)
                   : sL;
        uint32_t slot = g_movie_w & (kMovieRingFrames - 1);
        g_movie_ring[slot * 2] = sL;
        g_movie_ring[slot * 2 + 1] = sR;
        g_movie_w++;
        pos_fp += step_fp;
    }

    pump_hw_buffers();
}

void Mac9Audio_MovieStop(void)
{
    g_movie_active = false;
    g_movie_r = 0;
    g_movie_w = 0;
    /* Immediately flush any queued movie buffers so skipping cuts audio cleanly */
    if (g_ready && g_chan) {
        g_cb.generation = (g_cb.generation + 1u) & 0x0FFFu;
        g_cb.done_mask = 0;
        mem_barrier();
        ThSndCommand cmd;
        cmd.cmd = kRecFlushCmd;
        cmd.param1 = 0;
        cmd.param2 = 0;
        g_sm.SndDoImmediate(g_chan, &cmd);
        cmd.cmd = kRecQuietCmd;
        g_sm.SndDoImmediate(g_chan, &cmd);
        memset(g_slot_busy, 0, sizeof(g_slot_busy));
    }
}

void Mac9Audio_PollFinished(void)
{
    pump_hw_buffers();
    for (int i = 0; i < kMaxSfxVoices; ++i) {
        if (g_voices[i].finished_pending) {
            g_voices[i].finished_pending = false;
            Mac9Event ev;
            memset(&ev, 0, sizeof(ev));
            ev.type = MAC9_EV_SOUND_OVER;
            ev.sound_channel = i;
            Mac9_PushEvent(&ev);
        }
    }
}
