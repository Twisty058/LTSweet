#include "grid.h"
#include <cmath>

Grid::Grid(float baseSpacing)
    : baseSpacing(baseSpacing)
{
}

void Grid::render(SDL_Renderer* renderer, int windowWidth, int windowHeight, const Camera& camera)
{
    // Dark background
    SDL_SetRenderDrawColor(renderer, 25, 25, 25, 255);
    SDL_RenderClear(renderer);

    // Calculate grid spacing based on zoom level
    float effectiveSpacing = baseSpacing * camera.zoom;

    // Find visible world bounds
    float minWorldX, minWorldY, maxWorldX, maxWorldY;
    camera.screenToWorld(0, 0, minWorldX, minWorldY);
    camera.screenToWorld((float)windowWidth, (float)windowHeight, maxWorldX, maxWorldY);

    // Align grid lines to integer boundaries
    int startX = (int)std::floor(minWorldX / baseSpacing);
    int endX   = (int)std::ceil(maxWorldX / baseSpacing);
    int startY = (int)std::floor(minWorldY / baseSpacing);
    int endY   = (int)std::ceil(maxWorldY / baseSpacing);

    // Draw grid lines
    SDL_SetRenderDrawColor(renderer, 45, 45, 45, 255);

    // Vertical lines
    for (int i = startX; i <= endX; ++i)
    {
        float worldX = i * baseSpacing;
        float screenX, unusedY;
        camera.worldToScreen(worldX, 0, screenX, unusedY);
        SDL_RenderLine(renderer, screenX, 0.0f, screenX, (float)windowHeight);
    }

    // Horizontal lines
    for (int j = startY; j <= endY; ++j)
    {
        float worldY = j * baseSpacing;
        float unusedX, screenY;
        camera.worldToScreen(0, worldY, unusedX, screenY);
        SDL_RenderLine(renderer, 0.0f, screenY, (float)windowWidth, screenY);
    }

    // Draw origin axes (X/Y axis at 0,0) with a slightly brighter color
    SDL_SetRenderDrawColor(renderer, 80, 80, 100, 255);
    float originX, originY;
    camera.worldToScreen(0.0f, 0.0f, originX, originY);
    
    SDL_RenderLine(renderer, originX, 0.0f, originX, (float)windowHeight);
    SDL_RenderLine(renderer, 0.0f, originY, (float)windowWidth, originY);
}