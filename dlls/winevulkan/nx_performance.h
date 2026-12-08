/* Copyright 2026 Wine-NX contributors. LGPL-2.1-or-later. */
#ifdef __SWITCH__
#include "../../horizon-wine/source/performance_wine.h"
/* thread_profile.c, as upstream e823a778: while a pipeline is compiled, the
 * calling thread may run on any of the application's cores instead of the one
 * it is held to, so a long compilation takes an idle core rather than wait. */
extern unsigned int wine_nx_thread_pipeline_begin(void);
extern void wine_nx_thread_pipeline_end(unsigned int token);
#define NX_VK_PERF_BEGIN(kind) struct nx_perf_token nx_perf = nx_perf_wine_begin(kind); \
    unsigned int nx_affinity = (kind) == NX_PERF_PIPELINE ? wine_nx_thread_pipeline_begin() : 0
#define NX_VK_PERF_END(kind) do { if ((kind) == NX_PERF_PIPELINE) wine_nx_thread_pipeline_end(nx_affinity); \
    if (nx_perf.tick) wine_nx_perf_end(nx_perf, kind, \
    nx_perf.tid, \
    (uintptr_t)__builtin_return_address(0), params->result); } while (0)
#else
#define NX_VK_PERF_BEGIN(kind)
#define NX_VK_PERF_END(kind)
#endif
