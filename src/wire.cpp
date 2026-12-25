#include "wire.h"
#include <cmath>
#include <algorithm>

Wire::Wire(float startX, float startY, float endX, float endY)
    : start(startX, startY)
    , end(endX, endY)
    , selected(false)
    , nodeId(-1)
{
}

void Wire::render(SDL_Renderer* renderer, const Camera& camera) const
{
    // Highlighting color: Red if selected, Teal-Cyan if jump-over (noJunction), Bright Green if normal
    if (selected)
    {
        SDL_SetRenderDrawColor(renderer, 255, 85, 85, 255);
    }
    else if (noJunction)
    {
        SDL_SetRenderDrawColor(renderer, 60, 215, 210, 255);
    }
    else
    {
        SDL_SetRenderDrawColor(renderer, 0, 200, 100, 255); // LTspice style wire green
    }

    // Manhattan Routing (Horizontal first, then Vertical)
    // Corner point: (end.x, start.y)
    Point2D corner(end.x, start.y);

    // Convert start, corner, end to screen coordinates
    float s1x, s1y, scx, scy, s2x, s2y;
    camera.worldToScreen(start.x, start.y, s1x, s1y);
    camera.worldToScreen(corner.x, corner.y, scx, scy);
    camera.worldToScreen(end.x, end.y, s2x, s2y);

    // Segment 1: Horizontal from Start -> Corner
    SDL_RenderLine(renderer, s1x, s1y, scx, scy);

    // Segment 2: Vertical from Corner -> End
    SDL_RenderLine(renderer, scx, scy, s2x, s2y);
}

bool Wire::containsPoint(float worldX, float worldY, float tolerance) const
{
    Point2D corner(end.x, start.y);

    // Distance to horizontal segment (start -> corner)
    float minX = std::min(start.x, corner.x);
    float maxX = std::max(start.x, corner.x);
    if (worldX >= minX - tolerance && worldX <= maxX + tolerance)
    {
        if (std::abs(worldY - start.y) <= tolerance)
            return true;
    }

    // Distance to vertical segment (corner -> end)
    float minY = std::min(corner.y, end.y);
    float maxY = std::max(corner.y, end.y);
    if (worldY >= minY - tolerance && worldY <= maxY + tolerance)
    {
        if (std::abs(worldX - end.x) <= tolerance)
            return true;
    }

    return false;
}