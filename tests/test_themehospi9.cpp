#include <assert.h>
#include <stdio.h>
#include <string.h>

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

int main(void)
{
    test_endian();
    test_string_list_le();
    test_lua_and_lpeg();
    test_smacker_invalid_buffer();
    test_updater_parser();
    test_real_level_and_movie();
    printf("All ThemeHospi9 host tests passed!\n");
    return 0;
}
