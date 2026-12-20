#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <vector>

#include "th_endian.h"
#include "th.h"
#include "rnc.h"

extern "C" {
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
#include "smacker.h"
#include "sea_archive.h"
#include "updater.h"
int luaopen_lpeg(lua_State *L);
}

static void test_endian(void)
{
    const uint8_t b2[2] = {0x34, 0x12};
    const uint8_t b4[4] = {0x78, 0x56, 0x34, 0x12};
    assert(th_read_le16(b2) == 0x1234u);
    assert(th_read_le32(b4) == 0x12345678u);
}

static void test_string_list_le(void)
{
    /* 1 section, 2 strings: "Hi", "TH9" */
    const uint8_t data[] = {
        0x01, 0x00, /* section count = 1 (LE) */
        0x02, 0x00, /* section 0 size = 2 (LE) */
        'H', 'i', 0x00,
        'T', 'H', '9', 0x00
    };
    THStringList list;
    assert(list.loadFromTHFile(data, sizeof(data)));
    assert(list.getSectionCount() == 1);
    assert(list.getSectionSize(0) == 2);
    assert(strcmp(list.getString(0, 0), "Hi") == 0);
    assert(strcmp(list.getString(0, 1), "TH9") == 0);
}

static void test_lua_and_lpeg(void)
{
    lua_State *L = luaL_newstate();
    assert(L != NULL);
    luaL_openlibs(L);
    lua_pushcfunction(L, luaopen_lpeg);
    lua_call(L, 0, 1);
    assert(lua_istable(L, -1));
    lua_pop(L, 1);
    assert(luaL_dostring(L, "assert(1 + 2 == 3)") == 0);
    lua_close(L);
}

static void test_smacker_invalid_buffer(void)
{
    const unsigned char junk[16] = {0};
    smk s = smk_open_memory(junk, sizeof(junk));
    assert(s == NULL);
}

static void test_updater_parser(void)
{
    assert(updater_compare_ver("0.1.16", "0.1.15") > 0);
    assert(updater_compare_ver("0.1.15", "0.1.15") == 0);
    assert(updater_compare_ver("0.1.14", "0.1.15") < 0);

    UpRelease rel;
    assert(updater_parse_redirect_tag("https://github.com/Destiouj/themehospi9/releases/tag/v0.1.16", &rel));
    assert(rel.ok);
    assert(strcmp(rel.version, "0.1.16") == 0);
    assert(strstr(rel.url, "ThemeHospi9-0.1.16.app.bin") != NULL);

    const char *json =
        "{\"tag_name\":\"v0.1.16\",\"body\":\"Fix\",\"assets\":[{\"name\":\"ThemeHospi9-0.1.16.app.bin\","
        "\"size\":123456,\"browser_download_url\":\"https://github.com/Destiouj/themehospi9/releases/download/v0.1.16/ThemeHospi9-0.1.16.app.bin\"}]}";
    assert(updater_parse_github_release(json, strlen(json), &rel));
    assert(rel.ok && strcmp(rel.version, "0.1.16") == 0 && rel.size == 123456);
}

static void test_real_level_and_movie(void)
{
    /* Verify AREA01V.SMK (Level 1 advance movie) decodes all 50 frames cleanly via libsmacker */
    FILE *probe = fopen("HOSP/ANIMS/AREA01V.SMK", "rb");
    if (probe) {
        fclose(probe);
        smk s = smk_open_file("HOSP/ANIMS/AREA01V.SMK", SMK_MODE_DISK);
        assert(s != NULL);
        unsigned long cur = 0, total = 0, w = 0, h = 0;
        double usf = 0.0;
        unsigned char ys = 0;
        smk_info_all(s, &cur, &total, &usf);
        smk_info_video(s, &w, &h, &ys);
        assert(w == 640 && h == 480 && total == 50);
        smk_enable_all(s, SMK_VIDEO_TRACK);
        assert(smk_first(s) != SMK_ERROR);
        unsigned long count = 1;
        while (smk_next(s) == SMK_MORE) {
            count++;
            assert(count <= total + 2);
        }
        smk_close(s);
    }
}

static bool read_file_bytes(const char *path, std::vector<unsigned char> &out)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return false;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0) {
        fclose(f);
        return false;
    }
    out.resize((size_t)sz);
    size_t nr = fread(&out[0], 1, (size_t)sz, f);
    fclose(f);
    if (nr != (size_t)sz)
        return false;
    if (out.size() >= 4 && memcmp(&out[0], "RNC\x01", 4) == 0) {
        lua_State *L = luaL_newstate();
        assert(L != NULL);
        lua_pushcfunction(L, luaopen_rnc);
        lua_call(L, 0, 1);
        lua_getfield(L, -1, "decompress");
        lua_pushlstring(L, (const char *)&out[0], out.size());
        lua_call(L, 1, 2);
        assert(lua_isstring(L, -2));
        size_t dec_len = 0;
        const char *dec_ptr = lua_tolstring(L, -2, &dec_len);
        out.assign((const unsigned char *)dec_ptr, (const unsigned char *)dec_ptr + dec_len);
        lua_close(L);
    }
    return true;
}

static void test_real_anim_frames_and_sounds(void)
{
    /* Verify th_frame_t byte offsets (list_index@0, sound@6, flags@7, next@8)
     * against real Theme Hospital animation files so every animation cycle terminates! */
    std::vector<unsigned char> starts, frames;
    if (read_file_bytes("HOSP/DATA/VSTART-1.ANI", starts) &&
        read_file_bytes("HOSP/DATA/VFRA-1.ANI", frames)) {
        size_t n_anims = starts.size() / 4;
        size_t n_frames = frames.size() / 10;
        assert(n_anims > 100 && n_frames > 1000);

        std::vector<uint16_t> next_frame(n_frames);
        for (size_t i = 0; i < n_frames; ++i) {
            const unsigned char *p = &frames[i * 10];
            uint16_t nxt = th_read_le16(p + 8);
            next_frame[i] = (nxt < n_frames) ? nxt : 0;
        }

        size_t checked = 0;
        for (size_t a = 0; a < n_anims; ++a) {
            uint16_t first = th_read_le16(&starts[a * 4]);
            if (first == 0 || first >= n_frames)
                continue;
            uint16_t cur = first;
            size_t steps = 0;
            do {
                cur = next_frame[cur];
                steps++;
                assert(steps <= 512);
            } while (cur != first && cur != 0);
            assert(cur == first);
            checked++;
        }
        assert(checked > 500);
    }

    /* Verify SOUND-0.DAT table offsets & DICEYFIN.WAV entry */
    std::vector<unsigned char> snd;
    if (read_file_bytes("HOSP/SOUND/DATA/SOUND-0.DAT", snd)) {
        assert(snd.size() > 256);
        uint32_t hdr_pos = th_read_le32(&snd[snd.size() - 4]);
        assert(hdr_pos + 230 <= snd.size());
        uint32_t tbl_pos = th_read_le32(&snd[hdr_pos + 50]);
        uint32_t tbl_len = th_read_le32(&snd[hdr_pos + 58]);
        assert(tbl_pos + tbl_len <= snd.size());
        size_t count = tbl_len / 32;
        assert(count > 50);
        bool found_dicey = false;
        for (size_t i = 0; i < count; ++i) {
            const unsigned char *e = &snd[tbl_pos + i * 32];
            if (strncasecmp((const char *)e, "DICEYFIN.WAV", 18) == 0) {
                uint32_t pos = th_read_le32(e + 18);
                uint32_t len = th_read_le32(e + 26);
                assert(pos + len <= snd.size() && len > 44);
                assert(memcmp(&snd[pos], "RIFF", 4) == 0);
                found_dicey = true;
                break;
            }
        }
        assert(found_dicey);
    }
}

int main(void)
{
    test_endian();
    test_string_list_le();
    test_lua_and_lpeg();
    test_smacker_invalid_buffer();
    test_updater_parser();
    test_real_level_and_movie();
    test_real_anim_frames_and_sounds();
    printf("All ThemeHospi9 host tests passed!\n");
    return 0;
}
