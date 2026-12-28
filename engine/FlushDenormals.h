// SPDX-License-Identifier: AGPL-3.0-only
// Flushes denormal numbers to zero while in scope: decaying echoes would otherwise become very slow to compute.
#pragma once

#include <cstdint>

#if defined(__SSE2__) || defined(_M_X64)
 #include <immintrin.h>
 #define CONVERSE_FLUSH_X86 1
#elif defined(__aarch64__) && (defined(__clang__) || defined(__GNUC__))
 #define CONVERSE_FLUSH_ARM64 1
#endif

namespace converse
{

class FlushDenormals
{
public:
    FlushDenormals() noexcept
    {
#if defined(CONVERSE_FLUSH_X86)
        saved_ = _mm_getcsr();
        _mm_setcsr (saved_ | 0x8040u); // flush to zero, denormals are zero
#elif defined(CONVERSE_FLUSH_ARM64)
        asm volatile ("mrs %0, fpcr" : "=r" (saved_));
        asm volatile ("msr fpcr, %0" : : "r" (saved_ | (std::uint64_t { 1 } << 24)));
#endif
    }

    ~FlushDenormals()
    {
#if defined(CONVERSE_FLUSH_X86)
        _mm_setcsr (saved_);
#elif defined(CONVERSE_FLUSH_ARM64)
        asm volatile ("msr fpcr, %0" : : "r" (saved_));
#endif
    }

    FlushDenormals (const FlushDenormals&) = delete;
    FlushDenormals& operator= (const FlushDenormals&) = delete;

private:
#if defined(CONVERSE_FLUSH_X86)
    unsigned int saved_ = 0;
#elif defined(CONVERSE_FLUSH_ARM64)
    std::uint64_t saved_ = 0;
#endif
};

} // namespace converse
