#include "resistor.h"
#include <vector>

Resistor::Resistor(const std::string& name, float x, float y, double resistance)
    : Component(name, x, y)
    , resistance(resistance)
{
    // A standard resistor spanning 100 world units total (-50 to +50 on X-axis)
    // Terminal 1 at left (-50, 0), Terminal 2 at right (+50, 0)
    pins.emplace_back("1", -50.0f, 0.0f);
    pins.emplace_back("2", 50.0f, 0.0f);
}

void Resistor::render(SDL_Renderer* renderer, const Camera& camera)
{
    // Define local zig-zag geometry points in world units relative to origin (0,0)
    // Leads connect from -50 to -30 and +30 to +50
    std::vector<SDL_FPoint> localPoints = {
        { -50.0f,   0.0f }, // Left lead start
        { -30.0f,   0.0f }, // Left lead end / Zig-zag start
        { -25.0f, -12.0f }, // Peak 1
        { -15.0f,  12.0f }, // Valley 1
        {  -5.0f, -12.0f }, // Peak 2
        {   5.0f,  12.0f }, // Valley 2
        {  15.0f, -12.0f }, // Peak 3
        {  25.0f,  12.0f }, // Valley 3
        {  30.0f,   0.0f }, // Zig-zag end
        {  50.0f,   0.0f }  // Right lead end
    };

    // Color: Red if selected, cyan/white if unselected
    if (selected)
    {
        SDL_SetRenderDrawColor(renderer, 255, 85, 85, 255);
    }
    else
    {
        SDL_SetRenderDrawColor(renderer, 220, 220, 220, 255);
    }

    // Transform and render segments
    for (size_t i = 0; i < localPoints.size() - 1; ++i)
    {
        float p1x = localPoints[i].x;
        float p1y = localPoints[i].y;
        float p2x = localPoints[i + 1].x;
        float p2y = localPoints[i + 1].y;

        // Apply rotation
        float r1x = p1x, r1y = p1y, r2x = p2x, r2y = p2y;
        switch (rotation)
        {
        case Rotation::DEG_0:
            break;
        case Rotation::DEG_90:
            r1x = -p1y; r1y = p1x;
            r2x = -p2y; r2y = p2x;
            break;
        case Rotation::DEG_180:
            r1x = -p1x; r1y = -p1y;
            r2x = -p2x; r2y = -p2y;
            break;
        case Rotation::DEG_270:
            r1x = p1y; r1y = -p1x;
            r2x = p2y; r2y = -p2x;
            break;
        }

        // Translate to world position
        float w1x = posX + r1x;
        float w1y = posY + r1y;
        float w2x = posX + r2x;
        float w2y = posY + r2y;

        // Convert to screen coordinates
        float s1x, s1y, s2x, s2y;
        camera.worldToScreen(w1x, w1y, s1x, s1y);
        camera.worldToScreen(w2x, w2y, s2x, s2y);

        SDL_RenderLine(renderer, s1x, s1y, s2x, s2y);
    }

    // Render Pin Terminals as small red indicator squares
    SDL_SetRenderDrawColor(renderer, 255, 50, 50, 255);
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
}