// SPDX-License-Identifier: AGPL-3.0-only
// Native interface copy from docs/ui/mockup.html, ordered like params::kAll.
#pragma once
namespace converse::ui::labels
{
inline constexpr const char* names[] {
    "Mode",
    "Time",
    "Sync",
    "Feedback",
    "Mix",
    "Drive",
    "Wear",
    "Wobble",
    "Low cut",
    "High cut",
    "Stereo",
    "Width",
    "Output",
    "Motion",
    "Loop or Post",
    "Rate",
    "Sync",
    "Depth",
    "Resonance",
    "Filter type",
    "Frequency",
    "Resonance",
    "Shift",
    "Depth",
    "Semitones",
    "Fine",
    "Grain",
    "Effect",
    "Dry",
    "Duck source",
    "Threshold",
    "Release",
    "Bypass"
};
inline constexpr const char* hints[] {
    "",
    "Gap between repeats. Drag the first repeat sideways for the same control.",
    "",
    "How much of each repeat returns. Above 100 % the echo can sustain itself.",
    "Balance between your sound and the echo. Click the name to keep it across presets.",
    "Tape: saturates the tape at every pass. 0 % removes it.",
    "Tape: worn head: darker, with hiss and brief level losses. 0 % removes it.",
    "Tape: irregular wow and flutter. 0 % removes it.",
    "Removes lows at every pass, so they do not pile up.",
    "Removes highs at every pass, on top of what the mode loses.",
    "Straight keeps each side. Wide drifts the sides apart. Ping-pong answers from side to side.",
    "Stereo width of the repeats. 0 % is mono. The mono sum never changes.",
    "Final level, dry sound included.",
    "One effect on the repeats, never on your dry sound.",
    "Loop: each repeat is changed again, so it piles up. Post: every repeat gets the same change.",
    "Speed of the movement. Shared by Phaser, Filter and Shift.",
    "",
    "How far the notches travel.",
    "Sharpness of the phaser notches.",
    "Low-pass, band-pass or notch.",
    "Centre of the sweep, which covers 1.5 octaves each way.",
    "Sharpness of the filter. Its peak never adds gain to the loop.",
    "Moves every frequency by the same amount, which breaks harmony.",
    "How much Rate moves the shift around its setting.",
    "Transposes the repeats.",
    "Fine detune of the transposition, in cents.",
    "Length of the grains. Short is rough, long is smoother but smears attacks.",
    "Lowers the repeats while the control signal plays. The loop keeps running.",
    "Lowers your dry sound too, for a pumping feel. 0 % leaves it untouched.",
    "What commands the ducking: this track, or the side-chain input only.",
    "Level above which the sound steps back.",
    "Time the sound takes to come back.",
    ""
};
inline constexpr const char* mode[] {
    "Clean repeats, the reference for the others. Time fades from one position to the next.",
    "Dark, round transistor echo. Time slides the pitch quickly.",
    "Magnetic tape with softened attacks. Time slides the pitch with inertia.",
    "Early digital echo, grain and edges. Time moves the pitch in steps.",
    "Repeats that dissolve into a cloud and keep their beat. Time fades to its new position."
};
inline constexpr const char* character[] {
    "Soft saturation at every pass.",
    "Clips the circuit at every pass.",
    "Saturates the tape at every pass.",
    "Clips the converter at every pass.",
    "Saturates the sound before it spreads.",
    "Loses highs and lows at every pass.",
    "Slows the clock: narrower band, hiss that follows the sound.",
    "Worn head: darker, with hiss and brief level losses.",
    "Lowers sample rate and resolution, aliasing included.",
    "Size and density of the cloud.",
    "Slow, light drift.",
    "Regular swing of the clock.",
    "Irregular wow and flutter.",
    "Unstable clock.",
    "Movement inside the cloud."
};
inline constexpr const char* descriptions[] {
    "Dotted eighths, barely touched",
    "Each pass loses body and climbs",
    "Dark, round, close",
    "Past the edge, ready to be played",
    "Already worn, still in time",
    "Falls apart while a filter closes in",
    "Grain on the edges, attacks intact",
    "Rate and pitch collapse together",
    "Repeats that lose their edges",
    "A cloud an octave higher at each return"
};
inline constexpr const char* help[] {
    "Point at a control to see what it does. Double-click resets it, Shift makes fine moves.",
    "Drag sideways for Time, up or down for Feedback. The arrow keys do the same.",
    "How much ducking lowers the sound right now."
};
}
