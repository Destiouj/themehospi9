#ifndef CORSIX_TH_CONFIG_H_
#define CORSIX_TH_CONFIG_H_

#ifdef CORSIX_TH_MACOS9
#define CORSIX_TH_USE_MAC9_RENDERER 1
#define CORSIX_TH_USE_LIBSMACKER 1
#endif

#if defined(__amd64__) || defined(__IA64__) || defined(__x86_64__) || \
    defined(__x86_64) || defined(_M_IA64) || defined(_IA64) || \
    defined(_M_X64) || defined(_WIN64) || defined(__ia64__) || \
    defined(__amd64) || defined(_LP64) || defined(__ia64)
#define CORSIX_TH_64BIT
#endif

#ifdef _MSC_VER
#define CORSIX_TH_USE_PACK_PRAGMAS 1
#define CORSIX_TH_PACKED_FLAGS
#else
#define CORSIX_TH_USE_PACK_PRAGMAS 0
#define CORSIX_TH_PACKED_FLAGS __attribute__((__packed__))
#endif

#ifndef __STDC_CONSTANT_MACROS
#define __STDC_CONSTANT_MACROS
#endif
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _MSC_VER
#include <strings.h>
#endif
#define CORSIX_TH_HAS_STDINT_H 1
#include <stdint.h>

#ifdef CORSIX_TH_MACOS9
typedef uint8_t  Uint8;
typedef uint16_t Uint16;
typedef uint32_t Uint32;
typedef int8_t   Sint8;
typedef int16_t  Sint16;
typedef int32_t  Sint32;
#endif

#endif // CORSIX_TH_CONFIG_H_
