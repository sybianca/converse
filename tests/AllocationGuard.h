// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

namespace converse::tests
{
// Calls to operator new and delete on what counts as the audio thread, since the last call. Any left over at the end of
// a test makes its program fail.
int takeAudioAllocations() noexcept;
} // namespace converse::tests
