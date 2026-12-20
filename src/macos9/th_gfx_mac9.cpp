/* Native Mac OS 9 16-bit RGB555 GWorld software renderer for CorsixTH v0.40. */
#include "config.h"
#ifdef CORSIX_TH_USE_MAC9_RENDERER

#include "th_gfx.h"
#include "th_endian.h"
#include "mac9_sys.h"

#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <new>

THRenderTarget* THRenderTarget::ms_pActiveTarget = NULL;

static inline uint16_t blend50_mac555(uint16_t dst, uint16_t src)
{
    return (uint16_t)(((dst & 0x7BDEu) + (src & 0x7BDEu)) >> 1);
}

static inline uint16_t blend75_mac555(uint16_t dst, uint16_t src)
{
    uint32_t dr = (dst >> 10) & 31u, dg = (dst >> 5) & 31u, db = dst & 31u;
    uint32_t sr = (src >> 10) & 31u, sg = (src >> 5) & 31u, sb = src & 31u;
    uint32_t r = (dr * 3u + sr) >> 2;
    uint32_t g = (dg * 3u + sg) >> 2;
    uint32_t b = (db * 3u + sb) >> 2;
    return (uint16_t)((r << 10) | (g << 5) | b);
}

static inline uint16_t blue_tint_mac555(uint16_t c)
{
    uint32_t r = ((c >> 10) & 31u) >> 1;
    uint32_t g = ((c >> 5) & 31u) >> 1;
    uint32_t b = ((c & 31u) + 31u) >> 1;
    return (uint16_t)((r << 10) | (g << 5) | b);
}

THRenderTarget::THRenderTarget()
    : m_pGWorld(NULL)
    , m_pPixels(NULL)
    , m_iStrideWords(0)
    , m_iWidth(0)
    , m_iHeight(0)
    , m_bBlueFilterActive(false)
    , m_pCursor(NULL)
    , m_iCursorX(0)
    , m_iCursorY(0)
    , m_fScaleFactor(1.0f)
    , m_sLastError("")
{
    m_rcClip.x = 0;
    m_rcClip.y = 0;
    m_rcClip.w = 0;
    m_rcClip.h = 0;
}

THRenderTarget::~THRenderTarget()
{
    if (ms_pActiveTarget == this)
        ms_pActiveTarget = NULL;
    if (m_pGWorld) {
        DisposeGWorld(m_pGWorld);
        m_pGWorld = NULL;
    }
    m_pPixels = NULL;
}

bool THRenderTarget::create(const THRenderTargetCreationParams* pParams)
{
    if (!pParams) {
        m_sLastError = "Null creation params";
        return false;
    }
    int w = pParams->iWidth > 0 ? pParams->iWidth : 640;
    int h = pParams->iHeight > 0 ? pParams->iHeight : 480;

    if (m_pGWorld) {
        DisposeGWorld(m_pGWorld);
        m_pGWorld = NULL;
        m_pPixels = NULL;
    }

    if (!Mac9_CreateWindow(w, h, pParams->bFullscreen)) {
        m_sLastError = "Failed to create Mac OS 9 window";
        return false;
    }

    Rect bounds;
    SetRect(&bounds, 0, 0, (short)w, (short)h);
    QDErr err = NewGWorld(&m_pGWorld, 16, &bounds, NULL, NULL, 0);
    if (err != noErr || !m_pGWorld) {
        m_sLastError = "NewGWorld(16-bit) failed";
        return false;
    }

    PixMapHandle pm = GetGWorldPixMap(m_pGWorld);
    LockPixels(pm);
    m_pPixels = (uint16_t*)GetPixBaseAddr(pm);
    m_iStrideWords = ((**pm).rowBytes & 0x3FFF) / 2;
    m_iWidth = w;
    m_iHeight = h;
    m_rcClip.x = 0;
    m_rcClip.y = 0;
    m_rcClip.w = (uint16_t)w;
    m_rcClip.h = (uint16_t)h;
    ms_pActiveTarget = this;

    fillBlack();
    return true;
}

const char* THRenderTarget::getLastError()
{
    return m_sLastError ? m_sLastError : "";
}

bool THRenderTarget::startFrame()
{
    return m_pPixels != NULL;
}

void THRenderTarget::presentNow()
{
    WindowPtr win = Mac9_Window();
    if (!win || !m_pGWorld)
        return;

    GrafPtr saved;
    GetPort(&saved);
    SetPort((GrafPtr)win);
    ForeColor(blackColor);
    BackColor(whiteColor);

    Rect wb;
    GetWindowPortBounds(win, &wb);
    Rect src;
    SetRect(&src, 0, 0, (short)m_iWidth, (short)m_iHeight);
    CopyBits(&((GrafPtr)m_pGWorld)->portBits, &((GrafPtr)win)->portBits, &src, &wb, srcCopy, NULL);

    SetPort(saved);
}

bool THRenderTarget::endFrame()
{
    if (!m_pPixels)
        return false;

    if (m_bBlueFilterActive) {
        for (int y = 0; y < m_iHeight; ++y) {
            uint16_t* row = m_pPixels + y * m_iStrideWords;
            for (int x = 0; x < m_iWidth; ++x)
                row[x] = blue_tint_mac555(row[x]);
        }
    }

    if (m_pCursor)
        m_pCursor->draw(this, m_iCursorX, m_iCursorY);

    presentNow();
    Mac9_SetCaption("ThemeHospi9");
    return true;
}

bool THRenderTarget::fillBlack()
{
    if (!m_pPixels)
        return false;
    for (int y = 0; y < m_iHeight; ++y)
        memset(m_pPixels + y * m_iStrideWords, 0, (size_t)m_iWidth * sizeof(uint16_t));
    return true;
}

void THRenderTarget::setBlueFilterActive(bool bActivate)
{
    m_bBlueFilterActive = bActivate;
}

uint32_t THRenderTarget::mapColour(uint8_t iR, uint8_t iG, uint8_t iB)
{
    return (uint32_t)th_pack_mac555(iR, iG, iB);
}

bool THRenderTarget::fillRect(uint32_t iColour, int iX, int iY, int iW, int iH)
{
    if (!m_pPixels || iW <= 0 || iH <= 0)
        return true;

    int x0 = iX < m_rcClip.x ? m_rcClip.x : iX;
    int y0 = iY < m_rcClip.y ? m_rcClip.y : iY;
    int x1 = (iX + iW) > (m_rcClip.x + m_rcClip.w) ? (m_rcClip.x + m_rcClip.w) : (iX + iW);
    int y1 = (iY + iH) > (m_rcClip.y + m_rcClip.h) ? (m_rcClip.y + m_rcClip.h) : (iY + iH);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > m_iWidth) x1 = m_iWidth;
    if (y1 > m_iHeight) y1 = m_iHeight;
    if (x0 >= x1 || y0 >= y1)
        return true;

    uint16_t c = (uint16_t)(iColour & 0x7FFFu);
    for (int y = y0; y < y1; ++y) {
        uint16_t* row = m_pPixels + y * m_iStrideWords;
        for (int x = x0; x < x1; ++x)
            row[x] = c;
    }
    return true;
}

void THRenderTarget::getClipRect(THClipRect* pRect) const
{
    if (pRect)
        *pRect = m_rcClip;
}

void THRenderTarget::setClipRect(const THClipRect* pRect)
{
    if (!pRect) {
        m_rcClip.x = 0;
        m_rcClip.y = 0;
        m_rcClip.w = (uint16_t)m_iWidth;
        m_rcClip.h = (uint16_t)m_iHeight;
        return;
    }
    int x0 = pRect->x < 0 ? 0 : pRect->x;
    int y0 = pRect->y < 0 ? 0 : pRect->y;
    int x1 = pRect->x + pRect->w;
    int y1 = pRect->y + pRect->h;
    if (x1 > m_iWidth) x1 = m_iWidth;
    if (y1 > m_iHeight) y1 = m_iHeight;
    if (x1 < x0) x1 = x0;
    if (y1 < y0) y1 = y0;
    m_rcClip.x = (int16_t)x0;
    m_rcClip.y = (int16_t)y0;
    m_rcClip.w = (uint16_t)(x1 - x0);
    m_rcClip.h = (uint16_t)(y1 - y0);
}

void THRenderTarget::startNonOverlapping() {}
void THRenderTarget::finishNonOverlapping() {}

void THRenderTarget::setCursor(THCursor* pCursor)
{
    m_pCursor = pCursor;
    Mac9_ShowCursor(pCursor == NULL);
}

void THRenderTarget::setCursorPosition(int iX, int iY)
{
    m_iCursorX = iX;
    m_iCursorY = iY;
}

bool THRenderTarget::takeScreenshot(const char* sFile)
{
    (void)sFile;
    return false;
}

bool THRenderTarget::setScaleFactor(float fScale, THScaledItems eWhatToScale)
{
    (void)eWhatToScale;
    m_fScaleFactor = fScale > 0.0f ? fScale : 1.0f;
    return true;
}

void THRenderTarget::blitIndexedFrame(const uint8_t* pIndices, const uint8_t* pRgbPalette,
                                      int iSrcW, int iSrcH,
                                      int iDstX, int iDstY, int iDstW, int iDstH)
{
    if (!m_pPixels || !pIndices || !pRgbPalette || iSrcW <= 0 || iSrcH <= 0 || iDstW <= 0 || iDstH <= 0)
        return;

    uint16_t lut[256];
    for (int i = 0; i < 256; ++i)
        lut[i] = th_pack_mac555(pRgbPalette[i * 3 + 0], pRgbPalette[i * 3 + 1], pRgbPalette[i * 3 + 2]);

    int x0 = iDstX < 0 ? 0 : iDstX;
    int y0 = iDstY < 0 ? 0 : iDstY;
    int x1 = (iDstX + iDstW) > m_iWidth ? m_iWidth : (iDstX + iDstW);
    int y1 = (iDstY + iDstH) > m_iHeight ? m_iHeight : (iDstY + iDstH);
    if (x0 >= x1 || y0 >= y1)
        return;

    /* Fast path: exact 1:1 copy (e.g. 640x480 AREA01V.SMK) */
    if (iDstW == iSrcW && iDstH == iSrcH && x0 == iDstX && y0 == iDstY && x1 == iDstX + iDstW && y1 == iDstY + iDstH) {
        for (int sy = 0; sy < iSrcH; ++sy) {
            const uint8_t* srow = pIndices + sy * iSrcW;
            uint16_t* drow = m_pPixels + (y0 + sy) * m_iStrideWords + x0;
            for (int sx = 0; sx < iSrcW; ++sx)
                drow[sx] = lut[srow[sx]];
        }
        return;
    }

    /* Fast path: exact 2x integer scale (320x200 -> 640x400) */
    if (iDstW == iSrcW * 2 && iDstH == iSrcH * 2 && x0 == iDstX && y0 == iDstY && x1 == iDstX + iDstW && y1 == iDstY + iDstH) {
        for (int sy = 0; sy < iSrcH; ++sy) {
            const uint8_t* srow = pIndices + sy * iSrcW;
            uint16_t* drow0 = m_pPixels + (y0 + sy * 2) * m_iStrideWords + x0;
            uint16_t* drow1 = drow0 + m_iStrideWords;
            for (int sx = 0; sx < iSrcW; ++sx) {
                uint16_t c = lut[srow[sx]];
                drow0[sx * 2] = c;
                drow0[sx * 2 + 1] = c;
                drow1[sx * 2] = c;
                drow1[sx * 2 + 1] = c;
            }
        }
        return;
    }

    /* General path with static X lookup (zero per-pixel divisions, off Mac stack) */
    static int sx_lut[2048];
    int span = x1 - x0;
    if (span > 2048) span = 2048;
    for (int i = 0; i < span; ++i)
        sx_lut[i] = ((x0 + i - iDstX) * iSrcW) / iDstW;

    for (int y = y0; y < y1; ++y) {
        int sy = ((y - iDstY) * iSrcH) / iDstH;
        const uint8_t* srow = pIndices + sy * iSrcW;
        uint16_t* drow = m_pPixels + y * m_iStrideWords + x0;
        for (int i = 0; i < span; ++i)
            drow[i] = lut[srow[sx_lut[i]]];
    }
}

/* ---------------- THPalette ---------------- */

THPalette::THPalette()
    : m_iNumColours(0)
    , m_iTransparentIndex(255)
{
    memset(m_aColours, 0, sizeof(m_aColours));
    memset(m_aMac555, 0, sizeof(m_aMac555));
}

bool THPalette::loadFromTHFile(const unsigned char* pData, size_t iDataLength)
{
    if (iDataLength != 256 * 3)
        return false;
    m_iNumColours = 256;
    for (int i = 0; i < 256; ++i) {
        uint8_t r = (uint8_t)((pData[i * 3 + 0] << 2) | (pData[i * 3 + 0] >> 4));
        uint8_t g = (uint8_t)((pData[i * 3 + 1] << 2) | (pData[i * 3 + 1] >> 4));
        uint8_t b = (uint8_t)((pData[i * 3 + 2] << 2) | (pData[i * 3 + 2] >> 4));
        setEntry(i, r, g, b);
    }
    return true;
}

bool THPalette::setEntry(int iEntry, uint8_t iR, uint8_t iG, uint8_t iB)
{
    if (iEntry < 0 || iEntry >= 256)
        return false;
    m_aColours[iEntry].r = iR;
    m_aColours[iEntry].g = iG;
    m_aColours[iEntry].b = iB;
    m_aColours[iEntry].unused = 0;
    m_aMac555[iEntry] = th_pack_mac555(iR, iG, iB);
    if (iEntry >= m_iNumColours)
        m_iNumColours = iEntry + 1;
    return true;
}

/* ---------------- THRawBitmap ---------------- */

THRawBitmap::THRawBitmap()
    : m_pData(NULL)
    , m_iWidth(0)
    , m_iHeight(0)
    , m_pPalette(NULL)
{
}

THRawBitmap::~THRawBitmap()
{
    delete[] m_pData;
}

void THRawBitmap::setPalette(const THPalette* pPalette)
{
    m_pPalette = pPalette;
}

bool THRawBitmap::loadFromTHFile(const unsigned char* pPixelData, size_t iPixelDataLength,
                                 int iWidth, THRenderTarget* pUnused)
{
    (void)pUnused;
    if (iWidth <= 0 || !pPixelData)
        return false;
    int iHeight = (int)(iPixelDataLength / (size_t)iWidth);
    if (iHeight <= 0)
        return false;

    delete[] m_pData;
    m_pData = new (std::nothrow) unsigned char[(size_t)iWidth * (size_t)iHeight];
    if (!m_pData)
        return false;
    memcpy(m_pData, pPixelData, (size_t)iWidth * (size_t)iHeight);
    m_iWidth = iWidth;
    m_iHeight = iHeight;
    return true;
}

void THRawBitmap::draw(THRenderTarget* pCanvas, int iX, int iY)
{
    draw(pCanvas, iX, iY, 0, 0, m_iWidth, m_iHeight);
}

void THRawBitmap::draw(THRenderTarget* pCanvas, int iX, int iY, int iSrcX, int iSrcY,
                       int iWidth, int iHeight)
{
    if (!pCanvas || !m_pData || !m_pPalette || !pCanvas->getPixels())
        return;

    const THClipRect& clip = pCanvas->getClip();
    int cx0 = clip.x;
    int cy0 = clip.y;
    int cx1 = clip.x + clip.w;
    int cy1 = clip.y + clip.h;

    if (iSrcX < 0) { iX -= iSrcX; iWidth += iSrcX; iSrcX = 0; }
    if (iSrcY < 0) { iY -= iSrcY; iHeight += iSrcY; iSrcY = 0; }
    if (iSrcX + iWidth > m_iWidth) iWidth = m_iWidth - iSrcX;
    if (iSrcY + iHeight > m_iHeight) iHeight = m_iHeight - iSrcY;

    if (iX < cx0) { int d = cx0 - iX; iSrcX += d; iWidth -= d; iX = cx0; }
    if (iY < cy0) { int d = cy0 - iY; iSrcY += d; iHeight -= d; iY = cy0; }
    if (iX + iWidth > cx1) iWidth = cx1 - iX;
    if (iY + iHeight > cy1) iHeight = cy1 - iY;
    if (iWidth <= 0 || iHeight <= 0)
        return;

    uint16_t* fb = pCanvas->getPixels();
    int stride = pCanvas->getStrideWords();
    for (int y = 0; y < iHeight; ++y) {
        const unsigned char* srow = m_pData + (iSrcY + y) * m_iWidth + iSrcX;
        uint16_t* drow = fb + (iY + y) * stride + iX;
        for (int x = 0; x < iWidth; ++x)
            drow[x] = m_pPalette->getMac555(srow[x]);
    }
}

/* ---------------- THSpriteSheet ---------------- */

THSpriteSheet::THSpriteSheet()
    : m_pSprites(NULL)
    , m_pPixelArena(NULL)
    , m_pPalette(NULL)
    , m_iSpriteCount(0)
{
}

THSpriteSheet::~THSpriteSheet()
{
    _freeSprites();
}

void THSpriteSheet::_freeSprites()
{
    delete[] m_pPixelArena;
    m_pPixelArena = NULL;
    delete[] m_pSprites;
    m_pSprites = NULL;
    m_iSpriteCount = 0;
}

void THSpriteSheet::setPalette(const THPalette* pPalette)
{
    m_pPalette = pPalette;
}

bool THSpriteSheet::loadFromTHFile(const unsigned char* pTableData, size_t iTableDataLength,
                                   const unsigned char* pChunkData, size_t iChunkDataLength,
                                   bool bComplexChunks, THRenderTarget* pUnused)
{
    (void)pUnused;
    _freeSprites();

    /* Each Theme Hospital sprite table entry is 6 bytes: uint32_t LE position, uint8_t w, uint8_t h */
    unsigned int iCount = (unsigned int)(iTableDataLength / 6);
    if (iCount == 0)
        return true;

    m_pSprites = new (std::nothrow) sprite_t[iCount];
    if (!m_pSprites)
        return false;
    m_iSpriteCount = iCount;

    /* Pass 1: compute total pixel bytes so all sprites live in ONE contiguous arena
     * (avoids 7,000+ O(N) Classic Mac OS NewPtr calls on startup!). */
    size_t total_bytes = 0;
    for (unsigned int i = 0; i < iCount; ++i) {
        const unsigned char* entry = pTableData + i * 6;
        uint32_t pos = th_read_le32(entry);
        unsigned int w = entry[4];
        unsigned int h = entry[5];
        if (w > 0 && h > 0 && pos < iChunkDataLength)
            total_bytes += (size_t)w * (size_t)h;
    }

    if (total_bytes > 0) {
        m_pPixelArena = new (std::nothrow) unsigned char[total_bytes];
        if (!m_pPixelArena) {
            _freeSprites();
            return false;
        }
    }

    /* Pass 2: decode each sprite directly into its slice of m_pPixelArena */
    size_t offset = 0;
    for (unsigned int i = 0; i < iCount; ++i) {
        const unsigned char* entry = pTableData + i * 6;
        uint32_t pos = th_read_le32(entry);
        unsigned int w = entry[4];
        unsigned int h = entry[5];

        m_pSprites[i].pData = NULL;
        m_pSprites[i].pAltPaletteMap = NULL;
        m_pSprites[i].iWidth = w;
        m_pSprites[i].iHeight = h;

        if (w == 0 || h == 0 || pos >= iChunkDataLength)
            continue;

        unsigned char* slice = m_pPixelArena + offset;
        offset += (size_t)w * (size_t)h;
        THChunkRenderer oRenderer((int)w, (int)h, slice);
        oRenderer.decodeChunks(pChunkData + pos, (int)(iChunkDataLength - pos), bComplexChunks);
        m_pSprites[i].pData = oRenderer.takeData();
    }

    return true;
}

void THSpriteSheet::setSpriteAltPaletteMap(unsigned int iSprite, const unsigned char* pMap)
{
    if (iSprite < m_iSpriteCount)
        m_pSprites[iSprite].pAltPaletteMap = pMap;
}

bool THSpriteSheet::getSpriteSize(unsigned int iSprite, unsigned int* pX, unsigned int* pY) const
{
    if (iSprite >= m_iSpriteCount)
        return false;
    if (pX) *pX = m_pSprites[iSprite].iWidth;
    if (pY) *pY = m_pSprites[iSprite].iHeight;
    return true;
}

void THSpriteSheet::getSpriteSizeUnchecked(unsigned int iSprite, unsigned int* pX, unsigned int* pY) const
{
    *pX = m_pSprites[iSprite].iWidth;
    *pY = m_pSprites[iSprite].iHeight;
}

bool THSpriteSheet::getSpriteAverageColour(unsigned int iSprite, THColour* pColour) const
{
    if (iSprite >= m_iSpriteCount || !m_pSprites[iSprite].pData || !m_pPalette || !pColour)
        return false;

    const sprite_t& sp = m_pSprites[iSprite];
    size_t n = (size_t)sp.iWidth * (size_t)sp.iHeight;
    unsigned int counts[256];
    memset(counts, 0, sizeof(counts));
    for (size_t i = 0; i < n; ++i) {
        unsigned char px = sp.pData[i];
        if (px != 0xFF)
            counts[px]++;
    }

    int best = -1;
    unsigned int best_count = 0;
    for (int i = 0; i < 255; ++i) {
        if (counts[i] > best_count) {
            best_count = counts[i];
            best = i;
        }
    }
    if (best < 0)
        return false;
    *pColour = (*m_pPalette)[(uint8_t)best];
    return true;
}

void THSpriteSheet::drawSprite(THRenderTarget* pCanvas, unsigned int iSprite, int iX, int iY, unsigned long iFlags)
{
    if (!pCanvas || !m_pPalette || iSprite >= m_iSpriteCount || !pCanvas->getPixels())
        return;
    const sprite_t& sp = m_pSprites[iSprite];
    if (!sp.pData || sp.iWidth == 0 || sp.iHeight == 0)
        return;

    const THClipRect& clip = pCanvas->getClip();
    int w = (int)sp.iWidth;
    int h = (int)sp.iHeight;
    int cx0 = clip.x;
    int cy0 = clip.y;
    int cx1 = clip.x + clip.w;
    int cy1 = clip.y + clip.h;

    int x0 = iX < cx0 ? cx0 : iX;
    int y0 = iY < cy0 ? cy0 : iY;
    int x1 = (iX + w) > cx1 ? cx1 : (iX + w);
    int y1 = (iY + h) > cy1 ? cy1 : (iY + h);
    if (x0 >= x1 || y0 >= y1)
        return;

    bool flipH = (iFlags & THDF_FlipHorizontal) != 0;
    bool flipV = (iFlags & THDF_FlipVertical) != 0;
    bool alpha50 = (iFlags & THDF_Alpha50) != 0;
    bool alpha75 = (iFlags & THDF_Alpha75) != 0;
    const unsigned char* altMap = ((iFlags & THDF_AltPalette) && sp.pAltPaletteMap) ? sp.pAltPaletteMap : NULL;

    uint16_t* fb = pCanvas->getPixels();
    int stride = pCanvas->getStrideWords();

    for (int dy = y0; dy < y1; ++dy) {
        int sy = flipV ? (h - 1 - (dy - iY)) : (dy - iY);
        const unsigned char* srow = sp.pData + sy * w;
        uint16_t* drow = fb + dy * stride;
        for (int dx = x0; dx < x1; ++dx) {
            int sx = flipH ? (w - 1 - (dx - iX)) : (dx - iX);
            unsigned char idx = srow[sx];
            if (idx == 0xFF)
                continue;
            if (altMap) {
                idx = altMap[idx];
                if (idx == 0xFF)
                    continue;
            }
            uint16_t c = m_pPalette->getMac555(idx);
            if (alpha75)
                drow[dx] = blend75_mac555(drow[dx], c);
            else if (alpha50)
                drow[dx] = blend50_mac555(drow[dx], c);
            else
                drow[dx] = c;
        }
    }
}

bool THSpriteSheet::hitTestSprite(unsigned int iSprite, int iX, int iY, unsigned long iFlags) const
{
    if (iSprite >= m_iSpriteCount)
        return false;
    const sprite_t& sp = m_pSprites[iSprite];
    if (!sp.pData || iX < 0 || iY < 0 || (unsigned int)iX >= sp.iWidth || (unsigned int)iY >= sp.iHeight)
        return false;

    int sx = (iFlags & THDF_FlipHorizontal) ? ((int)sp.iWidth - 1 - iX) : iX;
    int sy = (iFlags & THDF_FlipVertical) ? ((int)sp.iHeight - 1 - iY) : iY;
    return sp.pData[sy * sp.iWidth + sx] != 0xFF;
}

/* ---------------- THCursor ---------------- */

THCursor::THCursor()
    : m_pData(NULL)
    , m_pPalette(NULL)
    , m_iWidth(0)
    , m_iHeight(0)
    , m_iHotspotX(0)
    , m_iHotspotY(0)
{
}

THCursor::~THCursor()
{
    delete[] m_pData;
}

bool THCursor::createFromSprite(THSpriteSheet* pSheet, unsigned int iSprite,
                                int iHotspotX, int iHotspotY)
{
    if (!pSheet || iSprite >= pSheet->m_iSpriteCount || !pSheet->m_pSprites[iSprite].pData)
        return false;

    const THSpriteSheet::sprite_t& sp = pSheet->m_pSprites[iSprite];
    delete[] m_pData;
    size_t n = (size_t)sp.iWidth * (size_t)sp.iHeight;
    m_pData = new (std::nothrow) unsigned char[n];
    if (!m_pData)
        return false;
    memcpy(m_pData, sp.pData, n);
    m_pPalette = pSheet->m_pPalette;
    m_iWidth = (int)sp.iWidth;
    m_iHeight = (int)sp.iHeight;
    m_iHotspotX = iHotspotX;
    m_iHotspotY = iHotspotY;
    return true;
}

void THCursor::use(THRenderTarget* pTarget)
{
    if (pTarget)
        pTarget->setCursor(this);
}

bool THCursor::setPosition(THRenderTarget* pTarget, int iX, int iY)
{
    if (!pTarget)
        return false;
    pTarget->setCursorPosition(iX, iY);
    return true;
}

void THCursor::draw(THRenderTarget* pCanvas, int iX, int iY)
{
    if (!pCanvas || !m_pData || !m_pPalette || !pCanvas->getPixels())
        return;

    int ox = iX - m_iHotspotX;
    int oy = iY - m_iHotspotY;
    int cw = pCanvas->getWidth();
    int ch = pCanvas->getHeight();
    uint16_t* fb = pCanvas->getPixels();
    int stride = pCanvas->getStrideWords();

    for (int y = 0; y < m_iHeight; ++y) {
        int dy = oy + y;
        if (dy < 0 || dy >= ch)
            continue;
        const unsigned char* srow = m_pData + y * m_iWidth;
        uint16_t* drow = fb + dy * stride;
        for (int x = 0; x < m_iWidth; ++x) {
            int dx = ox + x;
            if (dx < 0 || dx >= cw)
                continue;
            unsigned char idx = srow[x];
            if (idx != 0xFF)
                drow[dx] = m_pPalette->getMac555(idx);
        }
    }
}

/* ---------------- THLine ---------------- */

THLine::THLine()
    : m_fWidth(1.0)
    , m_iR(0), m_iG(0), m_iB(0), m_iA(255)
{
}

THLine::~THLine() {}

void THLine::moveTo(double fX, double fY)
{
    Op op;
    op.type = THLOP_MOVE;
    op.x = fX;
    op.y = fY;
    m_vOps.push_back(op);
}

void THLine::lineTo(double fX, double fY)
{
    Op op;
    op.type = THLOP_LINE;
    op.x = fX;
    op.y = fY;
    m_vOps.push_back(op);
}

void THLine::setWidth(double lineWidth)
{
    m_fWidth = lineWidth > 1.0 ? lineWidth : 1.0;
}

void THLine::setColour(uint8_t iR, uint8_t iG, uint8_t iB, uint8_t iA)
{
    m_iR = iR;
    m_iG = iG;
    m_iB = iB;
    m_iA = iA;
}

static void draw_line_seg(THRenderTarget* pCanvas, int x0, int y0, int x1, int y1, uint16_t col, int thickness)
{
    const THClipRect& clip = pCanvas->getClip();
    int cx0 = clip.x, cy0 = clip.y, cx1 = clip.x + clip.w, cy1 = clip.y + clip.h;
    uint16_t* fb = pCanvas->getPixels();
    int stride = pCanvas->getStrideWords();

    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    int half = thickness / 2;

    for (;;) {
        for (int ty = -half; ty <= half; ++ty) {
            int py = y0 + ty;
            if (py < cy0 || py >= cy1) continue;
            for (int tx = -half; tx <= half; ++tx) {
                int px = x0 + tx;
                if (px >= cx0 && px < cx1)
                    fb[py * stride + px] = col;
            }
        }
        if (x0 == x1 && y0 == y1)
            break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

void THLine::draw(THRenderTarget* pCanvas, int iX, int iY)
{
    if (!pCanvas || !pCanvas->getPixels() || m_vOps.empty())
        return;

    uint16_t col = th_pack_mac555(m_iR, m_iG, m_iB);
    int thickness = (int)(m_fWidth + 0.5);
    if (thickness < 1) thickness = 1;

    double curX = 0.0, curY = 0.0;
    for (size_t i = 0; i < m_vOps.size(); ++i) {
        if (m_vOps[i].type == THLOP_MOVE) {
            curX = m_vOps[i].x;
            curY = m_vOps[i].y;
        } else {
            draw_line_seg(pCanvas,
                          iX + (int)(curX + 0.5), iY + (int)(curY + 0.5),
                          iX + (int)(m_vOps[i].x + 0.5), iY + (int)(m_vOps[i].y + 0.5),
                          col, thickness);
            curX = m_vOps[i].x;
            curY = m_vOps[i].y;
        }
    }
}

void THLine::persist(LuaPersistWriter* pWriter) const
{
    pWriter->writeVUInt((uint32_t)m_vOps.size());
    for (size_t i = 0; i < m_vOps.size(); ++i) {
        pWriter->writeByteStream(&m_vOps[i].type, 1);
        pWriter->writeVFloat((float)m_vOps[i].x);
        pWriter->writeVFloat((float)m_vOps[i].y);
    }
    pWriter->writeVFloat((float)m_fWidth);
    pWriter->writeByteStream(&m_iR, 1);
    pWriter->writeByteStream(&m_iG, 1);
    pWriter->writeByteStream(&m_iB, 1);
    pWriter->writeByteStream(&m_iA, 1);
}

void THLine::depersist(LuaPersistReader* pReader)
{
    m_vOps.clear();
    uint32_t n = 0;
    if (!pReader->readVUInt(n))
        return;
    for (uint32_t i = 0; i < n; ++i) {
        Op op;
        float fx = 0.0f, fy = 0.0f;
        pReader->readByteStream(&op.type, 1);
        pReader->readVFloat(fx);
        pReader->readVFloat(fy);
        op.x = fx;
        op.y = fy;
        m_vOps.push_back(op);
    }
    float fw = 1.0f;
    pReader->readVFloat(fw);
    m_fWidth = fw;
    pReader->readByteStream(&m_iR, 1);
    pReader->readByteStream(&m_iG, 1);
    pReader->readByteStream(&m_iB, 1);
    pReader->readByteStream(&m_iA, 1);
}

#endif // CORSIX_TH_USE_MAC9_RENDERER
