#pragma once
using namespace std;

// LEDEffectBase
//
// A helper class that implements the ILEDEffect interface.

#include "interfaces.h"

class LEDEffectBase : public ILEDEffect
{
protected:
    string _name;
    string _type;

public:
    LEDEffectBase(const string& name, const string& type = "LEDEffectBase") : _name(name), _type(type) {}

    virtual ~LEDEffectBase() = default;

    const string& Name() const override { return _name; }
    string Type() const override { return _type; }

    // Default implementation for Start does nothing
    void Start(ICanvas& /*canvas*/) override
    {
    }

    // Default implementation for Update does nothing
    void Update(ICanvas& /*canvas*/, microseconds /*deltaTime*/) override
    {
    }
};

