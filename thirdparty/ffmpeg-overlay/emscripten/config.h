/*
 * FFmpeg configuration for Emscripten (wasm32).
 *
 * FFmpeg's own config.h dispatches per platform and has no WebAssembly entry.
 * This header is placed ahead of the FFmpeg source root on the include path for
 * Emscripten builds only. It starts from the Linux x86-64 configuration (same
 * libc-level features through Emscripten's musl) and turns off everything that
 * is x86-specific: architecture flags, SIMD, inline assembly and wide SIMD
 * alignment. The result is FFmpeg's portable C code paths.
 */
#ifndef REXGLUE_FFMPEG_EMSCRIPTEN_CONFIG_H
#define REXGLUE_FFMPEG_EMSCRIPTEN_CONFIG_H

#if !defined(__EMSCRIPTEN__)
#error "This FFmpeg configuration is for Emscripten builds only"
#endif

#include "config_linux_x86_64.h"

#undef ARCH_X86
#undef ARCH_X86_64
#define ARCH_X86 0
#define ARCH_X86_64 0

#undef HAVE_AESNI
#undef HAVE_AMD3DNOW
#undef HAVE_AMD3DNOWEXT
#undef HAVE_AVX
#undef HAVE_AVX2
#undef HAVE_AVX512
#undef HAVE_FMA3
#undef HAVE_FMA4
#undef HAVE_MMX
#undef HAVE_MMXEXT
#undef HAVE_SSE
#undef HAVE_SSE2
#undef HAVE_SSE3
#undef HAVE_SSE4
#undef HAVE_SSE42
#undef HAVE_SSSE3
#undef HAVE_XOP
#undef HAVE_I686
#define HAVE_AESNI 0
#define HAVE_AMD3DNOW 0
#define HAVE_AMD3DNOWEXT 0
#define HAVE_AVX 0
#define HAVE_AVX2 0
#define HAVE_AVX512 0
#define HAVE_FMA3 0
#define HAVE_FMA4 0
#define HAVE_MMX 0
#define HAVE_MMXEXT 0
#define HAVE_SSE 0
#define HAVE_SSE2 0
#define HAVE_SSE3 0
#define HAVE_SSE4 0
#define HAVE_SSE42 0
#define HAVE_SSSE3 0
#define HAVE_XOP 0
#define HAVE_I686 0

#undef HAVE_AESNI_INLINE
#undef HAVE_AMD3DNOW_INLINE
#undef HAVE_AMD3DNOWEXT_INLINE
#undef HAVE_AVX_INLINE
#undef HAVE_AVX2_INLINE
#undef HAVE_AVX512_INLINE
#undef HAVE_FMA3_INLINE
#undef HAVE_FMA4_INLINE
#undef HAVE_MMX_INLINE
#undef HAVE_MMXEXT_INLINE
#undef HAVE_SSE_INLINE
#undef HAVE_SSE2_INLINE
#undef HAVE_SSE3_INLINE
#undef HAVE_SSE4_INLINE
#undef HAVE_SSE42_INLINE
#undef HAVE_SSSE3_INLINE
#undef HAVE_XOP_INLINE
#define HAVE_AESNI_INLINE 0
#define HAVE_AMD3DNOW_INLINE 0
#define HAVE_AMD3DNOWEXT_INLINE 0
#define HAVE_AVX_INLINE 0
#define HAVE_AVX2_INLINE 0
#define HAVE_AVX512_INLINE 0
#define HAVE_FMA3_INLINE 0
#define HAVE_FMA4_INLINE 0
#define HAVE_MMX_INLINE 0
#define HAVE_MMXEXT_INLINE 0
#define HAVE_SSE_INLINE 0
#define HAVE_SSE2_INLINE 0
#define HAVE_SSE3_INLINE 0
#define HAVE_SSE4_INLINE 0
#define HAVE_SSE42_INLINE 0
#define HAVE_SSSE3_INLINE 0
#define HAVE_XOP_INLINE 0

/* No inline assembly or x86 register assumptions in WebAssembly. */
#undef HAVE_INLINE_ASM
#undef HAVE_INLINE_ASM_DIRECT_SYMBOL_REFS
#undef HAVE_INLINE_ASM_LABELS
#undef HAVE_INLINE_ASM_NONLOCAL_LABELS
#undef HAVE_EBP_AVAILABLE
#undef HAVE_EBX_AVAILABLE
#undef HAVE_FAST_CLZ
#undef HAVE_FAST_CMOV
#define HAVE_INLINE_ASM 0
#define HAVE_INLINE_ASM_DIRECT_SYMBOL_REFS 0
#define HAVE_INLINE_ASM_LABELS 0
#define HAVE_INLINE_ASM_NONLOCAL_LABELS 0
#define HAVE_EBP_AVAILABLE 0
#define HAVE_EBX_AVAILABLE 0
#define HAVE_FAST_CLZ 0
#define HAVE_FAST_CMOV 0

/* Without AVX the widest SIMD alignment FFmpeg needs is 16 bytes. */
#undef HAVE_SIMD_ALIGN_32
#undef HAVE_SIMD_ALIGN_64
#define HAVE_SIMD_ALIGN_32 0
#define HAVE_SIMD_ALIGN_64 0

/* Not provided by Emscripten's libc. */
#undef HAVE_SCHED_GETAFFINITY
#define HAVE_SCHED_GETAFFINITY 0

#endif /* REXGLUE_FFMPEG_EMSCRIPTEN_CONFIG_H */
