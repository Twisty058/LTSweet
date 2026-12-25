#include "resistor.h"
#include <vector>
#include <sstream>

Resistor::Resistor(const std::string& name, float x, float y, double resistance)
    : Component(name, x, y)
    , resistance(resistance)
{
    pins.emplace_back("1", -50.0f, 0.0f);
    pins.emplace_back("2", 50.0f, 0.0f);
}

std::string Resistor::serializeParams() const
{
    std::ostringstream oss;
    oss << resistance;
    return oss.str();
}

void Resistor::deserializeParams(const std::string& params)
{
    std::istringstream iss(params);
    double r = resistance;
    if (iss >> r) setResistance(r);
}

void Resistor::render(SDL_Renderer* renderer, const Camera& camera)
{
    static const std::vector<SDL_FPoint> localPoints = {
        { -50.0f,   0.0f },
        { -30.0f,   0.0f },
        { -25.0f, -12.0f },
        { -15.0f,  12.0f },
        {  -5.0f, -12.0f },
        {   5.0f,  12.0f },
        {  15.0f, -12.0f },
        {  25.0f,  12.0f },
        {  30.0f,   0.0f },
        {  50.0f,   0.0f }
    };

    if (selected)
        SDL_SetRenderDrawColor(renderer, 255, 85, 85, 255);
    else
        SDL_SetRenderDrawColor(renderer, 220, 220, 220, 255);

    for (size_t i = 0; i < localPoints.size() - 1; ++i)
    {
        drawLocalLine(renderer, camera,
                      localPoints[i].x, localPoints[i].y,
                      localPoints[i + 1].x, localPoints[i + 1].y);
    }

    drawPinsAndLabels(renderer, camera);
}
