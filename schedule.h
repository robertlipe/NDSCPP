#pragma once
using namespace std;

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
        tm *localTime = localtime(&now_c);

        // Check day-of-week: if daysOfWeek is set, today's bit must be on.
        // Note: localTime->tm_wday: Sunday == 0, Monday == 1, etc.
        if (daysOfWeek) {
            uint8_t todayBit = 1 << localTime->tm_wday;
            if (!(*daysOfWeek & todayBit)) {
                logger->debug("Schedule inactive: day bit {} not in mask {}", todayBit, *daysOfWeek);
                return false;
            }
        }

        // Format current date and time as strings in "YYYY-MM-DD" and "HH:MM:SS" formats.
        string currentDate = fmt::format("{:%Y-%m-%d}", *localTime);
        string currentTime = fmt::format("{:%H:%M:%S}", *localTime);

        // Check start and stop dates if set.
        if (startDate && currentDate < *startDate) {
            return false;
        }

        if (stopDate && currentDate > *stopDate) {
            return false;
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
    optional<string>  startDate;   // Format: "YYYY-MM-DD"
    optional<string>  stopDate;    // Format: "YYYY-MM-DD"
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
