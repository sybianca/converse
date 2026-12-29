// SPDX-License-Identifier: AGPL-3.0-only
// R25, in every test program: no memory taken or given back while the engine plays. The engine reaches memory through
// operator new and delete only, and calls no lock and no input or output: check_audio_symbols.cmake.
#include "AllocationGuard.h"

#include <cstdio>
#include <cstdlib>
#include <new>

#include <catch2/catch_test_case_info.hpp>
#include <catch2/reporters/catch_reporter_event_listener.hpp>
#include <catch2/reporters/catch_reporter_registrars.hpp>

#include "AudioThread.h"

namespace
{
thread_local int calls = 0;

void note() noexcept
{
    if (converse::tools::AudioThread::here())
        ++calls;
}

class Listener : public Catch::EventListenerBase
{
public:
    using Catch::EventListenerBase::EventListenerBase;

    void testCaseEnded (const Catch::TestCaseStats& stats) override
    {
        if (const int left = converse::tests::takeAudioAllocations(); left > 0)
        {
            std::fprintf (stderr, "R25: %d allocations on the audio thread in \"%s\"\n", left, stats.testInfo->name.c_str());
            std::exit (EXIT_FAILURE);
        }
    }
};
} // namespace

CATCH_REGISTER_LISTENER (Listener)

int converse::tests::takeAudioAllocations() noexcept
{
    const int taken = calls;
    calls = 0;
    return taken;
}

// The array and nothrow forms come through these.
void* operator new (std::size_t size)
{
    note();
    if (void* const p = std::malloc (size > 0 ? size : 1))
        return p;
    throw std::bad_alloc();
}

void operator delete (void* p) noexcept
{
    if (p != nullptr)
        note();
    std::free (p);
}

void operator delete (void* p, std::size_t) noexcept { operator delete (p); }
