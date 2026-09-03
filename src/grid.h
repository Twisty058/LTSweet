#ifndef GRID_H
#define GRID_H

#include <SDL3/SDL.h>
#include "camera.h"

class Grid
{
public:
    Grid(float baseSpacing = 25.0f);

    void render(SDL_Renderer* renderer, int windowWidth, int windowHeight, const Camera& camera);
    
    float getSpacing() const { return baseSpacing; }

private:
    float baseSpacing;
};

#endif // GRID_H