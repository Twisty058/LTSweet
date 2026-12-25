#include "capacitor.h"
#include <sstream>

Capacitor::Capacitor(const std::string& name, float x, float y, double capacity)
    : Component(name, x, y)
    , capacity(capacity)
{
    pins.emplace_back("1", -50.0f, 0.0f);
    pins.emplace_back("2", 50.0f, 0.0f);
}

std::string Capacitor::serializeParams() const
{
    std::ostringstream oss;
    oss << capacity;
    return oss.str();
}

void Capacitor::deserializeParams(const std::string& params)
{
    std::istringstream iss(params);
    double c = capacity;
    if (iss >> c) setCapacity(c);
}

void Capacitor::render(SDL_Renderer* renderer, const Camera& camera)
{
    if (selected)
        SDL_SetRenderDrawColor(renderer, 255, 85, 85, 255);
    else
        SDL_SetRenderDrawColor(renderer, 220, 220, 220, 255);

    drawLocalLine(renderer, camera, -50.0f, 0.0f, -6.0f, 0.0f);
    drawLocalLine(renderer, camera,   6.0f, 0.0f, 50.0f, 0.0f);
    drawLocalLine(renderer, camera,  -6.0f, -20.0f, -6.0f, 20.0f);
    drawLocalLine(renderer, camera,   6.0f, -20.0f,  6.0f, 20.0f);

    drawPinsAndLabels(renderer, camera);
}
