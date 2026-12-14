#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>

namespace sim {

inline constexpr std::uint32_t CALENDAR_HOURS_PER_DAY{24u};
inline constexpr std::uint32_t CALENDAR_DAYS_PER_YEAR{365u};
inline constexpr std::uint32_t CALENDAR_HOURS_PER_YEAR{CALENDAR_HOURS_PER_DAY *
                                                      CALENDAR_DAYS_PER_YEAR};

inline constexpr std::array<std::uint8_t, 12> CALENDAR_MONTH_DAYS{{
    31u, 28u, 31u, 30u, 31u, 30u, 31u, 31u, 30u, 31u, 30u, 31u
}};

inline constexpr std::array<std::string_view, 12> CALENDAR_MONTH_NAMES{{
    "January", "February", "March", "April", "May", "June",
    "July", "August", "September", "October", "November", "December"
}};

inline constexpr std::array<std::string_view, 12> CALENDAR_MONTH_SHORT_NAMES{{
    "Jan", "Feb", "Mar", "Apr", "May", "Jun",
    "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
}};

/// Deterministic world calendar date starting at January 1, Year 1 (World Day 1, 00:00).
struct CalendarDate {
    std::int32_t year{1};
    std::uint8_t month{1u};
    std::uint8_t day{1u};
    std::uint8_t hour{0u};
    std::uint8_t minute{0u};
    std::uint16_t day_of_year{1u};
    std::uint64_t world_day{1u};
};

/// Converts elapsed simulation hours into a 365-day CalendarDate starting at Jan 1, Year 1.
[[nodiscard]] constexpr CalendarDate calendar_date_from_hours(double total_hours) noexcept {
    if (total_hours < 0.0) {
        total_hours = 0.0;
    }

    const std::uint64_t total_minutes{static_cast<std::uint64_t>(total_hours * 60.0 + 1e-6)};
    const std::uint64_t total_days{total_minutes / (static_cast<std::uint64_t>(CALENDAR_HOURS_PER_DAY) * 60u)};
    const std::uint64_t minute_of_day{total_minutes % (static_cast<std::uint64_t>(CALENDAR_HOURS_PER_DAY) * 60u)};

    const std::uint64_t year_offset{total_days / CALENDAR_DAYS_PER_YEAR};
    const std::uint16_t doy_zero{static_cast<std::uint16_t>(total_days % CALENDAR_DAYS_PER_YEAR)};

    std::uint16_t remaining{doy_zero};
    std::uint8_t month_idx{0u};
    while (month_idx < 11u && remaining >= CALENDAR_MONTH_DAYS[month_idx]) {
        remaining = static_cast<std::uint16_t>(remaining - CALENDAR_MONTH_DAYS[month_idx]);
        ++month_idx;
    }

    return CalendarDate{
        static_cast<std::int32_t>(1u + year_offset),
        static_cast<std::uint8_t>(month_idx + 1u),
        static_cast<std::uint8_t>(remaining + 1u),
        static_cast<std::uint8_t>(minute_of_day / 60u),
        static_cast<std::uint8_t>(minute_of_day % 60u),
        static_cast<std::uint16_t>(doy_zero + 1u),
        total_days + 1u
    };
}

/// Converts a simulation tick and fixed delta_hours step into a CalendarDate.
[[nodiscard]] constexpr CalendarDate calendar_date_from_tick(std::uint64_t tick,
                                                             float delta_hours) noexcept {
    const double safe_dt{delta_hours > 0.0f ? static_cast<double>(delta_hours) : 0.25};
    return calendar_date_from_hours(static_cast<double>(tick) * safe_dt);
}

/// Returns the full month name ("January".."December") for a 1-based month index.
[[nodiscard]] constexpr std::string_view calendar_month_name(std::uint8_t month,
                                                             bool short_form = false) noexcept {
    const std::size_t idx{
        (month >= 1u && month <= 12u) ? static_cast<std::size_t>(month - 1u) : 0u};
    return short_form ? CALENDAR_MONTH_SHORT_NAMES[idx] : CALENDAR_MONTH_NAMES[idx];
}

/// Formats "<Month> <Day>, Year <Year>" into out (reusing capacity).
inline void format_calendar_date(const CalendarDate& date, std::string& out,
                                 bool short_month = false) {
    const std::string_view m_name{calendar_month_name(date.month, short_month)};
    char buf[48]{};
    std::snprintf(buf, sizeof(buf), "%.*s %u, Year %d",
                  static_cast<int>(m_name.size()), m_name.data(),
                  static_cast<unsigned>(date.day), date.year);
    out.assign(buf);
}

} // namespace sim
