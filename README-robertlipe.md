# NightDriver Server - Robert Lipe's Customizations

This document serves as an architectural changelog and reference for all customizations, optimizations, and features implemented on this fork of `ndscpp`. Since these changes deviate from the upstream repository, they are consolidated here to preserve their context, design decisions, and verification steps.

---

## 1. Engine Core, Timing, & Network Reliability

### Sub-Millisecond Timing Precision (`f709f05`)
- Upgraded the central tick loop to use sub-millisecond precision.
- Fixed accumulative clock drift that caused visual stuttering on long-running canvas renders.

### Clock Drift Syncing & Re-Sync Logic (`7d89266`)
- Fixed a silent bug in the engine where the difference between `steady_clock` (physics frame rendering) and `system_clock` (NTP real-world time) would accumulate.
- Added actual re-synchronization math when drift exceeds $200\text{ms}$ (by removing the `const` declaration from base time points and resetting the frame counters).

### Socket Keepalive on ESP32 Firmware (Committed to Firmware Repo)
- Implemented `SO_KEEPALIVE` along with `TCP_KEEPIDLE`, `TCP_KEEPINTVL`, and `TCP_KEEPCNT` in `telnetserver.cpp` on the ESP32.
- Prevents TCP "ghost connections" (caused by Mac sleep cycles or network drops) from permanently locking up the single-threaded blocking `recv()` loop on the devices.

---

## 2. Scheduling & Solar Automation

### Native Solar Math Engine (`ea3cdf3`)
- Implemented an offline Sunrise/Sunset calculation engine natively in C++ (`solarmath.h`), matching the US Naval Observatory algorithms.
- Removes the need for external location APIs or online dependencies.
- Handles timezone and Daylight Saving Time (DST) conversions automatically using `localtime_r`.

### Inverted Playlist Architecture (`2178d1a`)
- Inverted ownership: decoupled schedules (`ISchedule`) from visual drawing (`ILEDEffect`). 
- Introduced a unified `PlaylistItem` container in `effectsmanager.h`. 
- Allows any effect to have an optional schedule, supporting default fallbacks (24/7 runtimes) and order-of-precedence evaluation.

### Dynamic Solar Tokens & Cache (`c5950bb`)
- Added support for relative solar time tokens (e.g. `"SUNSET-30"`, `"SUNRISE+15"`) inside `config.led`.
- Implemented daily lazy caching of Sunrise/Sunset events with midnight rollover detection to minimize CPU math.
- Patched overnight schedules (`e1fd585`) so bounds checking functions correctly when span windows cross the midnight threshold.

### Hard Timeout API Overrides (`2178d1a`)
- Added "hands-off" intelligence for manual API triggers. When an effect is set via REST API, the automated schedule is bypassed for a **4-hour cooldown window** before the server automatically returns to the scheduled playlist.

---

## 3. Web Server & API Enhancements

### Deadlock Prevention via Recursive Mutexes (`63e00d4`)
- Replaced standard mutexes in critical sections of the web controller with recursive mutexes. This prevents deadlocks when the web API queries states during active rendering cycles.

### File Serving & JSON Safety (`63e00d4`, `7a7665e`, `fa58eec`)
- Configured static file serving and automated JSON headers.
- Restored backward compatibility for older REST API integrations, including color keys and legacy schedule support.
- Added human-readable configuration aliases (e.g. supporting `"Fireworks"` mapping to `MP4PlaybackEffect` configurations).

### Manual Effect Override Route
- Added route `POST /api/canvases/<canvasId>/effects/active/<effectIndex>` to set the active effect on a canvas.
- Triggers a 4-hour manual override timeout, preventing schedule automation from interrupting current playback until expiration.

### Interactive Control Script (`set_effect.py`)
- Created a python CLI helper script `set_effect.py` for manual control.
- Allows changing effects case-insensitively by canvas name or effect name (or by index/ID).
- Displays validation options (available canvases and effects) if search terms don't match.

### Static UI Assets Resolution
- Resolved HTTP 404 root errors on port 7777 by creating a symlink `static -> ndsweb/dist/monitor-web` so the C++ Crow webserver can locate and serve the compiled Angular monitor frontend assets.

---

## 4. Visual Effects & Memory (STL) Refactoring

### Zero-Allocation Hot Loops (`398f000`)
- **`FireworksEffect`**: Replaced the dynamic heap-allocating `std::queue<Particle>` with a pre-allocated `std::vector<Particle>` and the erase-remove idiom. Added `reserve()` to handle explosive particle bursts cleanly without mid-frame allocations.
- **`VideoPlaybackEffect` / `MP4PlaybackEffect`**: Promoted the raw RGB frame buffer from a local loop allocation to a class member initialized once in `Start()`, removing massive per-frame heap allocations.
- **`Twinkle` / `Starfield`**: Replaced temporary stack object copies and move-assignments with in-place mutation (`InitializeStar(Star&, ...)`) passed by reference.
- **Constructor Safety (`7fc8216`)**: Enforced the `explicit` keyword on single-argument/default constructors across all 9 visual effect classes to prevent compiler implicit type conversions.

### Twinkle Effect (`7d89266`)
- Implemented `TwinkleEffect` ("Quiet Twinkle")—a peaceful, sparse starfield optimized for low power-on memory overhead and low visual noise, acting as a nightlight mode.

---

## 5. Startup Polish (Black-Start)

### Smooth Power-On Transition (`d884c3c`, `fa58eec`)
- Implemented "Black-Start" support: the server initializes at 0% master brightness and smoothly fades in the scheduled effect over 1000ms.
- Prevents full-brightness visual flashes on power outage recovery or system reboots.
- Patched startup logic to ensure fade-ins still occur when the default schedule matches the last saved index.

---

## 6. Configuration & JSON Robustness

### Advanced Deserialization (`ebf48a1`, `49699be`)
- Upgraded the CRGB parser to accept both standard hex strings (e.g., `"#FF0000"`) and raw JSON byte arrays (e.g. `[255, 0, 0]`) to accommodate different frontend callers.
- Replaced C++ typeid mangled names inside the type registry with explicit static strings, making serialization independent of compiler type-mangling.
