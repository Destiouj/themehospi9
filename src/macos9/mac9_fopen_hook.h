#ifndef THEMEHOSPI9_MAC9_FOPEN_HOOK_H
#define THEMEHOSPI9_MAC9_FOPEN_HOOK_H

#ifdef CORSIX_TH_MACOS9
#include <stdio.h>
#ifdef __cplusplus
extern "C" {
#endif
FILE *Mac9_FOpen(const char *filename, const char *mode);
FILE *Mac9_FReopen(const char *filename, const char *mode, FILE *stream);
#ifdef __cplusplus
}
#endif
#define fopen(path, mode) Mac9_FOpen((path), (mode))
#define freopen(path, mode, stream) Mac9_FReopen((path), (mode), (stream))
#endif

#endif
