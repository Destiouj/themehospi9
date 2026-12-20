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

int main(void)
{
    test_endian();
    test_string_list_le();
    test_lua_and_lpeg();
    test_smacker_invalid_buffer();
    printf("All ThemeHospi9 host tests passed!\n");
    return 0;
}
