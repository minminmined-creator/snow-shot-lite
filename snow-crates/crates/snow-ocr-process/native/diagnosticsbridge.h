// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SNOW_DIAGNOSTICS_BRIDGE_H
#define SNOW_DIAGNOSTICS_BRIDGE_H
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif
// Prepares lightweight local diagnostics for the current process.
void snow_diag_prepare(const char* session, const char* version, const char* revision);
void snow_diag_open_emergency(const char* path);
void snow_diag_emergency(const char* record, size_t length);
void snow_diag_fatal(const char* event);
void snow_diag_qt_fatal(const char* event, const char* location, size_t length);
void snow_diag_breadcrumb(const char* record, size_t length);
void snow_diag_panic(const unsigned char* location, size_t length);
// Retires the logging session's emergency file. Fatal hooks stay installed.
void snow_diag_shutdown(void);
#ifdef __cplusplus
}
#endif
#endif
