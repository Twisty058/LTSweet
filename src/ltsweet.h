#ifndef LTSWEET_H
#define LTSWEET_H

#include <SDL3/SDL.h>
#include <vector>
#include <memory>
#include "grid.h"
#include "camera.h"
#include "component.h"
#include "resistor.h"
#include "capacitor.h"


class LTSweet
{
public:
    LTSweet();
    ~LTSweet();

    bool init();
    void run();

private:
    
    void processEvents();
    void update();
    void render();
    void cleanup();
    // Add to src/ltsweet.h private section:

    Component* selectedComponent = nullptr;
    bool isDraggingComponent = false;
    float dragOffsetX = 0.0f;
    float dragOffsetY = 0.0f;

    bool running;

    SDL_Window* window;
    SDL_Renderer* renderer;

    Grid grid;
    Camera camera;

    // Component container
    std::vector<std::unique_ptr<Component>> components;
};

#endif // LTSWEET_H