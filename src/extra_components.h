#ifndef EXTRA_COMPONENTS_H
#define EXTRA_COMPONENTS_H

#include "component.h"
#include "resistor.h"
#include "capacitor.h"
#include <memory>

// --- Inductor (L) ---
class Inductor : public Component
{
public:
    Inductor(const std::string& name = "L1", float x = 0.0f, float y = 0.0f, double inductance = 1e-3);

    ComponentType getType() const override { return ComponentType::Inductor; }
    std::string getValueLabel() const override { return formatEngineering(inductance, "H"); }
    void render(SDL_Renderer* renderer, const Camera& camera) override;

    std::string serializeParams() const override;
    void deserializeParams(const std::string& params) override;

    double getInductance() const { return inductance; }
    void setInductance(double value) { inductance = (value > 1e-12) ? value : 1e-12; }

private:
    double inductance; // Henrys
};

// --- Voltage Source (V): DC, Sine, or Pulse ---
enum class WaveformType
{
    DC = 0,
    Sine = 1,
    Pulse = 2
};

class VoltageSource : public Component
{
public:
    VoltageSource(const std::string& name = "V1", float x = 0.0f, float y = 0.0f, double dcVoltage = 5.0);

    ComponentType getType() const override { return ComponentType::VoltageSource; }
    std::string getValueLabel() const override;
    void render(SDL_Renderer* renderer, const Camera& camera) override;

    std::string serializeParams() const override;
    void deserializeParams(const std::string& params) override;

    double getVoltageAtTime(double t, bool isDCAnalysis) const;

    WaveformType waveform = WaveformType::DC;
    double dcVoltage = 5.0;      // V (also offset for Sine, Vlow for Pulse)
    double amplitude = 5.0;      // V (peak for Sine, Vhigh for Pulse)
    double frequency = 1000.0;   // Hz (for Sine and Pulse)
    double dutyCycle = 0.5;      // 0..1 (for Pulse)
};

// --- Current Source (I): DC, Sine, or Pulse ---
class CurrentSource : public Component
{
public:
    CurrentSource(const std::string& name = "I1", float x = 0.0f, float y = 0.0f, double dcCurrent = 0.01);

    ComponentType getType() const override { return ComponentType::CurrentSource; }
    std::string getValueLabel() const override;
    void render(SDL_Renderer* renderer, const Camera& camera) override;

    std::string serializeParams() const override;
    void deserializeParams(const std::string& params) override;

    double getCurrentAtTime(double t, bool isDCAnalysis) const;

    WaveformType waveform = WaveformType::DC;
    double dcCurrent = 0.01;     // A (also offset for Sine, Ilow for Pulse)
    double amplitude = 0.01;     // A (peak for Sine, Ihigh for Pulse)
    double frequency = 1000.0;   // Hz (for Sine and Pulse)
    double dutyCycle = 0.5;      // 0..1 (for Pulse)
};

// --- Diode (D): Shockley equation solved via Newton-Raphson ---
class Diode : public Component
{
public:
    Diode(const std::string& name = "D1", float x = 0.0f, float y = 0.0f);

    ComponentType getType() const override { return ComponentType::Diode; }
    std::string getValueLabel() const override { return "D"; }
    void render(SDL_Renderer* renderer, const Camera& camera) override;

    std::string serializeParams() const override;
    void deserializeParams(const std::string& params) override;

    double saturationCurrent = 1e-12; // Is (A)
    double idealityFactor = 1.0;      // n
    double thermalVoltage = 0.02585;  // Vt (V) at ~300K
};

// --- Ideal Op-Amp (U) ---
class OpAmp : public Component
{
public:
    OpAmp(const std::string& name = "U1", float x = 0.0f, float y = 0.0f);

    ComponentType getType() const override { return ComponentType::OpAmp; }
    std::string getValueLabel() const override { return "OPAMP"; }
    void render(SDL_Renderer* renderer, const Camera& camera) override;
    bool containsPoint(float worldX, float worldY) const override;

    std::string serializeParams() const override;
    void deserializeParams(const std::string& params) override;

    double openLoopGain = 1e5; // Ideal high gain
    double railPos = 15.0;     // +V supply clamp
    double railNeg = -15.0;    // -V supply clamp
};

// --- Ground Reference (GND) ---
class Ground : public Component
{
public:
    Ground(const std::string& name = "GND", float x = 0.0f, float y = 0.0f);

    ComponentType getType() const override { return ComponentType::Ground; }
    std::string getValueLabel() const override { return ""; }
    void render(SDL_Renderer* renderer, const Camera& camera) override;
    bool containsPoint(float worldX, float worldY) const override;
};

// Factory to create a component by type
std::unique_ptr<Component> createComponentByType(ComponentType type, const std::string& name,
                                                 float x = 0.0f, float y = 0.0f);

#endif // EXTRA_COMPONENTS_H
