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
#include "wire.h" // <--- Include wire header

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

    bool running;

    SDL_Window* window;
    SDL_Renderer* renderer;

    Grid grid;
    Camera camera;

    // Component handling
    std::vector<std::unique_ptr<Component>> components;
    Component* selectedComponent = nullptr;
    bool isDraggingComponent = false;
    float dragOffsetX = 0.0f;
    float dragOffsetY = 0.0f;

    // Wire handling
    std::vector<Wire> wires;
    bool isDrawingWire = false;
    bool isWireStartSet = false;
    Wire currentWire;
};

#endif // LTSWEET_H