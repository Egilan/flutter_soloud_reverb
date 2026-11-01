// Stub libpd API used when no libpd prebuilt exists for the build target
// (see hook/build.dart: libpd/prebuild/<target>/). hook/build.dart puts this
// directory on the include path only in that case, so the real z_libpd.h wins
// everywhere else.
//
// Every call fails (or does nothing): pd_bridge_init() reports an error to
// Dart, patches never open, and a LibPD audio source renders silence.
// Header-only on purpose: the plugin's source collector picks up .cpp files
// under src/synth/, and nothing here must be compiled on supported targets.
#pragma once

typedef void (*t_libpd_floathook)(const char *recv, float x);
typedef void (*t_libpd_banghook)(const char *recv);

#define FLUTTER_SOLOUD_LIBPD_STUB 1

static inline int libpd_init(void) { return -1; }
static inline int libpd_init_audio(int, int, int) { return -1; }
static inline int libpd_blocksize(void) { return 64; }
static inline int libpd_process_float(int, const float *, float *) { return -1; }
static inline void *libpd_openfile(const char *, const char *) { return nullptr; }
static inline void libpd_closefile(void *) {}
static inline int libpd_getdollarzero(void *) { return -1; }
static inline int libpd_bang(const char *) { return -1; }
static inline int libpd_float(const char *, float) { return -1; }
static inline int libpd_symbol(const char *, const char *) { return -1; }
static inline int libpd_start_message(int) { return -1; }
static inline void libpd_add_float(float) {}
static inline void libpd_add_symbol(const char *) {}
static inline int libpd_finish_list(const char *) { return -1; }
static inline int libpd_finish_message(const char *, const char *) { return -1; }
static inline void libpd_set_floathook(const t_libpd_floathook) {}
static inline void libpd_set_banghook(const t_libpd_banghook) {}
