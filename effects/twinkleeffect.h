#pragma once

using namespace std;
using namespace std::chrono;

#include "../interfaces.h"
#include "../ledeffectbase.h"
#include "../pixeltypes.h"
#include <vector>
#include <random>
#include <cmath>

// TwinkleEffect
//
// Visual Result:
//   Simulates a peaceful, stationary night sky.
//   Stars fade in and out at fixed random positions using a sine-wave oscillation,
//   with no movement or velocity vectors.
//   Clears the frame completely every tick to ensure zero motion trails or pixel noise.
//
// Mood:
//   Calm, quiet, and ambient. Perfect as a nightlight mode or low-energy background.
class TwinkleEffect : public LEDEffectBase
{
private:
    struct Star
    {
        int x, y;
        double phase;
        double phaseSpeed;
        uint8_t maxBrightness;
        CRGB color;
    };

    vector<Star> _stars;
    int _starCount;
    double _speedMultiplier;
    bool _colorful;

    mt19937 _rng;
    uniform_real_distribution<double> _phaseDist;
    uniform_real_distribution<double> _speedDist;
    uniform_int_distribution<uint8_t> _brightnessDist;
    uniform_int_distribution<int> _colorChanceDist;
    uniform_int_distribution<uint8_t> _colorComponentDist;

    int _width, _height;

public:
    explicit TwinkleEffect(const string& name, int starCount = 20, double speedMultiplier = 1.0, bool colorful = false)
        : LEDEffectBase(name, "TwinkleEffect"), _starCount(starCount), _speedMultiplier(speedMultiplier), _colorful(colorful),
          _rng(random_device{}()), _phaseDist(0, M_PI), _speedDist(0.5, 2.0),
          _brightnessDist(64, 255), _colorChanceDist(0, 1), _colorComponentDist(0, 255),
          _width(0), _height(0)
    {
    }

    void Start(ICanvas& canvas) override
    {
        _width = canvas.Graphics().Width();
        _height = canvas.Graphics().Height();

        _stars.clear();
        _stars.reserve(_starCount);
        for (int i = 0; i < _starCount; ++i)
        {
            _stars.emplace_back();
            InitializeStar(_stars.back(), true);
        }
        canvas.Graphics().Clear(CRGB::Black);
    }

    void Update(ICanvas& canvas, microseconds deltaTime) override
    {
        auto& graphics = canvas.Graphics();
        graphics.Clear(CRGB::Black); // Clear completely each frame

        double timeFactor = deltaTime.count() / 1000000.0;

        for (auto& star : _stars)
        {
            star.phase += star.phaseSpeed * timeFactor * _speedMultiplier;

            if (star.phase >= M_PI) // finished fading in and out
            {
                InitializeStar(star, false); // respawn star in place
            }

            // Draw star
            double brightnessFactor = sin(star.phase);
            if (brightnessFactor < 0) brightnessFactor = 0;

            uint8_t currentBrightness = static_cast<uint8_t>(star.maxBrightness * brightnessFactor);

            CRGB drawColor = star.color;
            drawColor.r = (drawColor.r * currentBrightness) / 255;
            drawColor.g = (drawColor.g * currentBrightness) / 255;
            drawColor.b = (drawColor.b * currentBrightness) / 255;

            graphics.SetPixel(star.x, star.y, drawColor);
        }
    }

private:
    void InitializeStar(Star& star, bool randomPhase)
    {
        uniform_int_distribution<int> xDist(0, max(0, _width - 1));
        uniform_int_distribution<int> yDist(0, max(0, _height - 1));

        if (_colorful && _colorChanceDist(_rng) == 0)
        {
            uint8_t red = _colorComponentDist(_rng);
            uint8_t green = _colorComponentDist(_rng);
            uint8_t blue = _colorComponentDist(_rng);
            int maxComponent = max({red, green, blue});
            if (maxComponent == red) red = 255;
            else if (maxComponent == green) green = 255;
            else blue = 255;
            star.color = CRGB(red, green, blue);
        }
        else
        {
            star.color = CRGB(255, 255, 255);
        }

        star.x = xDist(_rng);
        star.y = yDist(_rng);
        star.phase = randomPhase ? _phaseDist(_rng) : 0.0;
        star.phaseSpeed = _speedDist(_rng);
        star.maxBrightness = _brightnessDist(_rng);
    }

    friend inline void to_json(nlohmann::json& j, const TwinkleEffect & effect);
    friend inline void from_json(const nlohmann::json& j, shared_ptr<TwinkleEffect>& effect);
};

inline void to_json(nlohmann::json& j, const TwinkleEffect & effect)
{
    j = {
        {"name", effect.Name()},
        {"starCount", effect._starCount},
        {"speed", effect._speedMultiplier},
        {"colorful", effect._colorful}
    };
}

inline void from_json(const nlohmann::json& j, shared_ptr<TwinkleEffect>& effect)
{
    effect = make_shared<TwinkleEffect>(
        j.at("name").get<string>(),
        j.value("starCount", 20),
        j.value("speed", 1.0),
        j.value("colorful", false)
    );
}
