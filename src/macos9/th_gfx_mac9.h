#ifndef CORSIX_TH_TH_GFX_MAC9_H_
#define CORSIX_TH_TH_GFX_MAC9_H_

#include "config.h"
#ifdef CORSIX_TH_USE_MAC9_RENDERER
#ifdef CORSIX_TH_HAS_RENDERING_ENGINE
#error More than one rendering engine enabled in config file
#endif
#define CORSIX_TH_HAS_RENDERING_ENGINE

#include <Multiverse.h>
#include <stddef.h>
#include <stdint.h>
#include <vector>
#include "persist_lua.h"

class THCursor;
struct THRenderTargetCreationParams;

struct THClipRect
{
    typedef int16_t xy_t;
    typedef uint16_t wh_t;
    xy_t x;
    xy_t y;
    wh_t w;
    wh_t h;
};

struct THColour
{
    uint8_t r;
    uint8_t g;
    uint8_t b;
    uint8_t unused;
};

static inline uint16_t th_pack_mac555(uint8_t r, uint8_t g, uint8_t b)
{
    return (uint16_t)((((uint16_t)(r >> 3)) << 10)
                    | (((uint16_t)(g >> 3)) << 5)
                    |  ((uint16_t)(b >> 3)));
}

class THRenderTarget
{
public:
    THRenderTarget();
    ~THRenderTarget();

    bool create(const THRenderTargetCreationParams* pParams);
    const char* getLastError();

    bool startFrame();
    bool endFrame();
    bool fillBlack();
    void setBlueFilterActive(bool bActivate);

    uint32_t mapColour(uint8_t iR, uint8_t iG, uint8_t iB);
    bool fillRect(uint32_t iColour, int iX, int iY, int iW, int iH);

    void getClipRect(THClipRect* pRect) const;
    int getWidth() const { return m_iWidth; }
    int getHeight() const { return m_iHeight; }
    void setClipRect(const THClipRect* pRect);

    void startNonOverlapping();
    void finishNonOverlapping();

    void setCursor(THCursor* pCursor);
    void setCursorPosition(int iX, int iY);

    bool takeScreenshot(const char* sFile);
    bool setScaleFactor(float fScale, THScaledItems eWhatToScale);

    /* Internal Mac OS 9 framebuffer access (for sprites, bitmaps, lines, movies) */
    uint16_t* getPixels() const { return m_pPixels; }
    int getStrideWords() const { return m_iStrideWords; }
    const THClipRect& getClip() const { return m_rcClip; }
    bool isBlueFilterActive() const { return m_bBlueFilterActive; }

    /* Direct blitter for libsmacker 8-bit palettized movie frames */
    void blitIndexedFrame(const uint8_t* pIndices, const uint8_t* pRgbPalette,
                          int iSrcW, int iSrcH,
                          int iDstX, int iDstY, int iDstW, int iDstH);
    void presentNow();

    static THRenderTarget* getActiveTarget() { return ms_pActiveTarget; }

protected:
    static THRenderTarget* ms_pActiveTarget;

    GWorldPtr m_pGWorld;
    uint16_t* m_pPixels;
    int m_iStrideWords;
    int m_iWidth;
    int m_iHeight;
    THClipRect m_rcClip;
    bool m_bBlueFilterActive;
    THCursor* m_pCursor;
    int m_iCursorX;
    int m_iCursorY;
    float m_fScaleFactor;
    const char* m_sLastError;
};

class THPalette
{
public:
    THPalette();
    typedef THColour colour_t;

    bool loadFromTHFile(const unsigned char* pData, size_t iDataLength);
    bool setEntry(int iEntry, uint8_t iR, uint8_t iG, uint8_t iB);

    colour_t operator[](uint8_t iIndex) const { return m_aColours[iIndex]; }
    uint16_t getMac555(uint8_t iIndex) const { return m_aMac555[iIndex]; }

protected:
    friend class THSpriteSheet;
    friend class THRawBitmap;

    colour_t m_aColours[256];
    uint16_t m_aMac555[256];
    int m_iNumColours;
    int m_iTransparentIndex;
};

class THRawBitmap
{
public:
    THRawBitmap();
    ~THRawBitmap();

    void setPalette(const THPalette* pPalette);

    bool loadFromTHFile(const unsigned char* pPixelData, size_t iPixelDataLength,
                        int iWidth, THRenderTarget* pUnused);

    void draw(THRenderTarget* pCanvas, int iX, int iY);
    void draw(THRenderTarget* pCanvas, int iX, int iY, int iSrcX, int iSrcY,
              int iWidth, int iHeight);

protected:
    unsigned char* m_pData;
    int m_iWidth;
    int m_iHeight;
    const THPalette* m_pPalette;
};

class THSpriteSheet
{
public:
    THSpriteSheet();
    ~THSpriteSheet();

    void setPalette(const THPalette* pPalette);

    bool loadFromTHFile(const unsigned char* pTableData, size_t iTableDataLength,
                        const unsigned char* pChunkData, size_t iChunkDataLength,
                        bool bComplexChunks, THRenderTarget* pUnused);

    void setSpriteAltPaletteMap(unsigned int iSprite, const unsigned char* pMap);

    unsigned int getSpriteCount() const { return m_iSpriteCount; }
    bool getSpriteSize(unsigned int iSprite, unsigned int* pX, unsigned int* pY) const;
    void getSpriteSizeUnchecked(unsigned int iSprite, unsigned int* pX, unsigned int* pY) const;
    bool getSpriteAverageColour(unsigned int iSprite, THColour* pColour) const;

    void drawSprite(THRenderTarget* pCanvas, unsigned int iSprite, int iX, int iY, unsigned long iFlags);
    bool hitTestSprite(unsigned int iSprite, int iX, int iY, unsigned long iFlags) const;

protected:
    friend class THCursor;

    struct sprite_t
    {
        unsigned char* pData;
        const unsigned char* pAltPaletteMap;
        unsigned int iWidth;
        unsigned int iHeight;
    };

    sprite_t* m_pSprites;
    unsigned char* m_pPixelArena;
    const THPalette* m_pPalette;
    unsigned int m_iSpriteCount;

    void _freeSprites();
};

class THCursor
{
public:
    THCursor();
    ~THCursor();

    bool createFromSprite(THSpriteSheet* pSheet, unsigned int iSprite,
                          int iHotspotX = 0, int iHotspotY = 0);

    void use(THRenderTarget* pTarget);
    static bool setPosition(THRenderTarget* pTarget, int iX, int iY);
    void draw(THRenderTarget* pCanvas, int iX, int iY);

protected:
    unsigned char* m_pData;
    const THPalette* m_pPalette;
    int m_iWidth;
    int m_iHeight;
    int m_iHotspotX;
    int m_iHotspotY;
};

class THLine
{
public:
    THLine();
    ~THLine();

    void moveTo(double fX, double fY);
    void lineTo(double fX, double fY);
    void setWidth(double lineWidth);
    void draw(THRenderTarget* pCanvas, int iX, int iY);
    void setColour(uint8_t iR, uint8_t iG, uint8_t iB, uint8_t iA = 255);

    void persist(LuaPersistWriter* pWriter) const;
    void depersist(LuaPersistReader* pReader);

protected:
    enum THLineOpType {
        THLOP_MOVE = 0,
        THLOP_LINE = 1
    };

    struct Op {
        uint8_t type;
        double x;
        double y;
    };

    std::vector<Op> m_vOps;
    double m_fWidth;
    uint8_t m_iR, m_iG, m_iB, m_iA;
};

#endif // CORSIX_TH_USE_MAC9_RENDERER
#endif // CORSIX_TH_TH_GFX_MAC9_H_
