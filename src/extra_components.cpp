#include "extra_components.h"
#include <cmath>
#include <sstream>
#include <algorithm>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

// ==================== Inductor ====================
Inductor::Inductor(const std::string& name, float x, float y, double inductance)
    : Component(name, x, y)
    , inductance(inductance)
{
    pins.emplace_back("1", -50.0f, 0.0f);
    pins.emplace_back("2", 50.0f, 0.0f);
}

std::string Inductor::serializeParams() const
{
    std::ostringstream oss;
    oss << inductance;
    return oss.str();
}

void Inductor::deserializeParams(const std::string& params)
{
    std::istringstream iss(params);
    double l = inductance;
    if (iss >> l) setInductance(l);
}

void Inductor::render(SDL_Renderer* renderer, const Camera& camera)
{
    if (selected)
        SDL_SetRenderDrawColor(renderer, 255, 85, 85, 255);
    else
        SDL_SetRenderDrawColor(renderer, 220, 220, 220, 255);

    // Leads
    drawLocalLine(renderer, camera, -50.0f, 0.0f, -32.0f, 0.0f);
    drawLocalLine(renderer, camera,  32.0f, 0.0f,  50.0f, 0.0f);

    // 4 coil bumps (semicircles pointing up)
    const int numCoils = 4;
    const float radius = 8.0f;
    const int segs = 12;
    for (int c = 0; c < numCoils; ++c)
    {
        float cx = -32.0f + radius + c * (2.0f * radius);
        float prevX = cx - radius;
        float prevY = 0.0f;
        for (int i = 1; i <= segs; ++i)
        {
            float angle = static_cast<float>(M_PI) + (static_cast<float>(i) / segs) * static_cast<float>(M_PI);
            float nextX = cx + radius * std::cos(angle);
            float nextY = radius * std::sin(angle);
            drawLocalLine(renderer, camera, prevX, prevY, nextX, nextY);
            prevX = nextX;
            prevY = nextY;
        }
    }

    drawPinsAndLabels(renderer, camera);
}

// ==================== VoltageSource ====================
VoltageSource::VoltageSource(const std::string& name, float x, float y, double dcVoltage)
    : Component(name, x, y)
    , dcVoltage(dcVoltage)
{
    // Pin 1 (+): (-50, 0), Pin 2 (-): (+50, 0)
    // Tip: Rotate 90° clockwise to place (+) on top and (-) on bottom!
    pins.emplace_back("+", -50.0f, 0.0f);
    pins.emplace_back("-",  50.0f, 0.0f);
}

std::string VoltageSource::getValueLabel() const
{
    if (waveform == WaveformType::DC)
        return formatEngineering(dcVoltage, "V");
    if (waveform == WaveformType::Sine)
        return "SIN(" + formatEngineering(amplitude, "V") + " " + formatEngineering(frequency, "Hz") + ")";
    return "PULSE(" + formatEngineering(dcVoltage, "V") + "/" + formatEngineering(amplitude, "V") + ")";
}

double VoltageSource::getVoltageAtTime(double t, bool isDCAnalysis) const
{
    if (isDCAnalysis || waveform == WaveformType::DC)
        return dcVoltage;

    if (waveform == WaveformType::Sine)
        return dcVoltage + amplitude * std::sin(2.0 * M_PI * frequency * t);

    // Pulse wave: alternates between dcVoltage (low) and amplitude (high)
    if (frequency <= 0.0) return dcVoltage;
    double period = 1.0 / frequency;
    double phase = std::fmod(t, period) / period;
    if (phase < 0.0) phase += 1.0;
    return (phase < std::clamp(dutyCycle, 0.0, 1.0)) ? amplitude : dcVoltage;
}

std::string VoltageSource::serializeParams() const
{
    std::ostringstream oss;
    oss << static_cast<int>(waveform) << " " << dcVoltage << " " << amplitude << " " << frequency << " " << dutyCycle;
    return oss.str();
}

void VoltageSource::deserializeParams(const std::string& params)
{
    std::istringstream iss(params);
    int wf = 0;
    if (iss >> wf >> dcVoltage >> amplitude >> frequency >> dutyCycle)
    {
        waveform = static_cast<WaveformType>(std::clamp(wf, 0, 2));
    }
    else
    {
        iss.clear();
        iss.str(params);
        iss >> dcVoltage;
    }
}

void VoltageSource::render(SDL_Renderer* renderer, const Camera& camera)
{
    if (selected)
        SDL_SetRenderDrawColor(renderer, 255, 85, 85, 255);
    else
        SDL_SetRenderDrawColor(renderer, 220, 220, 220, 255);

    const float r = 22.0f;
    drawLocalLine(renderer, camera, -50.0f, 0.0f, -r, 0.0f);
    drawLocalLine(renderer, camera,   r,    0.0f,  50.0f, 0.0f);
    drawLocalCircle(renderer, camera, 0.0f, 0.0f, r, 24);

    // "+" mark near pin 1 (-x side)
    drawLocalLine(renderer, camera, -14.0f, 0.0f, -6.0f, 0.0f);
    drawLocalLine(renderer, camera, -10.0f, -4.0f, -10.0f, 4.0f);

    // "-" mark near pin 2 (+x side)
    drawLocalLine(renderer, camera, 10.0f, -4.0f, 10.0f, 4.0f);

    drawPinsAndLabels(renderer, camera);
}

// ==================== CurrentSource ====================
CurrentSource::CurrentSource(const std::string& name, float x, float y, double dcCurrent)
    : Component(name, x, y)
    , dcCurrent(dcCurrent)
{
    // Current flows from pin 1 -> pin 2 internally (arrow points toward pin 2)
    pins.emplace_back("1", -50.0f, 0.0f);
    pins.emplace_back("2",  50.0f, 0.0f);
}

std::string CurrentSource::getValueLabel() const
{
    if (waveform == WaveformType::DC)
        return formatEngineering(dcCurrent, "A");
    if (waveform == WaveformType::Sine)
        return "SIN(" + formatEngineering(amplitude, "A") + " " + formatEngineering(frequency, "Hz") + ")";
    return "PULSE(" + formatEngineering(dcCurrent, "A") + "/" + formatEngineering(amplitude, "A") + ")";
}

double CurrentSource::getCurrentAtTime(double t, bool isDCAnalysis) const
{
    if (isDCAnalysis || waveform == WaveformType::DC)
        return dcCurrent;

    if (waveform == WaveformType::Sine)
        return dcCurrent + amplitude * std::sin(2.0 * M_PI * frequency * t);

    if (frequency <= 0.0) return dcCurrent;
    double period = 1.0 / frequency;
    double phase = std::fmod(t, period) / period;
    if (phase < 0.0) phase += 1.0;
    return (phase < std::clamp(dutyCycle, 0.0, 1.0)) ? amplitude : dcCurrent;
}

std::string CurrentSource::serializeParams() const
{
    std::ostringstream oss;
    oss << static_cast<int>(waveform) << " " << dcCurrent << " " << amplitude << " " << frequency << " " << dutyCycle;
    return oss.str();
}

void CurrentSource::deserializeParams(const std::string& params)
{
    std::istringstream iss(params);
    int wf = 0;
    if (iss >> wf >> dcCurrent >> amplitude >> frequency >> dutyCycle)
    {
        waveform = static_cast<WaveformType>(std::clamp(wf, 0, 2));
    }
    else
    {
        iss.clear();
        iss.str(params);
        iss >> dcCurrent;
    }
}

void CurrentSource::render(SDL_Renderer* renderer, const Camera& camera)
{
    if (selected)
        SDL_SetRenderDrawColor(renderer, 255, 85, 85, 255);
    else
        SDL_SetRenderDrawColor(renderer, 220, 220, 220, 255);

    const float r = 22.0f;
    drawLocalLine(renderer, camera, -50.0f, 0.0f, -r, 0.0f);
    drawLocalLine(renderer, camera,   r,    0.0f,  50.0f, 0.0f);
    drawLocalCircle(renderer, camera, 0.0f, 0.0f, r, 24);

    // Arrow pointing from -x to +x
    drawLocalLine(renderer, camera, -12.0f, 0.0f, 12.0f, 0.0f);
    drawLocalLine(renderer, camera,   5.0f, -6.0f, 12.0f, 0.0f);
    drawLocalLine(renderer, camera,   5.0f,  6.0f, 12.0f, 0.0f);

    drawPinsAndLabels(renderer, camera);
}

// ==================== Diode ====================
Diode::Diode(const std::string& name, float x, float y)
    : Component(name, x, y)
{
    pins.emplace_back("A", -50.0f, 0.0f); // Anode
    pins.emplace_back("K",  50.0f, 0.0f); // Cathode
}

std::string Diode::serializeParams() const
{
    std::ostringstream oss;
    oss << saturationCurrent << " " << idealityFactor;
    return oss.str();
}

void Diode::deserializeParams(const std::string& params)
{
    std::istringstream iss(params);
    iss >> saturationCurrent >> idealityFactor;
    if (saturationCurrent < 1e-18) saturationCurrent = 1e-18;
    if (idealityFactor < 0.5) idealityFactor = 0.5;
}

void Diode::render(SDL_Renderer* renderer, const Camera& camera)
{
    if (selected)
        SDL_SetRenderDrawColor(renderer, 255, 85, 85, 255);
    else
        SDL_SetRenderDrawColor(renderer, 220, 220, 220, 255);

    // Leads
    drawLocalLine(renderer, camera, -50.0f, 0.0f, -12.0f, 0.0f);
    drawLocalLine(renderer, camera,  12.0f, 0.0f,  50.0f, 0.0f);

    // Triangle (Anode -> Cathode)
    drawLocalLine(renderer, camera, -12.0f, -14.0f, -12.0f, 14.0f);
    drawLocalLine(renderer, camera, -12.0f, -14.0f,  12.0f,  0.0f);
    drawLocalLine(renderer, camera, -12.0f,  14.0f,  12.0f,  0.0f);

    // Cathode bar
    drawLocalLine(renderer, camera, 12.0f, -14.0f, 12.0f, 14.0f);

    drawPinsAndLabels(renderer, camera);
}

// ==================== OpAmp ====================
OpAmp::OpAmp(const std::string& name, float x, float y)
    : Component(name, x, y)
{
    pins.emplace_back("IN+", -50.0f, -25.0f);
    pins.emplace_back("IN-", -50.0f,  25.0f);
    pins.emplace_back("OUT",  50.0f,   0.0f);
}

bool OpAmp::containsPoint(float worldX, float worldY) const
{
    float halfW = 46.0f;
    float halfH = 42.0f;
    if (rotation == Rotation::DEG_90 || rotation == Rotation::DEG_270)
        std::swap(halfW, halfH);
    return (worldX >= posX - halfW && worldX <= posX + halfW &&
            worldY >= posY - halfH && worldY <= posY + halfH);
}

std::string OpAmp::serializeParams() const
{
    std::ostringstream oss;
    oss << openLoopGain << " " << railPos << " " << railNeg;
    return oss.str();
}

void OpAmp::deserializeParams(const std::string& params)
{
    std::istringstream iss(params);
    iss >> openLoopGain >> railPos >> railNeg;
    if (openLoopGain < 10.0) openLoopGain = 10.0;
}

void OpAmp::render(SDL_Renderer* renderer, const Camera& camera)
{
    if (selected)
        SDL_SetRenderDrawColor(renderer, 255, 85, 85, 255);
    else
        SDL_SetRenderDrawColor(renderer, 220, 220, 220, 255);

    // Input & output leads
    drawLocalLine(renderer, camera, -50.0f, -25.0f, -30.0f, -25.0f);
    drawLocalLine(renderer, camera, -50.0f,  25.0f, -30.0f,  25.0f);
    drawLocalLine(renderer, camera,  35.0f,   0.0f,  50.0f,   0.0f);

    // Triangle body
    drawLocalLine(renderer, camera, -30.0f, -40.0f, -30.0f,  40.0f);
    drawLocalLine(renderer, camera, -30.0f, -40.0f,  35.0f,   0.0f);
    drawLocalLine(renderer, camera, -30.0f,  40.0f,  35.0f,   0.0f);

    // "+" symbol at IN+
    drawLocalLine(renderer, camera, -24.0f, -25.0f, -14.0f, -25.0f);
    drawLocalLine(renderer, camera, -19.0f, -30.0f, -19.0f, -20.0f);

    // "-" symbol at IN-
    drawLocalLine(renderer, camera, -24.0f, 25.0f, -14.0f, 25.0f);

    drawPinsAndLabels(renderer, camera);
}

// ==================== Ground ====================
Ground::Ground(const std::string& name, float x, float y)
    : Component(name, x, y)
{
    pins.emplace_back("GND", 0.0f, 0.0f);
}

bool Ground::containsPoint(float worldX, float worldY) const
{
    return (worldX >= posX - 20.0f && worldX <= posX + 20.0f &&
            worldY >= posY - 12.0f && worldY <= posY + 34.0f);
}

void Ground::render(SDL_Renderer* renderer, const Camera& camera)
{
    if (selected)
        SDL_SetRenderDrawColor(renderer, 255, 85, 85, 255);
    else
        SDL_SetRenderDrawColor(renderer, 120, 220, 120, 255);

    drawLocalLine(renderer, camera,   0.0f,  0.0f,   0.0f, 14.0f);
    drawLocalLine(renderer, camera, -16.0f, 14.0f,  16.0f, 14.0f);
    drawLocalLine(renderer, camera, -10.0f, 21.0f,  10.0f, 21.0f);
    drawLocalLine(renderer, camera,  -4.0f, 28.0f,   4.0f, 28.0f);

    drawPinsAndLabels(renderer, camera);
}

// ==================== Factory ====================
std::unique_ptr<Component> createComponentByType(ComponentType type, const std::string& name,
                                                 float x, float y)
{
    switch (type)
    {
    case ComponentType::Resistor:      return std::make_unique<Resistor>(name, x, y, 1000.0);
    case ComponentType::Capacitor:     return std::make_unique<Capacitor>(name, x, y, 1e-6);
    case ComponentType::Inductor:      return std::make_unique<Inductor>(name, x, y, 1e-3);
    case ComponentType::VoltageSource: return std::make_unique<VoltageSource>(name, x, y, 5.0);
    case ComponentType::CurrentSource: return std::make_unique<CurrentSource>(name, x, y, 0.01);
    case ComponentType::Diode:         return std::make_unique<Diode>(name, x, y);
    case ComponentType::OpAmp:         return std::make_unique<OpAmp>(name, x, y);
    case ComponentType::Ground:        return std::make_unique<Ground>(name, x, y);
    }
    return nullptr;
}
