#pragma once
using namespace std;
using namespace chrono;

#include "effects/colorwaveeffect.h"
#include "effects/fireworkseffect.h"
#include "effects/misceffects.h"
#include "effects/paletteeffect.h"
#include "effects/starfield.h"
#include "effects/twinkleeffect.h"
#include "effects/videoeffect.h"
#include "effects/bouncingballeffect.h"
#include "effects/auroraeffect.h"

// EffectsManager
//
// Manages a collection of ILEDEffect objects.  The EffectsManager is responsible for
// starting and stopping the effects, and for switching between them.  The EffectsManager
// can also be used to clear all effects.

#include "interfaces.h"
#include "schedule.h"
#include <vector>
#include <mutex>

class EffectsManager : public IEffectsManager
{
    uint16_t      _fps;
    int           _currentEffectIndex; // Index of the current effect
    atomic<bool>  _running;
    bool          _wantsToRun;
    mutable recursive_mutex _effectsMutex;
    thread        _workerThread;
    bool          _lastScheduleState = true;

    // Playlists & Transitions
    vector<PlaylistItem> _playlist;
    chrono::system_clock::time_point _overrideExpiration;
    bool          _overrideActive = false;
    chrono::hours _defaultOverrideTimeout{4};

    // Physics
    float         _masterBrightness = 0.0f;
    int           _targetEffectIndex = -1;
    enum TransitionState { IDLE, FADING_OUT, FADING_IN } _transitionState = IDLE;

public:
    EffectsManager(uint16_t fps) : _fps(fps), _currentEffectIndex(-1), _wantsToRun(true), _running(false)
    {
    }

    ~EffectsManager() { Stop(); }

    void SetFPS(uint16_t fps) override { _fps = fps; }
    uint16_t GetFPS() const override { return _fps; }

    size_t GetCurrentEffect() const override { return _currentEffectIndex; }
    size_t EffectCount() const override { return _playlist.size(); }
    vector<PlaylistItem> Playlist() const override { return _playlist; }

    // Add an effect to the manager
    void AddEffect(shared_ptr<ILEDEffect> effect, shared_ptr<ISchedule> schedule = nullptr) override
    {
        lock_guard lock(_effectsMutex);
        if (!effect) throw invalid_argument("Cannot add a null effect.");
        _playlist.push_back({effect, schedule});
    }

    // Remove an effect from the manager
    void RemoveEffect(shared_ptr<ILEDEffect> &effect) override
    {
        lock_guard lock(_effectsMutex);
        if (!effect) throw invalid_argument("Cannot remove a null effect.");

        auto it = remove_if(_playlist.begin(), _playlist.end(), [&](const PlaylistItem& item) { return item.effect == effect; });
        if (it != _playlist.end())
        {
            auto index = distance(_playlist.begin(), it);
            _playlist.erase(it, _playlist.end());
            if ((int)index <= _currentEffectIndex)
                _currentEffectIndex = (_currentEffectIndex > 0) ? _currentEffectIndex - 1 : -1;
            if (_targetEffectIndex == (int)index) _targetEffectIndex = -1;
            if (_playlist.empty()) _currentEffectIndex = -1;
        }
    }

    void StartCurrentEffect(ICanvas &canvas) override
    {
        if (_running && IsEffectSelected())
            _playlist[_currentEffectIndex].effect->Start(canvas);
    }

    void SetCurrentEffect(size_t index, ICanvas &canvas) override
    {
        if (index >= _playlist.size()) throw out_of_range("Effect index out of range.");
        _overrideActive = true;
        _overrideExpiration = chrono::system_clock::now() + _defaultOverrideTimeout;
        if (static_cast<int>(index) != _currentEffectIndex) {
            _targetEffectIndex = static_cast<int>(index);
            if (_transitionState == IDLE) _transitionState = FADING_OUT;
        }
    }

    void SetOverrideTimeout(chrono::hours timeout) override { _defaultOverrideTimeout = timeout; }

    void UpdateCurrentEffect(ICanvas &canvas, microseconds microsDelta) override
    {
        if (IsEffectSelected()) _playlist[_currentEffectIndex].effect->Update(canvas, microsDelta);
    }

    void NextEffect() override
    {
        // Internal testing only, normally canvas handles this via SetCurrentEffect
        if (!_playlist.empty()) {
            _targetEffectIndex = (_currentEffectIndex + 1) % _playlist.size();
            _transitionState = FADING_OUT;
        }
    }

    void PreviousEffect() override
    {
        if (!_playlist.empty()) {
            _targetEffectIndex = (_currentEffectIndex == 0) ? _playlist.size() - 1 : _currentEffectIndex - 1;
            _transitionState = FADING_OUT;
        }
    }

    string CurrentEffectName() const override
    {
        if (IsEffectSelected()) return _playlist[_currentEffectIndex].effect->Name();
        return "No Effect Selected";
    }

    void ClearEffects() override
    {
        lock_guard lock(_effectsMutex);
        _playlist.clear();
        _currentEffectIndex = -1;
        _targetEffectIndex = -1;
    }

    bool WantsToRun() const override { return _wantsToRun; }
    void WantToRun(bool wantsToRun) override { _wantsToRun = wantsToRun; }
    bool IsRunning() const override { return _running; }

    void Start(ICanvas &canvas) override
    {
        logger->debug("Starting effects manager with {} effects tracking at {} FPS", _playlist.size(), _fps);
        if (_running.exchange(true)) return;

        _workerThread = thread([this, &canvas]()
        {
            const auto frameDurationNs = nanoseconds(1000000000LL / _fps);
            auto startTimeSteady = steady_clock::now();
            auto startTimeSystem = system_clock::now();

            auto lastFrameTimeSteady = startTimeSteady;
            auto lastHeartbeatTime = startTimeSteady;
            auto lastScheduleCheck = startTimeSteady;
            auto frameCount = 0LL;

            {
                lock_guard lock(_effectsMutex);
                StartCurrentEffect(canvas);
            }

            while (_running)
            {
                auto now = steady_clock::now();
                auto delta = duration_cast<microseconds>(now - lastFrameTimeSteady);

                // --- 1. Soft Transition Fading Engine ---
                if (_transitionState == FADING_OUT) {
                    _masterBrightness = std::max(0.0f, _masterBrightness - (delta.count() / 1000000.0f));
                    if (_masterBrightness <= 0.0f) {
                        lock_guard lock(_effectsMutex);
                        _currentEffectIndex = _targetEffectIndex;
                        if (_currentEffectIndex != -1) {
                            _playlist[_currentEffectIndex].effect->Start(canvas);
                        } else {
                            canvas.Graphics().Clear(CRGB::Black); // Explicit clear!
                        }
                        _transitionState = FADING_IN;
                    }
                } else if (_transitionState == FADING_IN) {
                    _masterBrightness = std::min(1.0f, _masterBrightness + (delta.count() / 1000000.0f));
                    if (_masterBrightness >= 1.0f) _transitionState = IDLE;
                }

                // --- 2. Schedule Tracking ---
                bool shouldCheckSchedule = _lastScheduleState || (now - lastScheduleCheck >= 500ms);

                if (_overrideActive && system_clock::now() > _overrideExpiration) {
                    _overrideActive = false;
                    logger->info("Manual override expired. Resuming schedule automation.");
                }

                int scheduledTarget = -1;
                if (!_overrideActive && shouldCheckSchedule) {
                    lastScheduleCheck = now;
                    lock_guard lock(_effectsMutex);
                    for (int i = 0; i < static_cast<int>(_playlist.size()); ++i) {
                        if (!_playlist[i].schedule || _playlist[i].schedule->IsActive()) {
                            scheduledTarget = i;
                            break;
                        }
                    }

                    if (scheduledTarget != _currentEffectIndex && _transitionState == IDLE) { // Automation state change
                        lock_guard lock(_effectsMutex);
                        if (scheduledTarget != -1) {
                             logger->info("Switching to effect '{}' based on schedule.", _playlist[scheduledTarget].effect->Name());
                        } else {
                             logger->info("No scheduled items are active for canvas '{}'. Interpolating to black.", canvas.Name());
                        }
                        _targetEffectIndex = scheduledTarget;
                        _transitionState = FADING_OUT;
                    } else if (scheduledTarget == _currentEffectIndex && _currentEffectIndex != -1 && _masterBrightness <= 0.0f && _transitionState == IDLE) {
                        // Startup case: we are already on the right effect (from config), but we need to fade in from black.
                        _transitionState = FADING_IN;
                    }
                }

                frameCount++;
                auto nextFrameTimeSteady = startTimeSteady + (frameDurationNs * frameCount);
                auto packetTimestamp = startTimeSystem + (frameDurationNs * frameCount);

                // --- 3. Graphics & Logic Tick ---
                if (_currentEffectIndex != -1) {
                    lock_guard lock(_effectsMutex);
                    UpdateCurrentEffect(canvas, delta);
                    _lastScheduleState = true;
                    lastHeartbeatTime = now;
                } else {
                    if (_lastScheduleState || (now - lastHeartbeatTime) >= 2s) {
                        if (_lastScheduleState) {
                             lock_guard lock(_effectsMutex);
                             canvas.Graphics().Clear(CRGB::Black);
                             _lastScheduleState = false;
                        }
                        lastHeartbeatTime = now;
                    }
                }

                // --- 4. Interpolate Bytes & Dispatch ---
                for (const auto &feature : canvas.Features()) {
                    auto frame = feature->GetDataFrame(time_point_cast<system_clock::duration>(packetTimestamp));
                    if (_masterBrightness <= 0.0f && frame.size() > 24) {
                        memset(frame.data() + 24, 0, frame.size() - 24);
                    } else if (_masterBrightness < 1.0f && frame.size() > 24) {
                        // NightDriver protocol has exactly 24-byte header!
                        for (size_t i = 24; i < frame.size(); i++) {
                            frame[i] = static_cast<uint8_t>(frame[i] * _masterBrightness);
                        }
                    }
                    feature->Socket()->EnqueueFrame(std::move(frame));
                }

                lastFrameTimeSteady = now;

                auto actualTime = system_clock::now();
                auto drift = duration_cast<microseconds>(packetTimestamp - actualTime).count();
                if (abs(drift) > 200000) {
                    logger->debug("Canvas '{}' clock drift detected: {}us. Re-syncing.", canvas.Name(), drift);
                    startTimeSteady = steady_clock::now();
                    startTimeSystem = system_clock::now();
                    frameCount = 0;
                    lastFrameTimeSteady = startTimeSteady;
                }

                if (nextFrameTimeSteady < now - 1s) return; // Sane reset
                if (nextFrameTimeSteady > now) this_thread::sleep_until(nextFrameTimeSteady);
            }
        });
    }

    void Stop() override
    {
        logger->debug("Stopping effects manager");
        if (!_running.exchange(false)) return;
        if (_workerThread.joinable()) _workerThread.join();
    }

    void SetCurrentEffectIndex(int index) override { _currentEffectIndex = index; }

private:
    bool IsEffectSelected() const { return _currentEffectIndex >= 0 && _currentEffectIndex < static_cast<int>(_playlist.size()); }
};

// Define type aliases for effect (de)serialization functions for legibility reasons
using EffectSerializer = function<void(nlohmann::json &, const ILEDEffect &)>;
using EffectDeserializer = function<shared_ptr<ILEDEffect>(const nlohmann::json &)>;

// Factory function to create a pair of effect (de)serialization functions for a given type.
// The name MUST match the string returned by the effect's Type() method and the "type" field
// in config.led -- do not rely on typeid().name() which is compiler-mangled and not portable.
template <typename T>
pair<string, pair<EffectSerializer, EffectDeserializer>> jsonPair(const string &name)
{
    EffectSerializer serializer = [](nlohmann::json &j, const ILEDEffect &effect)
    {
        to_json(j, dynamic_cast<const T &>(effect));
    };

    EffectDeserializer deserializer = [](const nlohmann::json &j)
    {
        return j.get<shared_ptr<T>>();
    };

    return make_pair(name, make_pair(serializer, deserializer));
}

// Map with effect (de)serialization functions.
// Keys are the human-readable type strings used in config.led and returned by Type().
static const map<string, pair<EffectSerializer, EffectDeserializer>> to_from_json_map =
{
    jsonPair<BouncingBallEffect>("BouncingBallEffect"),
    jsonPair<BouncingBallEffect>("BouncingBall"),
    jsonPair<ColorWaveEffect>("ColorWaveEffect"),
    jsonPair<ColorWaveEffect>("ColorWave"),
    jsonPair<FireworksEffect>("FireworksEffect"),
    jsonPair<FireworksEffect>("Fireworks"),
    jsonPair<SolidColorFill>("SolidColorFill"),
    jsonPair<PaletteEffect>("PaletteEffect"),
    jsonPair<PaletteEffect>("Palette"),
    jsonPair<StarfieldEffect>("StarfieldEffect"),
    jsonPair<StarfieldEffect>("Starfield"),
    jsonPair<TwinkleEffect>("TwinkleEffect"),
    jsonPair<TwinkleEffect>("Twinkle"),
    jsonPair<MP4PlaybackEffect>("MP4PlaybackEffect"),
    jsonPair<MP4PlaybackEffect>("MP4Playback"),
    jsonPair<MP4PlaybackEffect>("Video"),
    jsonPair<AuroraEffect>("AuroraEffect"),
    jsonPair<AuroraEffect>("Aurora"),
};

// Dynamically serialize an effect to JSON based on its actual type.
// Looks up by the human-readable type string; throws if not registered.
inline void to_json(nlohmann::json &j, const ILEDEffect &effect)
{
    const string &type = effect.Type();
    auto it = to_from_json_map.find(type);
    if (it == to_from_json_map.end())
        throw runtime_error("Effect type not registered in to_from_json_map: '" + type + "' -- add it to the map in effectsmanager.h");

    it->second.first(j, effect);
    j["type"] = type;
}

inline void from_json(const nlohmann::json &j, shared_ptr<ILEDEffect> & effect)
{
    auto it = to_from_json_map.find(j["type"]);
    if (it == to_from_json_map.end()) {
        effect = make_shared<SolidColorFill>("Unknown Effect", CRGB::Magenta);
        return;
    }
    effect = it->second.second(j);
}

inline void to_json(nlohmann::json &j, const IEffectsManager &manager)
{
    j = {
        {"fps", manager.GetFPS()},
        {"currentEffectIndex", manager.GetCurrentEffect()},
        {"running", manager.IsRunning()}
    };

    for (const auto &item : manager.Playlist()) {
        nlohmann::json effJson;
        to_json(effJson, *item.effect);
        if (item.schedule) {
            to_json(effJson["schedule"], *item.schedule);
        }
        j["effects"].push_back(effJson);
    }
};

// IEffectsManager --> JSON

inline void from_json(const nlohmann::json &j, IEffectsManager &manager)
{
    manager.SetFPS(j.value("fps", uint16_t(30)));

    if (j.contains("effects")) {
        for (const auto& effJson : j["effects"]) {
            if (effJson.value("enabled", true)) {
                shared_ptr<ILEDEffect> effect;
                from_json(effJson, effect); // Resolves effect type
                shared_ptr<ISchedule> schedule = nullptr;
                if (effJson.contains("schedule")) {
                    from_json(effJson["schedule"], schedule);
                }
                manager.AddEffect(effect, schedule);
            }
        }
    }

    manager.SetCurrentEffectIndex(j.value("currentEffectIndex", -1));

    // We deserialize the running state to a running *preference*. Directly starting the manager after
    // deserialization could create problems, and without having the canvas we can't start it anyway.
    if (j.contains("running"))
        manager.WantToRun(j.at("running").get<bool>());
}
