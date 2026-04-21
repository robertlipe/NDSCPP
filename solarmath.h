#pragma once

#include <cmath>
#include <string>
#include <chrono>
#include <fmt/format.h>
#include <fmt/chrono.h>

namespace SolarMath {

    inline double rad(double degrees) {
        return degrees * M_PI / 180.0;
    }

    inline double deg(double radians) {
        return radians * 180.0 / M_PI;
    }

    inline double wrap(double value) {
        double res = fmod(value, 360.0);
        if (res < 0) res += 360.0;
        return res;
    }

    // Returns UTC hours (0.0 to 24.0) for the sunrise or sunset event on a given date.
    // returns -1.0 if the sun does not rise or set on that day at the given latitude.
    inline double CalculateSolarEventUTC(int year, int month, int day, double latitude, double longitude, bool isSunrise) {
        int N1 = std::floor(275 * month / 9);
        int N2 = std::floor((month + 9) / 12);
        int N3 = (1 + std::floor((year - 4 * std::floor(year / 4.0) + 2) / 3));
        int N = N1 - (N2 * N3) + day - 30;

        double lngHour = longitude / 15.0;
        double t = isSunrise ? N + ((6.0 - lngHour) / 24.0) : N + ((18.0 - lngHour) / 24.0);

        double M = (0.9856 * t) - 3.289;
        double L = wrap(M + (1.916 * std::sin(rad(M))) + (0.020 * std::sin(rad(2 * M))) + 282.634);

        double RA = wrap(deg(std::atan(0.91764 * std::tan(rad(L)))));
        double Lquadrant  = (std::floor(L / 90.0)) * 90.0;
        double RAquadrant = (std::floor(RA / 90.0)) * 90.0;
        RA = RA + (Lquadrant - RAquadrant);
        RA = RA / 15.0;

        double sinDec = 0.39782 * std::sin(rad(L));
        double cosDec = std::cos(std::asin(sinDec));

        // 90.833 defines official sunrise/sunset
        double cosH = (std::cos(rad(90.833)) - (sinDec * std::sin(rad(latitude)))) / (cosDec * std::cos(rad(latitude)));

        if (cosH > 1.0 || cosH < -1.0) {
            return -1.0; 
        }

        double H = isSunrise ? (360.0 - deg(std::acos(cosH))) : deg(std::acos(cosH));
        H = H / 15.0;

        double T = H + RA - (0.06571 * t) - 6.622;
        double UT = fmod(T - lngHour, 24.0);
        if (UT < 0) UT += 24.0;

        return UT;
    }

    // Helper to format fractional UTC hours into HH:MM:SS
    inline std::string FormatHMSTime(double decimalHours) {
        if (decimalHours < 0) return "00:00:00";
        auto dur = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::duration<double, std::ratio<3600>>(decimalHours));
        return fmt::format("{:%H:%M:%S}", dur % std::chrono::hours(24));
    }

    // Convert local year, month, day to a formatted local HH:MM:SS string
    inline std::string GetLocalEventTimeStr(int year, int month, int day, double latitude, double longitude, bool isSunrise) {
        double utcHours = CalculateSolarEventUTC(year, month, day, latitude, longitude, isSunrise);
        if (utcHours < 0.0) return ""; 

        // Set up C-style base for the date (avoids C++20 half-support bounds on Apple Clang)
        std::tm utc_tm{};
        utc_tm.tm_year = year - 1900;
        utc_tm.tm_mon  = month - 1;
        utc_tm.tm_mday = day;
        std::time_t dayStart = timegm(&utc_tm); // Absolute UTC Midnight
        
        // Use standard chrono to elegantly calculate the exact event time point
        auto midnight = std::chrono::system_clock::from_time_t(dayStart);
        auto offset = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::duration<double, std::ratio<3600>>(utcHours));
        auto eventTime = midnight + offset;
        
        // Hand it back to the OS via time_t so it calculates the exact DST shift for that second flawlessly
        std::time_t rawTime = std::chrono::system_clock::to_time_t(eventTime);
        std::tm local_tm{};
        localtime_r(&rawTime, &local_tm); 
        
        return fmt::format("{:%H:%M:%S}", local_tm);
    }
}
