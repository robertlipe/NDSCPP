# Walkthrough: Phase 1 (Native Solar Math)

We successfully isolated and implemented a native, offline Sunrise/Sunset calculation engine explicitly inside the `ndscpp` daemon, completely removing the need for location APIs or externally licensed libraries.

### What Was Engineered

1. **`SolarMath` Architecture**
   - Implemented the US Naval Observatory algorithms natively in `solarmath.h` to calculate precise astronomical events for any standard latitude and longitude (`CalculateSolarEventUTC`).
   - Integrated a flawless timezone conversion function (`GetLocalEventTimeStr`). By converting the explicit UTC moment of the event into a standard `time_t` timestamp, and evaluating it with `localtime_r`, the system naturally applies Daylight Saving Time bounds exactly when the sun dips below the horizon, avoiding edge-case arithmetic.

2. **Configuration & Global State**
   - Added a `Location` struct (lat/long) parsing sequence to `controller.h`.
   - Introduced a `SolarEventCache` in `global.h` to drastically reduce CPU overhead during the 30fps scheduling tick.

3. **Dynamic Token Evaluation**
   - Upgraded `schedule.h` parsing inside `IsActive()`.
   - Added `ResolveTimeToken()`. If `startTime` or `stopTime` begins with "SUNRISE" or "SUNSET", it lazy-evaluates the mathematical model (cached to the current Julian day) and dynamically resolves token offsets (e.g., `SUNSET+30` cleanly evaluates to `19:56:00`).

### Validation Results

Both the application layer and the algorithm layer were deeply unit tested in `tests/tests.cpp`:

1. **`TestSolarMathUTC`**
   - **Passed**. Directly evaluated Nashville's April 21st coordinates against the raw UTC expectation, validating absolute math structure.

2. **`TestScheduleSunriseSunset`**
   - **Passed**. Injected a test system clock set explicitly to "Noon", proving the `ISchedule::IsActive()` logic correctly parses tokens, spans the simulated bounds of the solar events, and restricts the bounds flawlessly during non-operative times.

> [!NOTE]
> All changes have been clean-compiled and committed to the `sunset` branch cleanly.

