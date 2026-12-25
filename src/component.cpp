#include "component.h"
#include <cmath>
#include <sstream>
#include <iomanip>
#include <algorithm>
#include <cctype>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

std::string formatEngineering(double value, const std::string& unit)
{
    double absVal = std::abs(value);
    if (absVal == 0.0)
    {
        return "0" + unit;
    }

    struct Prefix { double scale; const char* sym; };
    static const Prefix prefixes[] = {
        { 1e9,  "G" },
        { 1e6,  "Meg" },
        { 1e3,  "k" },
        { 1.0,  "" },
        { 1e-3, "m" },
        { 1e-6, "u" },
        { 1e-9, "n" },
        { 1e-12, "p" }
    };

    double chosenScale = 1.0;
    const char* chosenSym = "";
    for (const auto& p : prefixes)
    {
        if (absVal >= p.scale * 0.999)
        {
            chosenScale = p.scale;
            chosenSym = p.sym;
            break;
        }
    }
    if (absVal < 1e-12)
    {
        chosenScale = 1e-12;
        chosenSym = "p";
    }

    double scaled = value / chosenScale;
    std::ostringstream oss;
    oss << std::setprecision(4) << std::defaultfloat << scaled << chosenSym << unit;
    return oss.str();
}

bool parseEngineering(const std::string& text, double& outValue)
{
    if (text.empty()) return false;

    std::string s;
    for (char c : text)
    {
        if (!std::isspace(static_cast<unsigned char>(c)))
            s.push_back(c);
    }
    if (s.empty()) return false;

    char* endPtr = nullptr;
    double val = std::strtod(s.c_str(), &endPtr);
    if (endPtr == s.c_str()) return false;

    std::string suffix(endPtr);
    std::string lower;
    lower.reserve(suffix.size());
    for (char c : suffix) lower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));

    double mult = 1.0;
    if (lower.rfind("meg", 0) == 0)      mult = 1e6;
    else if (lower.rfind("g", 0) == 0)   mult = 1e9;
    else if (lower.rfind("t", 0) == 0)   mult = 1e12;
    else if (lower.rfind("k", 0) == 0)   mult = 1e3;
    else if (lower.rfind("m", 0) == 0)   mult = 1e-3;
    else if (lower.rfind("u", 0) == 0)   mult = 1e-6;
    else if (lower.rfind("n", 0) == 0)   mult = 1e-9;
    else if (lower.rfind("p", 0) == 0)   mult = 1e-12;
    else if (lower.rfind("f", 0) == 0)   mult = 1e-15;

    outValue = val * mult;
    return std::isfinite(outValue);
}

const char* componentTypeToString(ComponentType type)
{
    switch (type)
    {
    case ComponentType::Resistor:      return "R";
    case ComponentType::Capacitor:     return "C";
    case ComponentType::Inductor:      return "L";
    case ComponentType::VoltageSource: return "V";
    case ComponentType::CurrentSource: return "I";
    case ComponentType::Diode:         return "D";
    case ComponentType::OpAmp:         return "OPAMP";
    case ComponentType::Ground:        return "GND";
    }
    return "UNKNOWN";
}

bool stringToComponentType(const std::string& str, ComponentType& outType)
{
    if (str == "R")     { outType = ComponentType::Resistor; return true; }
    if (str == "C")     { outType = ComponentType::Capacitor; return true; }
    if (str == "L")     { outType = ComponentType::Inductor; return true; }
    if (str == "V")     { outType = ComponentType::VoltageSource; return true; }
    if (str == "I")     { outType = ComponentType::CurrentSource; return true; }
    if (str == "D")     { outType = ComponentType::Diode; return true; }
    if (str == "OPAMP") { outType = ComponentType::OpAmp; return true; }
    if (str == "GND")   { outType = ComponentType::Ground; return true; }
    return false;
}

Component::Component(const std::string& name, float x, float y)
    : name(name)
    , posX(x)
    , posY(y)
    , rotation(Rotation::DEG_0)
    , selected(false)
{
}

void Component::rotateClockwise()
{
    switch (rotation)
    {
    case Rotation::DEG_0:   rotation = Rotation::DEG_90; break;
    case Rotation::DEG_90:  rotation = Rotation::DEG_180; break;
    case Rotation::DEG_180: rotation = Rotation::DEG_270; break;
    case Rotation::DEG_270: rotation = Rotation::DEG_0; break;
    }
}

bool Component::containsPoint(float worldX, float worldY) const
{
    float halfWidth = 46.0f;
    float halfHeight = 24.0f;

    if (rotation == Rotation::DEG_90 || rotation == Rotation::DEG_270)
    {
        std::swap(halfWidth, halfHeight);
    }

    return (worldX >= posX - halfWidth && worldX <= posX + halfWidth &&
            worldY >= posY - halfHeight && worldY <= posY + halfHeight);
}

void Component::transformLocalToWorld(float lx, float ly, float& wx, float& wy) const
{
    switch (rotation)
    {
    case Rotation::DEG_0:
        wx = posX + lx;
        wy = posY + ly;
        break;
    case Rotation::DEG_90:
        wx = posX - ly;
        wy = posY + lx;
        break;
    case Rotation::DEG_180:
        wx = posX - lx;
        wy = posY - ly;
        break;
    case Rotation::DEG_270:
        wx = posX + ly;
        wy = posY - lx;
        break;
    }
}

void Component::getPinWorldPosition(size_t pinIndex, float& worldX, float& worldY) const
{
    if (pinIndex >= pins.size())
    {
        worldX = posX;
        worldY = posY;
        return;
    }

    const Pin& pin = pins[pinIndex];
    transformLocalToWorld(pin.relX, pin.relY, worldX, worldY);
}

void Component::drawLocalLine(SDL_Renderer* renderer, const Camera& camera,
                              float x1, float y1, float x2, float y2) const
{
    float w1x, w1y, w2x, w2y;
    transformLocalToWorld(x1, y1, w1x, w1y);
    transformLocalToWorld(x2, y2, w2x, w2y);

    float s1x, s1y, s2x, s2y;
    camera.worldToScreen(w1x, w1y, s1x, s1y);
    camera.worldToScreen(w2x, w2y, s2x, s2y);

    SDL_RenderLine(renderer, s1x, s1y, s2x, s2y);
}

void Component::drawLocalCircle(SDL_Renderer* renderer, const Camera& camera,
                                float cx, float cy, float radius, int segments) const
{
    float prevX = cx + radius;
    float prevY = cy;
    for (int i = 1; i <= segments; ++i)
    {
        float angle = (static_cast<float>(i) / segments) * 2.0f * static_cast<float>(M_PI);
        float nextX = cx + radius * std::cos(angle);
        float nextY = cy + radius * std::sin(angle);
        drawLocalLine(renderer, camera, prevX, prevY, nextX, nextY);
        prevX = nextX;
        prevY = nextY;
    }
}

void Component::drawPinsAndLabels(SDL_Renderer* renderer, const Camera& camera) const
{
    // Render Pin Terminals as small indicator squares
    SDL_SetRenderDrawColor(renderer, 255, 70, 70, 255);
    for (size_t i = 0; i < pins.size(); ++i)
    {
        float pinWorldX, pinWorldY;
        getPinWorldPosition(i, pinWorldX, pinWorldY);

        float pinScreenX, pinScreenY;
        camera.worldToScreen(pinWorldX, pinWorldY, pinScreenX, pinScreenY);

        float pinSize = 6.0f;
        SDL_FRect pinRect = {
            pinScreenX - (pinSize / 2.0f),
            pinScreenY - (pinSize / 2.0f),
            pinSize,
            pinSize
        };
        SDL_RenderFillRect(renderer, &pinRect);
    }

    // Draw component name and value labels using SDL3's built-in debug text
    if (getType() != ComponentType::Ground)
    {
        float sx, sy;
        camera.worldToScreen(posX, posY, sx, sy);

        bool vertical = (rotation == Rotation::DEG_90 || rotation == Rotation::DEG_270);
        float labelX = vertical ? (sx + 22.0f * camera.zoom) : (sx - 18.0f);
        float labelY = vertical ? (sy - 10.0f) : (sy - 30.0f * camera.zoom - 10.0f);

        SDL_SetRenderDrawColor(renderer, selected ? 255 : 220, selected ? 140 : 220, selected ? 120 : 180, 255);
        SDL_RenderDebugText(renderer, labelX, labelY, name.c_str());

        std::string valLabel = getValueLabel();
        if (!valLabel.empty())
        {
            float valY = vertical ? (sy + 4.0f) : (sy + 20.0f * camera.zoom + 4.0f);
            SDL_SetRenderDrawColor(renderer, 160, 210, 255, 255);
            SDL_RenderDebugText(renderer, labelX, valY, valLabel.c_str());
        }
    }
}
