/* Native Smacker (.SM4 / .SMK) movie player for CorsixTH on Mac OS 9 using libsmacker.
 * Single-threaded cooperative playback: blits 8-bit palettized frames directly to
 * THRenderTarget's RGB555 GWorld and streams decoded PCM to Mac9Audio. */
#include "config.h"
#ifdef CORSIX_TH_USE_LIBSMACKER

#include "th_movie.h"
#include "th_gfx.h"
#include "mac9_sys.h"
#include "mac9_audio.h"

extern "C" {
#include "smacker.h"
}

#include <string.h>

THMovie::THMovie()
    : m_pSmk(NULL)
    , m_iNativeWidth(0)
    , m_iNativeHeight(0)
    , m_bHasAudio(false)
    , m_iAudioChannels(1)
    , m_iAudioBitdepth(8)
    , m_iAudioRate(22050)
    , m_dUsPerFrame(66667.0)
    , m_uFrameCount(0)
    , m_uCurFrame(0)
    , m_bPlaying(false)
    , m_uStartUs(0)
    , m_iX(0), m_iY(0), m_iWidth(0), m_iHeight(0)
    , m_iChannel(-1)
{
}

THMovie::~THMovie()
{
    unload();
}

bool THMovie::moviesEnabled()
{
    return true;
}

bool THMovie::load(const char* szFilepath)
{
    unload();
    if (!szFilepath || !*szFilepath) {
        m_sLastError = "Empty movie filepath";
        return false;
    }
    Mac9_SetCaption("ThemeHospi9 - Loading movie...");

    m_pSmk = smk_open_file(szFilepath, SMK_MODE_DISK);
    if (!m_pSmk) {
        m_sLastError = std::string("libsmacker failed to open: ") + szFilepath;
        return false;
    }

    unsigned long cur = 0, total = 0;
    double usf = 66667.0;
    smk_info_all(m_pSmk, &cur, &total, &usf);
    m_uFrameCount = total;
    m_dUsPerFrame = (usf > 1000.0) ? usf : 66667.0;

    unsigned long w = 0, h = 0;
    unsigned char y_scale = 0;
    smk_info_video(m_pSmk, &w, &h, &y_scale);
    m_iNativeWidth = (int)w;
    m_iNativeHeight = (int)h;
    if (y_scale == SMK_FLAG_Y_DOUBLE || y_scale == SMK_FLAG_Y_INTERLACE)
        m_iNativeHeight *= 2;

    unsigned char track_mask = 0;
    unsigned char ch[7] = {0};
    unsigned char bd[7] = {0};
    unsigned long rate[7] = {0};
    smk_info_audio(m_pSmk, &track_mask, ch, bd, rate);

    m_bHasAudio = (track_mask & SMK_AUDIO_TRACK_0) != 0 && rate[0] > 0;
    if (m_bHasAudio) {
        m_iAudioChannels = ch[0] ? ch[0] : 1;
        m_iAudioBitdepth = bd[0] ? bd[0] : 8;
        m_iAudioRate = (int)rate[0];
        smk_enable_all(m_pSmk, SMK_VIDEO_TRACK | SMK_AUDIO_TRACK_0);
    } else {
        smk_enable_all(m_pSmk, SMK_VIDEO_TRACK);
    }

    return true;
}

void THMovie::unload()
{
    if (m_bPlaying) {
        m_bPlaying = false;
        Mac9Audio_MovieStop();
    }
    if (m_pSmk) {
        smk_close(m_pSmk);
        m_pSmk = NULL;
    }
    m_iNativeWidth = 0;
    m_iNativeHeight = 0;
    m_bHasAudio = false;
    m_uFrameCount = 0;
    m_uCurFrame = 0;
}

void THMovie::play(int iX, int iY, int iWidth, int iHeight, int iChannel)
{
    if (!m_pSmk) {
        m_sLastError = "No movie loaded";
        return;
    }

    m_iX = iX;
    m_iY = iY;
    m_iWidth = iWidth > 0 ? iWidth : m_iNativeWidth;
    m_iHeight = iHeight > 0 ? iHeight : m_iNativeHeight;
    m_iChannel = iChannel;

    if (m_bHasAudio && Mac9Audio_IsReady()) {
        Mac9Audio_MovieStart(m_iAudioRate, m_iAudioChannels, m_iAudioBitdepth);
    }

    char res = smk_first(m_pSmk);
    if (res == SMK_ERROR) {
        m_sLastError = "Failed to decode first Smacker frame";
        stop();
        return;
    }

    m_uCurFrame = 0;
    m_uStartUs = Mac9_GetMicroseconds();
    m_bPlaying = true;

    if (m_bHasAudio) {
        const unsigned char* aud = smk_get_audio(m_pSmk, 0);
        unsigned long aud_sz = smk_get_audio_size(m_pSmk, 0);
        if (aud && aud_sz > 0)
            Mac9Audio_MovieFeed(aud, aud_sz);
    }

    /* Draw first frame immediately */
    THRenderTarget* pTarget = THRenderTarget::getActiveTarget();
    if (pTarget) {
        unsigned long sw = 0, sh = 0;
        unsigned char ys = 0;
        smk_info_video(m_pSmk, &sw, &sh, &ys);
        const unsigned char* vid = smk_get_video(m_pSmk);
        const unsigned char* pal = smk_get_palette(m_pSmk);
        if (vid && pal) {
            pTarget->blitIndexedFrame(vid, pal, (int)sw, (int)sh, m_iX, m_iY, m_iWidth, m_iHeight);
            pTarget->presentNow();
        }
    }
}

void THMovie::stop()
{
    if (m_bPlaying) {
        m_bPlaying = false;
        Mac9Audio_MovieStop();
        Mac9Event ev;
        memset(&ev, 0, sizeof(ev));
        ev.type = MAC9_EV_MOVIE_OVER;
        Mac9_PushEvent(&ev);
    }
}

int THMovie::getNativeHeight() { return m_iNativeHeight; }
int THMovie::getNativeWidth() { return m_iNativeWidth; }
bool THMovie::hasAudioTrack() { return m_bHasAudio; }
bool THMovie::requiresVideoReset() { return false; }

const char* THMovie::getLastError() { return m_sLastError.c_str(); }
void THMovie::clearLastError() { m_sLastError.clear(); }

void THMovie::refresh()
{
    if (!m_bPlaying || !m_pSmk)
        return;

    uint64_t now = Mac9_GetMicroseconds();
    uint64_t elapsed = (now >= m_uStartUs) ? (now - m_uStartUs) : 0;
    unsigned long target_frame = (unsigned long)((double)elapsed / m_dUsPerFrame);

    /* Never starve input if PPC decoding falls behind realtime */
    if (target_frame > m_uCurFrame + 5) {
        m_uStartUs = now - (uint64_t)((double)(m_uCurFrame + 1) * m_dUsPerFrame);
        target_frame = m_uCurFrame + 1;
    }

    bool drew = false;
    int steps = 0;
    while (m_uCurFrame < target_frame && m_bPlaying && steps < 2) {
        char res = smk_next(m_pSmk);
        if (res == SMK_DONE || res == SMK_ERROR) {
            stop();
            return;
        }
        m_uCurFrame++;
        steps++;
        if (m_bHasAudio) {
            const unsigned char* aud = smk_get_audio(m_pSmk, 0);
            unsigned long aud_sz = smk_get_audio_size(m_pSmk, 0);
            if (aud && aud_sz > 0)
                Mac9Audio_MovieFeed(aud, aud_sz);
        }
        drew = true;
    }

    if (drew) {
        THRenderTarget* pTarget = THRenderTarget::getActiveTarget();
        if (pTarget) {
            unsigned long sw = 0, sh = 0;
            unsigned char ys = 0;
            smk_info_video(m_pSmk, &sw, &sh, &ys);
            const unsigned char* vid = smk_get_video(m_pSmk);
            const unsigned char* pal = smk_get_palette(m_pSmk);
            if (vid && pal) {
                pTarget->blitIndexedFrame(vid, pal, (int)sw, (int)sh, m_iX, m_iY, m_iWidth, m_iHeight);
                pTarget->presentNow();
            }
        }
    }
}

void THMovie::deallocatePictureBuffer() {}
void THMovie::allocatePictureBuffer() {}
void THMovie::readStreams() {}
void THMovie::runVideo() {}
void THMovie::copyAudioToStream(uint8_t* pbStream, int iStreamSize)
{
    (void)pbStream;
    (void)iStreamSize;
}

#endif // CORSIX_TH_USE_LIBSMACKER
