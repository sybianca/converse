// SPDX-License-Identifier: AGPL-3.0-only
// While one of these lives, the code around it counts as the audio thread. The test programs then refuse any allocation
// (R25, tests/AllocationGuard.cpp). It does nothing by itself.
#pragma once

namespace converse::tools
{

class AudioThread
{
public:
    AudioThread() noexcept { ++depth; }
    ~AudioThread() { --depth; }
    AudioThread (const AudioThread&) = delete;
    AudioThread& operator= (const AudioThread&) = delete;

    static bool here() noexcept { return depth > 0; }

private:
    static inline thread_local int depth = 0;
};

} // namespace converse::tools
