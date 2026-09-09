#include "ltsweet.h"
#include <iostream>
#include <cmath>

LTSweet::LTSweet()
    : running(false)
    , window(nullptr)
    , renderer(nullptr)
{
}

LTSweet::~LTSweet()
{
    cleanup();
}

bool LTSweet::init()
{
    if (!SDL_Init(SDL_INIT_VIDEO))
    {
        std::cout << "SDL_Init failed: " << SDL_GetError() << std::endl;
        return false;
    }

    window = SDL_CreateWindow(
        "LTSweet",
        1000,
        700,
        SDL_WINDOW_RESIZABLE
    );

    if (window == nullptr)
    {
        std::cout << "SDL_CreateWindow failed: " << SDL_GetError() << std::endl;
        return false;
    }

    renderer = SDL_CreateRenderer(window, nullptr);

    if (renderer == nullptr)
    {
        std::cout << "SDL_CreateRenderer failed: " << SDL_GetError() << std::endl;
        return false;
    }

    // Add test components
    auto r1 = std::make_unique<Resistor>("R1", 0.0f, 0.0f, 1000.0);
    auto c1 = std::make_unique<Capacitor>("C1", 200.0f, 0.0f, 1e-6);

    components.push_back(std::move(r1));
    components.push_back(std::move(c1));

    running = true;
    return true;
}

void LTSweet::run()
{
    while (running)
    {
        processEvents();
        update();
        render();
    }
}

void LTSweet::processEvents()
{
    SDL_Event event;

    while (SDL_PollEvent(&event))
    {
        if (event.type == SDL_EVENT_QUIT)
        {
            running = false;
        }
        else if (event.type == SDL_EVENT_KEY_DOWN)
        {
            if (event.key.key == SDLK_ESCAPE)
            {
                // Cancel wire placement or quit
                if (isDrawingWire)
                {
                    isDrawingWire = false;
                    isWireStartSet = false;
                }
                else
                {
                    running = false;
                }
            }
            else if (event.key.key == SDLK_R)
            {
                if (selectedComponent != nullptr)
                {
                    selectedComponent->rotateClockwise();
                }
            }
            else if (event.key.key == SDLK_W)
            {
                // Toggle wire mode
                isDrawingWire = !isDrawingWire;
                isWireStartSet = false;
                std::cout << "Wire Mode: " << (isDrawingWire ? "ON" : "OFF") << std::endl;
            }
        }
        else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN)
        {
            float mouseX = event.button.x;
            float mouseY = event.button.y;

            if (event.button.button == SDL_BUTTON_LEFT)
            {
                float worldX, worldY;
                camera.screenToWorld(mouseX, mouseY, worldX, worldY);

                float gridSpacing = grid.getSpacing();
                float snappedX = std::round(worldX / gridSpacing) * gridSpacing;
                float snappedY = std::round(worldY / gridSpacing) * gridSpacing;

                // --- Wire Mode Branch ---
                if (isDrawingWire)
                {
                    if (!isWireStartSet)
                    {
                        // 1st Click: Lock in wire start point
                        currentWire.setStart(snappedX, snappedY);
                        currentWire.setEnd(snappedX, snappedY);
                        isWireStartSet = true;
                    }
                    else
                    {
                        // 2nd Click: Place the wire!
                        currentWire.setEnd(snappedX, snappedY);
                        wires.push_back(currentWire);

                        // Chain wire drawing: new start is the end of previous wire
                        currentWire.setStart(snappedX, snappedY);
                    }
                    continue;
                }

                // --- Component Dragging / Selection Branch ---
                Component* hit = nullptr;
                if (selectedComponent)
                {
                    selectedComponent->setSelected(false);
                    selectedComponent = nullptr;
                }

                for (auto it = components.rbegin(); it != components.rend(); ++it)
                {
                    if ((*it)->containsPoint(worldX, worldY))
                    {
                        hit = it->get();
                        break;
                    }
                }

                if (hit != nullptr)
                {
                    selectedComponent = hit;
                    selectedComponent->setSelected(true);
                    isDraggingComponent = true;
                    dragOffsetX = worldX - selectedComponent->getX();
                    dragOffsetY = worldY - selectedComponent->getY();
                }
                else
                {
                    camera.startPan(mouseX, mouseY);
                }
            }
            else if (event.button.button == SDL_BUTTON_RIGHT || event.button.button == SDL_BUTTON_MIDDLE)
            {
                // Right click cancels active wire drawing
                if (isDrawingWire && isWireStartSet)
                {
                    isWireStartSet = false;
                }
                else
                {
                    camera.startPan(mouseX, mouseY);
                }
            }
        }
        else if (event.type == SDL_EVENT_MOUSE_BUTTON_UP)
        {
            if (event.button.button == SDL_BUTTON_LEFT)
            {
                isDraggingComponent = false;
            }
            camera.endPan();
        }
        else if (event.type == SDL_EVENT_MOUSE_MOTION)
        {
            float mouseX = event.motion.x;
            float mouseY = event.motion.y;

            if (isDrawingWire && isWireStartSet)
            {
                float worldX, worldY;
                camera.screenToWorld(mouseX, mouseY, worldX, worldY);

                float gridSpacing = grid.getSpacing();
                float snappedX = std::round(worldX / gridSpacing) * gridSpacing;
                float snappedY = std::round(worldY / gridSpacing) * gridSpacing;

                currentWire.setEnd(snappedX, snappedY);
            }
            else if (isDraggingComponent && selectedComponent != nullptr)
            {
                float worldX, worldY;
                camera.screenToWorld(mouseX, mouseY, worldX, worldY);

                float gridSpacing = grid.getSpacing();
                float targetX = worldX - dragOffsetX;
                float targetY = worldY - dragOffsetY;

                float snappedX = std::round(targetX / gridSpacing) * gridSpacing;
                float snappedY = std::round(targetY / gridSpacing) * gridSpacing;

                selectedComponent->setPosition(snappedX, snappedY);
            }
            else if (camera.isPanning)
            {
                camera.updatePan(mouseX, mouseY);
            }
        }
        else if (event.type == SDL_EVENT_MOUSE_WHEEL)
        {
            float mouseX, mouseY;
            SDL_GetMouseState(&mouseX, &mouseY);
            camera.zoomAt(mouseX, mouseY, event.wheel.y);
        }
    }
}

void LTSweet::update()
{
}

void LTSweet::render()
{
    int width = 0;
    int height = 0;
    SDL_GetWindowSize(window, &width, &height);

    // 1. Draw Background Grid
    grid.render(renderer, width, height, camera);

    // 2. Draw Permanent Wires
    for (const auto& wire : wires)
    {
        wire.render(renderer, camera);
    }

    // 3. Draw Preview Wire (if currently routing a wire)
    if (isDrawingWire && isWireStartSet)
    {
        currentWire.render(renderer, camera);
    }

    // 4. Draw Components
    for (const auto& comp : components)
    {
        comp->render(renderer, camera);
    }

    SDL_RenderPresent(renderer);
}

void LTSweet::cleanup()
{
    components.clear();
    wires.clear();

    if (renderer != nullptr)
    {
        SDL_DestroyRenderer(renderer);
        renderer = nullptr;
    }

    if (window != nullptr)
    {
        SDL_DestroyWindow(window);
        window = nullptr;
    }

    SDL_Quit();
}