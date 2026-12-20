/* Big-endian-safe Theme Hospital SOUND-0.DAT archive & Mac OS 9 Sound Manager SFX player. */
#include "config.h"
#ifdef CORSIX_TH_MACOS9

#include "th_sound.h"
#include "th_endian.h"
#include "mac9_audio.h"

#include <math.h>
#include <string.h>
#include <new>

static bool parse_wav_chunk(const uint8_t* pBuf, size_t iLen,
                            const uint8_t** ppPcm, size_t* pPcmLen,
                            int* pSampleRate, int* pChannels, int* pBits)
{
    if (!pBuf || iLen < 12)
        return false;
    if (memcmp(pBuf, "RIFF", 4) != 0 || memcmp(pBuf + 8, "WAVE", 4) != 0)
        return false;

    int rate = 0, chans = 0, bits = 0;
    const uint8_t* pcm = NULL;
    size_t pcm_len = 0;

    size_t off = 12;
    while (off + 8 <= iLen) {
        const uint8_t* id = pBuf + off;
        uint32_t clen = th_read_le32(pBuf + off + 4);
        off += 8;
        if (off + clen > iLen)
            clen = (uint32_t)(iLen - off);

        if (memcmp(id, "fmt ", 4) == 0 && clen >= 16) {
            uint16_t fmt = th_read_le16(pBuf + off);
            if (fmt == 1) {
                chans = (int)th_read_le16(pBuf + off + 2);
                rate = (int)th_read_le32(pBuf + off + 4);
                bits = (int)th_read_le16(pBuf + off + 14);
            }
        } else if (memcmp(id, "data", 4) == 0) {
            pcm = pBuf + off;
            pcm_len = clen;
        }
        off += clen + (clen & 1u);
    }

    if (!pcm || pcm_len == 0 || rate <= 0 || chans <= 0 || (bits != 8 && bits != 16))
        return false;

    if (ppPcm) *ppPcm = pcm;
    if (pPcmLen) *pPcmLen = pcm_len;
    if (pSampleRate) *pSampleRate = rate;
    if (pChannels) *pChannels = chans;
    if (pBits) *pBits = bits;
    return true;
}

/* ---------------- THSoundArchive ---------------- */

THSoundArchive::THSoundArchive()
    : m_pFiles(NULL)
    , m_pData(NULL)
    , m_iFileCount(0)
{
    memset(&m_oHeader, 0, sizeof(m_oHeader));
}

THSoundArchive::~THSoundArchive()
{
    delete[] m_pData;
}

bool THSoundArchive::loadFromTHFile(const unsigned char* pData, size_t iDataLength)
{
    if (!pData || iDataLength < sizeof(uint32_t) + sizeof(th_header_t))
        return false;

    uint32_t iHeaderPosition = th_read_le32(pData + iDataLength - 4);
    if ((size_t)iHeaderPosition >= iDataLength - sizeof(th_header_t))
        return false;

    const uint8_t* h = pData + iHeaderPosition;
    m_oHeader.table_position = th_read_le32(h + 50);
    m_oHeader.table_length = th_read_le32(h + 58);

    if ((size_t)m_oHeader.table_position + (size_t)m_oHeader.table_length > iDataLength)
        return false;

    delete[] m_pData;
    m_pData = new (std::nothrow) unsigned char[iDataLength];
    if (!m_pData)
        return false;
    memcpy(m_pData, pData, iDataLength);

    m_iFileCount = m_oHeader.table_length / sizeof(th_fileinfo_t);
    m_pFiles = reinterpret_cast<th_fileinfo_t*>(m_pData + m_oHeader.table_position);

    /* Byte-swap each entry's position and length in place from LE -> host */
    for (size_t i = 0; i < m_iFileCount; ++i) {
        const uint8_t* raw = pData + m_oHeader.table_position + i * sizeof(th_fileinfo_t);
        m_pFiles[i].position = th_read_le32(raw + 18);
        m_pFiles[i].length = th_read_le32(raw + 26);
    }

    return true;
}

size_t THSoundArchive::getSoundCount() const
{
    return m_iFileCount;
}

const char* THSoundArchive::getSoundFilename(size_t iIndex) const
{
    if (iIndex >= m_iFileCount)
        return NULL;
    return m_pFiles[iIndex].filename;
}

bool THSoundArchive::getSoundData(size_t iIndex, const unsigned char** ppData, size_t* pLen) const
{
    if (iIndex >= m_iFileCount || !m_pData)
        return false;
    *ppData = m_pData + m_pFiles[iIndex].position;
    *pLen = m_pFiles[iIndex].length;
    return true;
}

size_t THSoundArchive::getSoundDuration(size_t iIndex)
{
    const unsigned char* pRaw = NULL;
    size_t iLen = 0;
    if (!getSoundData(iIndex, &pRaw, &iLen))
        return 0;

    const uint8_t* pcm = NULL;
    size_t pcm_len = 0;
    int rate = 0, chans = 0, bits = 0;
    if (!parse_wav_chunk(pRaw, iLen, &pcm, &pcm_len, &rate, &chans, &bits))
        return 0;

    uint64_t byte_rate = (uint64_t)rate * (uint64_t)chans * (uint64_t)(bits / 8);
    if (byte_rate == 0)
        return 0;
    return (size_t)(((uint64_t)pcm_len * 1000ULL) / byte_rate);
}

/* ---------------- THSoundEffects ---------------- */

THSoundEffects* THSoundEffects::ms_pSingleton = NULL;

THSoundEffects::THSoundEffects()
    : m_pArchive(NULL)
    , m_iChannelStatus(0)
    , m_iCameraX(0)
    , m_iCameraY(0)
    , m_fCameraRadius(1.0)
    , m_fMasterVolume(1.0)
    , m_fSoundEffectsVolume(0.5)
    , m_iPostionlessVolume(64)
    , m_bSoundEffectsOn(true)
{
    ms_pSingleton = this;
}

THSoundEffects::~THSoundEffects()
{
    if (ms_pSingleton == this)
        ms_pSingleton = NULL;
}

THSoundEffects* THSoundEffects::getSingleton()
{
    return ms_pSingleton;
}

void THSoundEffects::setSoundArchive(THSoundArchive* pArchive)
{
    m_pArchive = pArchive;
}

void THSoundEffects::_playRaw(size_t iIndex, int iVolume)
{
    if (!m_pArchive || !m_bSoundEffectsOn || iVolume <= 0)
        return;
    const unsigned char* pRaw = NULL;
    size_t iLen = 0;
    if (!m_pArchive->getSoundData(iIndex, &pRaw, &iLen))
        return;

    const uint8_t* pcm = NULL;
    size_t pcm_len = 0;
    int rate = 0, chans = 0, bits = 0;
    if (!parse_wav_chunk(pRaw, iLen, &pcm, &pcm_len, &rate, &chans, &bits))
        return;

    Mac9Audio_PlayPCM(pcm, pcm_len, rate, chans, bits, iVolume, -1);
}

void THSoundEffects::playSound(size_t iIndex, double dVolume)
{
    int vol = (int)(dVolume * m_fMasterVolume * m_fSoundEffectsVolume * 128.0 + 0.5);
    _playRaw(iIndex, vol);
}

void THSoundEffects::playSoundAt(size_t iIndex, int iX, int iY)
{
    playSoundAt(iIndex, 1.0, iX, iY);
}

void THSoundEffects::playSoundAt(size_t iIndex, double dVolume, int iX, int iY)
{
    double dx = (double)(iX - m_iCameraX);
    double dy = (double)(iY - m_iCameraY);
    double dist = sqrt(dx * dx + dy * dy);
    if (dist > m_fCameraRadius)
        return;
    double atten = 1.0 - (dist / m_fCameraRadius);
    int vol = (int)(dVolume * atten * m_fMasterVolume * m_fSoundEffectsVolume * 128.0 + 0.5);
    _playRaw(iIndex, vol);
}

void THSoundEffects::setSoundEffectsVolume(double dVolume)
{
    m_fSoundEffectsVolume = dVolume;
    m_iPostionlessVolume = (int)(dVolume * 128.0 + 0.5);
}

void THSoundEffects::setSoundEffectsOn(bool bOn)
{
    m_bSoundEffectsOn = bOn;
    if (!bOn)
        Mac9Audio_StopAllSFX();
}

void THSoundEffects::setCamera(int iX, int iY, int iRadius)
{
    m_iCameraX = iX;
    m_iCameraY = iY;
    m_fCameraRadius = iRadius > 0 ? (double)iRadius : 1.0;
}

int THSoundEffects::reserveChannel()
{
    for (int i = 0; i < 16; ++i) {
        if ((m_iChannelStatus & (1u << i)) == 0) {
            m_iChannelStatus |= (1u << i);
            return i;
        }
    }
    return -1;
}

void THSoundEffects::releaseChannel(int iChannel)
{
    if (iChannel >= 0 && iChannel < 16)
        m_iChannelStatus &= ~(1u << iChannel);
}

#endif // CORSIX_TH_MACOS9
