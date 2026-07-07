# Project-Scoped Developer Guidelines

This file provides context and compilation/test guidelines for AI coding assistants working in this repository.

## Build and Run

```shell
make            # build ndscpp (uses clang++, C++20)
make clean      # remove build artifacts
./ndscpp        # run (default port 7777, config file config.led)
./ndscpp -p 8080 -c myconfig.led
```

On first build, `config.led` and `secrets.h` are auto-created from their `.example` counterparts if they don't exist.

The web UI is served from the `static/` directory (mapped via symlink to `ndsweb/dist/monitor-web`) at the same port as the API.

### Tests

```shell
make -C tests                                                        # build tests
# If port 7777 is already in use (production daemon is running):
./ndscpp -p 7778 -c config.led.example &                             # start test server in background
NDSCPP_TEST_PORT=7778 ./tests/tests                                  # run tests on 7778
kill $!                                                              # clean up background server

# Otherwise (standard clean environment):
./ndscpp &
./tests/tests
kill $!
```

Tests require a running `ndscpp` instance (integration tests using GoogleTest + cpr, not unit tests). If port 7777 is occupied on the system, always fallback to starting the test server on port 7778 and running the test binary with `NDSCPP_TEST_PORT=7778`.

### Monitor

```shell
make -C monitor   # build ledmon (ncurses terminal monitor)
```

## Architecture

All interfaces are defined in `interfaces.h`: `IController`, `ICanvas`, `ILEDFeature`, `ILEDGraphics`, `ISocketChannel`, `IEffectsManager`, `ILEDEffect`, `ISchedule`. Everything is coded to these interfaces.

**Object hierarchy:** `Controller` owns `ICanvas` objects → each `Canvas` owns `ILEDFeature` objects and an `EffectsManager` → each `LEDFeature` owns an `ISocketChannel`.

**Data flow:** `EffectsManager` runs an effect render loop on a background thread, writing pixels into `Canvas`'s pixel buffer. `LEDFeature::GetDataFrame()` slices its region of that buffer; `SocketChannel` queues and sends those frames over TCP to the ESP32's NightDriverStrip firmware on port 49152.

**HTTP server:** `WebServer` (crow-based) serves both the REST API (`/api/...`) and static webui assets from the `static/` directory.

**Config:** `config.led` is JSON, loaded via `Controller::CreateFromFile()` → `from_json`. All classes implement `to_json`/`from_json` inline in their header files. `Controller::WriteToFile()` persists state.

**Effects:** Defined in `effects/`, inherit from `LEDEffectBase` (`ledeffectbase.h`). Add a new effect by subclassing and implementing `Start()` and `Update()`.

**Nearly header-only:** Only `main.cpp` is a `.cpp` file. All class implementations live in `.h` files. Static ID counters (`_nextId`) for `Canvas`, `LEDFeature`, and `SocketChannel` are initialized in `main.cpp`.

**Vendored libraries:** `crow_all.h` (HTTP framework) and `json.hpp` (nlohmann/json) are single-header vendored dependencies.

**Global logger:** `spdlog` logger declared `extern` in `global.h`, defined in `main.cpp`. `secrets.h` (gitignored) holds any local secrets; `secrets.h.example` is the template.
