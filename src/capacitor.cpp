#include "capacitor.h"
#include <vector>

Capacitor::Capacitor(const std::string& name, float x, float y, double capacity)
    : Component(name, x, y)
    , capacity(capacity)
{
    // A standard resistor spanning 100 world units total (-50 to +50 on X-axis)
    // Terminal 1 at left (-50, 0), Terminal 2 at right (+50, 0)
    pins.emplace_back("1", -50.0f, 0.0f);
    pins.emplace_back("2", 50.0f, 0.0f);
}
void Capacitor::render(SDL_Renderer* renderer, const Camera& camera)
{
    // Define local schematic geometry in world units relative to component origin (0,0).
    // Total component length = 100 units (-50 to +50).
    // Plate gap is 12 units wide (-6 to +6).
    // Plate height is 40 units (-20 to +20).

    // 1. Terminal Leads (horizontal line segments in local space)
    struct Segment {
        SDL_FPoint p1;
        SDL_FPoint p2;
    };

    std::vector<Segment> localSegments = {
        // Left lead (from terminal pin to left plate)
        { { -50.0f,  0.0f }, { -6.0f,  0.0f } },
        // Right lead (from right plate to terminal pin)
        { {   6.0f,  0.0f }, { 50.0f,  0.0f } },
        // Left capacitor plate (vertical line)
        { {  -6.0f, -20.0f }, { -6.0f, 20.0f } },
        // Right capacitor plate (vertical line)
        { {   6.0f, -20.0f }, {  6.0f, 20.0f } }
    };

    // Color selection matching component state
    if (selected)
    {
        SDL_SetRenderDrawColor(renderer, 255, 85, 85, 255); // Highlight red when selected
    }
    else
    {
        SDL_SetRenderDrawColor(renderer, 220, 220, 220, 255); // Off-white/cyan when unselected
    }

    // Transform and render body line segments
    for (const auto& seg : localSegments)
    {
        float p1x = seg.p1.x, p1y = seg.p1.y;
        float p2x = seg.p2.x, p2y = seg.p2.y;

        // Step 1: Apply local 2D rotation matrix (standard 90-degree increments)
        float r1x = p1x, r1y = p1y;
        float r2x = p2x, r2y = p2y;

        switch (rotation)
        {
        case Rotation::DEG_0:
            break;
        case Rotation::DEG_90:
            r1x = -p1y; r1y =  p1x;
            r2x = -p2y; r2y =  p2x;
            break;
        case Rotation::DEG_180:
            r1x = -p1x; r1y = -p1y;
            r2x = -p2x; r2y = -p2y;
            break;
        case Rotation::DEG_270:
            r1x =  p1y; r1y = -p1x;
            r2x =  p2y; r2y = -p2x;
            break;
        }

        // Step 2: Translate rotated points to absolute World Space coordinates
        float w1x = posX + r1x;
        float w1y = posY + r1y;
        float w2x = posX + r2x;
        float w2y = posY + r2y;

        // Step 3: Project World Space coordinates to Viewport/Screen Space via Camera
        float s1x, s1y, s2x, s2y;
        camera.worldToScreen(w1x, w1y, s1x, s1y);
        camera.worldToScreen(w2x, w2y, s2x, s2y);

        // Render line segment on screen
        SDL_RenderLine(renderer, s1x, s1y, s2x, s2y);
    }

    // Render Pin Terminals as visual square indicators
    SDL_SetRenderDrawColor(renderer, 255, 50, 50, 255);
    for (size_t i = 0; i < pins.size(); ++i)
    {
        float pinWorldX, pinWorldY;
        getPinWorldPosition(i, pinWorldX, pinWorldY);

        float pinScreenX, pinScreenY;
        camera.worldToScreen(pinWorldX, pinWorldY, pinScreenX, pinScreenY);

        // Center fixed-size screen rectangle over pin position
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