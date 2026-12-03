#pragma once
using namespace std;

#include <algorithm>
#include <cctype>
#include <optional>
#include <string>
#include <cstdint>
#include <chrono>
#include <ctime>
#include <sstream>
#include <iomanip>

#include "global.h"
#include "interfaces.h"
#include "solarmath.h"
#include <mutex>
#include <fmt/format.h>
#include <fmt/chrono.h>

class Schedule : public ISchedule
{
public:

    Schedule() = default;
    ~Schedule() = default;

    // Setters
    void SetDaysOfWeek(uint8_t days) override { daysOfWeek = days; }
    void SetStartTime(const string& time) override { startTime = time; }
    void SetStopTime(const string& time) override { stopTime = time; }
    void SetStartDate(const string& date) override { startDate = date; }
    void SetStopDate(const string& date) override { stopDate = date; }

    // Getters
    optional<uint8_t> GetDaysOfWeek()  const override { return daysOfWeek; }
    optional<string>  GetStartTime()   const override { return startTime; }
    optional<string>  GetStopTime()    const override { return stopTime; }
    optional<string>  GetStartDate()   const override { return startDate; }
    optional<string>  GetStopDate()    const override { return stopDate; }


    // Methods to manipulate individual days.
    // If the daysOfWeek is not yet set, it initializes it to 0.
    void AddDay(DayOfWeek day) override
    {
        if (!daysOfWeek)
            daysOfWeek = 0;

        daysOfWeek = *daysOfWeek | day;
    }

    void RemoveDay(DayOfWeek day) override
    {
        if (daysOfWeek)
            daysOfWeek = *daysOfWeek & ~day;
    }

    bool HasDay(DayOfWeek day) const override
    {
        return daysOfWeek && ((*daysOfWeek & day) != 0);
    }

    // Determines if the schedule is currently active.
    // Optional fields are considered a match if not present.
    // For daysOfWeek, if not set, the schedule matches all days.

    bool IsActive(system_clock::time_point testTime = system_clock::now()) const override
    {
        // Get current time in system local time
        time_t now_c = chrono::system_clock::to_time_t(testTime);
        tm localTimeBuf{};
        tm *localTime = localtime_r(&now_c, &localTimeBuf);
        if (!localTime) {
            return false;
        }

        // Check day-of-week: if daysOfWeek is set, today's bit must be on.
        // Note: localTime->tm_wday: Sunday == 0, Monday == 1, etc.
        if (daysOfWeek) {
            uint8_t todayBit = 1 << localTime->tm_wday;
            if (!(*daysOfWeek & todayBit)) {
                logger->debug("Schedule inactive: day bit {} not in mask {}", todayBit, *daysOfWeek);
                return false;
            }
        }

        // Format current date and time as strings in "YYYY-MM-DD", "MM-DD", and "HH:MM:SS" formats.
        string currentDate = fmt::format("{:%Y-%m-%d}", *localTime);
        string currentMonthDay = fmt::format("{:%m-%d}", *localTime);
        string currentTime = fmt::format("{:%H:%M:%S}", *localTime);

        // Check start and stop dates if set.
        // Supports both absolute "YYYY-MM-DD" dates and recurring annual "MM-DD" dates
        // (including ranges that wrap across New Year's Day, e.g., "12-27" to "01-03").
        optional<string> startMD = startDate ? ParseMonthDay(*startDate) : nullopt;
        optional<string> stopMD  = stopDate  ? ParseMonthDay(*stopDate)  : nullopt;

        if (startMD && stopMD) {
            if (*startMD <= *stopMD) {
                // Normal same-year recurring range (e.g., "11-25" to "12-26")
                if (currentMonthDay < *startMD || currentMonthDay > *stopMD) {
                    return false;
                }
            } else {
                // Year-wrapping recurring range (e.g., "12-27" to "01-03")
                if (currentMonthDay < *startMD && currentMonthDay > *stopMD) {
                    return false;
                }
            }
        } else {
            if (startDate) {
                if (startMD) {
                    if (currentMonthDay < *startMD) return false;
                } else if (currentDate < *startDate) {
                    return false;
                }
            }

            if (stopDate) {
                if (stopMD) {
                    if (currentMonthDay > *stopMD) return false;
                } else if (currentDate > *stopDate) {
                    return false;
                }
            }
        }

        // Check start and stop times if set.
        optional<string> resolvedStart = ResolveTimeToken(startTime, localTime);
        optional<string> resolvedStop = ResolveTimeToken(stopTime, localTime);

        if (resolvedStart && resolvedStop) {
            if (*resolvedStart <= *resolvedStop) {
                // Normal range (e.g., 08:00:00 to 17:00:00)
                if (currentTime < *resolvedStart || currentTime > *resolvedStop) {
                    return false;
                }
            } else {
                // Overnight range (e.g., 22:00:00 to 06:00:00)
                if (currentTime < *resolvedStart && currentTime > *resolvedStop) {
                    return false;
                }
            }
        } else if (resolvedStart) {
            if (currentTime < *resolvedStart) {
                return false;
            }
        } else if (resolvedStop) {
            if (currentTime > *resolvedStop) {
                return false;
            }
        }

        return true;
    }

private:
    // Attempts to parse a recurring annual month-day token ("MM-DD" or "M-D").
    // Returns normalized "MM-DD" if it matches, or nullopt for full dates ("YYYY-MM-DD") or invalid strings.
    static optional<string> ParseMonthDay(const string& dateStr)
    {
        auto firstDash = dateStr.find('-');
        if (firstDash == string::npos)
            return nullopt;

        // A second dash indicates a full YYYY-MM-DD date rather than recurring MM-DD.
        if (dateStr.find('-', firstDash + 1) != string::npos)
            return nullopt;

        string mStr = dateStr.substr(0, firstDash);
        string dStr = dateStr.substr(firstDash + 1);
        if (mStr.empty() || dStr.empty() || mStr.size() > 2 || dStr.size() > 2)
            return nullopt;

        auto isAllDigits = [](const string& s) {
            return all_of(s.begin(), s.end(), [](unsigned char c) { return isdigit(c) != 0; });
        };
        if (!isAllDigits(mStr) || !isAllDigits(dStr))
            return nullopt;

        int month = stoi(mStr);
        int day = stoi(dStr);
        if (month < 1 || month > 12 || day < 1 || day > 31)
            return nullopt;

        return fmt::format("{:02d}-{:02d}", month, day);
    }

    optional<string> ResolveTimeToken(const optional<string>& token, const tm* localTime) const {
        if (!token) return nullopt;
        string t = *token;
        if (t.size() < 3 || t.substr(0, 3) != "SUN") return t; // Fast return for absolute HH:MM:SS

        // Lazy solar cache refresh: EffectsManager polls scheduled items at least every 500ms,
        // so this staleness check catches the midnight day rollover within half a second without
        // needing a dedicated background thread. As long as the playlist contains at least one
        // scheduled item -- which it always should -- the cache stays current.
        if (globalLocation) {
            static mutex solarMutex;
            lock_guard<mutex> lock(solarMutex);
            if (globalSolarEvents.dayOfYear != localTime->tm_yday) {
                globalSolarEvents.dayOfYear = localTime->tm_yday;
                globalSolarEvents.sunrise = SolarMath::GetLocalEventTimeStr(
                    localTime->tm_year + 1900, localTime->tm_mon + 1, localTime->tm_mday, 
                    globalLocation->latitude, globalLocation->longitude, true);
                globalSolarEvents.sunset = SolarMath::GetLocalEventTimeStr(
                    localTime->tm_year + 1900, localTime->tm_mon + 1, localTime->tm_mday, 
                    globalLocation->latitude, globalLocation->longitude, false);
                if (logger) {
                    logger->debug("Updated solar cache for day {}: Sunrise {}, Sunset {}", 
                        localTime->tm_yday, globalSolarEvents.sunrise, globalSolarEvents.sunset);
                }
            }
        }

        string baseTimeStr = "";
        if (t.find("SUNRISE") == 0) {
            baseTimeStr = globalSolarEvents.sunrise;
            t = t.substr(7);
        } else if (t.find("SUNSET") == 0) {
            baseTimeStr = globalSolarEvents.sunset;
            t = t.substr(6);
        } else {
            return *token;
        }

        if (baseTimeStr.empty()) return nullopt; // Sun never rises/sets, token becomes inactive
        if (t.empty()) return baseTimeStr;

        int offsetMinutes = 0;
        try {
            offsetMinutes = stoi(t); // Automatically handles "+30" and "-15"
        } catch(...) {
            return baseTimeStr;
        }

        if (offsetMinutes == 0) return baseTimeStr;

        int h = stoi(baseTimeStr.substr(0, 2));
        int m = stoi(baseTimeStr.substr(3, 2));
        int s = stoi(baseTimeStr.substr(6, 2));

        chrono::seconds totalSecs{h * 3600 + m * 60 + s + offsetMinutes * 60};
        totalSecs = totalSecs % chrono::hours(24);
        if (totalSecs < chrono::seconds(0)) totalSecs += chrono::hours(24);

        return fmt::format("{:%H:%M:%S}", totalSecs);
    }
    optional<uint8_t> daysOfWeek;  // Bitmask for days of week
    optional<string>  startTime;   // Format: "HH:MM:SS"
    optional<string>  stopTime;    // Format: "HH:MM:SS"
    optional<string>  startDate;   // Format: "YYYY-MM-DD" or recurring "MM-DD"
    optional<string>  stopDate;    // Format: "YYYY-MM-DD" or recurring "MM-DD"
};


// Global to_json and from_json functions for Schedule.
// Only properties that are set will be serialized.
inline void to_json(nlohmann::json &j, const ISchedule &s)
{
    if (s.GetDaysOfWeek())
        j["daysOfWeek"] = *s.GetDaysOfWeek();

    if (s.GetStartTime())
        j["startTime"] = *s.GetStartTime();

    if (s.GetStopTime())
        j["stopTime"] = *s.GetStopTime();

    if (s.GetStartDate())
        j["startDate"] = *s.GetStartDate();

    if (s.GetStopDate())
        j["stopDate"] = *s.GetStopDate();
}

inline void from_json(const nlohmann::json &j, shared_ptr<ISchedule> &s)
{
    s = make_shared<Schedule>();

    if (j.contains("daysOfWeek"))
        s->SetDaysOfWeek(j.at("daysOfWeek").get<uint8_t>());

    if (j.contains("startTime"))
        s->SetStartTime(j.at("startTime").get<string>());

    if (j.contains("stopTime"))
        s->SetStopTime(j.at("stopTime").get<string>());

    if (j.contains("startDate"))
        s->SetStartDate(j.at("startDate").get<string>());

    if (j.contains("stopDate"))
        s->SetStopDate(j.at("stopDate").get<string>());
}
