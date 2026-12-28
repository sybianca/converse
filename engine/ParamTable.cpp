// SPDX-License-Identifier: AGPL-3.0-only
// Structure adapted from Confine, engine/ParamTable.cpp (commit 1b2580a), AGPL-3.0-only.
// Message-thread code; the noexcept functions never allocate.
#include "ParamTable.h"

#include <algorithm>
#include <cmath>
#include <locale>
#include <sstream>

namespace converse::params
{
namespace
{
constexpr std::string_view kMinusSign = "\xE2\x88\x92"; // U+2212, as in the mock-up
constexpr double kMsPerSecond = 1000.0;
constexpr double kHzPerKilohertz = 1000.0;
constexpr double kToggleOnFrom = 0.5;

struct LawPoint
{
    double travel;
    double value;
};

// docs/SPEC.md, "Lois": half the travel reaches 80 %, the next 40 % covers 80 to 102 %.
constexpr std::array<LawPoint, 4> kFeedbackLaw { { { 0.0, 0.0 }, { 0.5, 80.0 }, { 0.9, 102.0 }, { 1.0, 110.0 } } };

double interpolateFeedback (double x, double LawPoint::*from, double LawPoint::*to) noexcept
{
    std::size_t k = 1;
    while (k + 1 < kFeedbackLaw.size() && x > kFeedbackLaw[k].*from)
        ++k;
    const LawPoint& a = kFeedbackLaw[k - 1];
    const LawPoint& b = kFeedbackLaw[k];
    return a.*to + (b.*to - a.*to) * (x - a.*from) / (b.*from - a.*from);
}

bool isDiscrete (const Info& p) noexcept { return p.kind != Kind::Float; }

// Built from integers so that neither the host's locale nor the C library can change the text.
std::string fixed (double v, int decimals)
{
    long long scale = 1;
    for (int i = 0; i < decimals; ++i)
        scale *= 10;

    const long long q = std::llround (v * static_cast<double> (scale));
    const long long magnitude = q < 0 ? -q : q;

    std::string out;
    if (q < 0) // a value that rounds to zero has no sign: never "-0.0"
        out += kMinusSign;
    out += std::to_string (magnitude / scale);
    if (decimals > 0)
    {
        const std::string fraction = std::to_string (magnitude % scale);
        out += '.';
        out.append (static_cast<std::size_t> (decimals) - fraction.size(), '0');
        out += fraction;
    }
    return out;
}

std::string withPlus (double v, int decimals)
{
    const std::string number = fixed (v, decimals);
    const bool isZero = number.find_first_of ("123456789") == std::string::npos;
    return (v > 0.0 && ! isZero ? "+" : "") + number;
}

std::string frequencyText (double v)
{
    return std::llround (v) < std::llround (kHzPerKilohertz) ? fixed (v, 0) + " Hz"
                                                             : fixed (v / kHzPerKilohertz, 1) + " kHz";
}

// ASCII only: <cctype> depends on the locale, and UTF-8 bytes must pass through untouched.
bool isSpace (char c) noexcept { return c == ' ' || (c >= '\t' && c <= '\r'); }
bool isDigitChar (char c) noexcept { return c >= '0' && c <= '9'; }

std::string lower (std::string_view s)
{
    std::string out (s);
    for (char& c : out)
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char> (c - 'A' + 'a');
    return out;
}

std::string trim (std::string_view s)
{
    while (! s.empty() && isSpace (s.front()))
        s.remove_prefix (1);
    while (! s.empty() && isSpace (s.back()))
        s.remove_suffix (1);
    return std::string (s);
}

// Splits "1,5 kHz" into 1.5 and "khz".
bool splitNumber (const std::string& text, double& number, std::string& unit)
{
    std::string t = text;
    for (std::size_t at = t.find (kMinusSign); at != std::string::npos; at = t.find (kMinusSign))
        t.replace (at, kMinusSign.size(), "-");
    std::replace (t.begin(), t.end(), ',', '.');

    // The number is cut out by hand and read in the classic locale: the host may have set one with a
    // decimal comma, and stream extraction on its own swallows the first letters of "dB".
    std::size_t end = 0;
    const auto isDigit = [&t] (std::size_t i) { return i < t.size() && isDigitChar (t[i]); };
    const auto skipSign = [&t, &end] { if (end < t.size() && (t[end] == '+' || t[end] == '-')) ++end; };
    const auto skipDigits = [&] { while (isDigit (end)) ++end; };
    skipSign();
    skipDigits();
    if (end < t.size() && t[end] == '.')
    {
        ++end;
        skipDigits();
    }
    if (end < t.size() && t[end] == 'e')
    {
        const std::size_t mantissa = end++;
        skipSign();
        if (isDigit (end))
            skipDigits();
        else
            end = mantissa;
    }

    std::istringstream stream (t.substr (0, end));
    stream.imbue (std::locale::classic());
    if (! (stream >> number) || ! std::isfinite (number))
        return false;
    unit = trim (std::string_view (t).substr (end));
    return true;
}
} // namespace

const Info* find (std::string_view id) noexcept
{
    for (const auto& p : kAll)
        if (p.id == id)
            return &p;
    return nullptr;
}

std::optional<Id> idOf (std::string_view id) noexcept
{
    for (std::size_t i = 0; i < kAll.size(); ++i)
        if (kAll[i].id == id)
            return static_cast<Id> (i);
    return std::nullopt;
}

double sanitise (const Info& p, double v) noexcept
{
    if (! std::isfinite (v))
        return p.def;
    v = std::clamp (v, p.min, p.max);
    if (p.kind == Kind::Toggle)
        return v >= kToggleOnFrom ? p.max : p.min;
    return isDiscrete (p) ? std::round (v) : v;
}

double toNormalized (const Info& p, double v) noexcept
{
    v = sanitise (p, v);
    switch (p.curve)
    {
        case Curve::Linear: return (v - p.min) / (p.max - p.min);
        case Curve::Log:    return std::log (v / p.min) / std::log (p.max / p.min);
        case Curve::SignedCubic:
            return 0.5 + 0.5 * std::copysign (std::cbrt (std::abs (v) / p.max), v);
        case Curve::FeedbackSegments:
            return interpolateFeedback (v, &LawPoint::value, &LawPoint::travel);
    }
    return 0.0;
}

double fromNormalized (const Info& p, double n) noexcept
{
    if (! std::isfinite (n))
        return p.def;
    // The ends are returned as stored: pow and the segments must not leave them one ulp away.
    if (n <= 0.0)
        return p.min;
    if (n >= 1.0)
        return p.max;

    double v = p.min;
    switch (p.curve)
    {
        case Curve::Linear: v = p.min + (p.max - p.min) * n; break;
        case Curve::Log:    v = p.min * std::pow (p.max / p.min, n); break;
        case Curve::SignedCubic:
        {
            const double x = 2.0 * n - 1.0;
            v = p.max * x * x * x; // symmetric range; the cube keeps the sign
            break;
        }
        case Curve::FeedbackSegments:
            v = interpolateFeedback (n, &LawPoint::travel, &LawPoint::value);
            break;
    }
    return sanitise (p, v);
}

std::string toText (const Info& p, double value)
{
    const double v = sanitise (p, value);
    // Where the format depends on the size, the branch is chosen on the rounded value,
    // so that 999.7 ms reads "1.00 s" and typing a text back gives the same text.
    switch (p.format)
    {
        case Format::Milliseconds:
            if (std::llround (v * 10.0) < 1000)
                return fixed (v, 1) + " ms";
            if (std::llround (v) < std::llround (kMsPerSecond))
                return fixed (v, 0) + " ms";
            return fixed (v / kMsPerSecond, 2) + " s";
        case Format::Percent:   return fixed (v, 0) + " %";
        case Format::Feedback:  return fixed (v, std::llround (v * 10.0) > 800 ? 1 : 0) + " %";
        case Format::Hertz:     return fixed (v, 2) + " Hz";
        case Format::LowCut:    return v < kLowCutOffBelowHz ? "Off" : frequencyText (v);
        case Format::HighCut:   return v > kHighCutOffAboveHz ? "Off" : frequencyText (v);
        case Format::Frequency: return frequencyText (v);
        case Format::SignedHertz:
        {
            const long long tenths = std::llround (v * 10.0);
            const bool fine = tenths != 0 && tenths > -100 && tenths < 100;
            return withPlus (v, fine ? 1 : 0) + " Hz";
        }
        case Format::Decibels:  return withPlus (v, 1) + " dB";
        case Format::Semitones: return withPlus (v, 0) + " st";
        case Format::Cents:     return withPlus (v, 0) + " ct";
        case Format::Choice:    return std::string (p.choices[static_cast<std::size_t> (v)]);
        case Format::Toggle:    return v >= kToggleOnFrom ? "Yes" : "No";
    }
    return {};
}

std::optional<double> fromText (const Info& p, std::string_view input)
{
    const std::string text = lower (trim (input));
    if (text.empty())
        return std::nullopt;

    const bool isOff = text == "off";

    switch (p.format)
    {
        case Format::Choice:
            for (std::size_t i = 0; i < p.choices.size(); ++i)
                if (lower (p.choices[i]) == text)
                    return static_cast<double> (i);
            return std::nullopt;

        case Format::Toggle:
            if (text == "yes" || text == "on" || text == "1" || text == "true")
                return 1.0;
            if (text == "no" || isOff || text == "0" || text == "false")
                return 0.0;
            return std::nullopt;

        default:
            break;
    }

    if (p.format == Format::LowCut && isOff)
        return p.min;
    if (p.format == Format::HighCut && isOff)
        return p.max;

    double n = 0.0;
    std::string unit;
    if (! splitNumber (text, n, unit))
        return std::nullopt;

    const auto accept = [&] (double v) -> std::optional<double> { return sanitise (p, std::clamp (v, p.min, p.max)); };
    const auto plain = [&] (std::string_view expected) -> std::optional<double>
    {
        if (unit.empty() || unit == expected)
            return accept (n);
        return std::nullopt;
    };

    switch (p.format)
    {
        case Format::Milliseconds:
            if (unit == "s") return accept (n * kMsPerSecond);
            return plain ("ms");
        case Format::Hertz:
        case Format::LowCut:
        case Format::HighCut:
        case Format::Frequency:
        case Format::SignedHertz:
            if (unit == "khz" || unit == "k") return accept (n * kHzPerKilohertz);
            return plain ("hz");
        case Format::Percent:
        case Format::Feedback:
            return plain ("%");
        case Format::Cents:
            if (unit == "cent" || unit == "cents") return accept (n);
            return plain ("ct");
        case Format::Semitones: return plain ("st");
        case Format::Decibels:  return plain ("db");
        case Format::Choice:
        case Format::Toggle:
            break;
    }
    return std::nullopt;
}

} // namespace converse::params
