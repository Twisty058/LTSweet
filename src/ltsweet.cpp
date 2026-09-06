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

    // Add test components to the world canvas
    auto r1 = std::make_unique<Resistor>("R1", 0.0f, 0.0f, 1000.0);
    
    auto r2 = std::make_unique<Resistor>("R2", 150.0f, 100.0f, 2200.0);
    r2->rotateClockwise(); // Test rotation (90 degrees)
    // Im gonna see if the capacitor i added works
    auto c1=std::make_unique<Capacitor>("C1", 300.0f, 200.0f, 2200.0);

    components.push_back(std::move(c1));
    components.push_back(std::move(r1));
    components.push_back(std::move(r2));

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
        // Key down events (e.g., 'R' for rotate)
        else if (event.type == SDL_EVENT_KEY_DOWN)
        {
            if (event.key.key == SDLK_ESCAPE)
            {
                running = false;
            }
            else if (event.key.key == SDLK_R)
            {
                // Rotate currently selected component
                if (selectedComponent != nullptr)
                {
                    selectedComponent->rotateClockwise();
                }
            }
        }
        // Mouse Button Down
        else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN)
        {
            float mouseX = event.button.x;
            float mouseY = event.button.y;

            // Left Click -> Select / Drag Component
            if (event.button.button == SDL_BUTTON_LEFT)
            {
                float worldX, worldY;
                camera.screenToWorld(mouseX, mouseY, worldX, worldY);

                Component* hit = nullptr;
                // Deselect current
                if (selectedComponent)
                {
                    selectedComponent->setSelected(false);
                    selectedComponent = nullptr;
                }

                // Check hit testing in reverse render order (top-most first)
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
                    // Left click on empty space -> Pan camera
                    camera.startPan(mouseX, mouseY);
                }
            }
            // Right Click or Middle Click -> Always Pan Camera
            else if (event.button.button == SDL_BUTTON_RIGHT || event.button.button == SDL_BUTTON_MIDDLE)
            {
                camera.startPan(mouseX, mouseY);
            }
        }
        // Mouse Button Up
        else if (event.type == SDL_EVENT_MOUSE_BUTTON_UP)
        {
            if (event.button.button == SDL_BUTTON_LEFT)
            {
                isDraggingComponent = false;
            }
            camera.endPan();
        }
        // Mouse Motion
        else if (event.type == SDL_EVENT_MOUSE_MOTION)
        {
            float mouseX = event.motion.x;
            float mouseY = event.motion.y;

            if (isDraggingComponent && selectedComponent != nullptr)
            {
                float worldX, worldY;
                camera.screenToWorld(mouseX, mouseY, worldX, worldY);

                // Grid Snapping (snap component origin to 25-unit grid steps)
                float gridSpacing = grid.getSpacing(); // Make sure getSpacing() returns float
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
        // Mouse Wheel Zooming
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

    // 1. Draw Grid Background
    grid.render(renderer, width, height, camera);

    // 2. Draw Circuit Components
    for (const auto& comp : components)
    {
        comp->render(renderer, camera);
    }

    SDL_RenderPresent(renderer);
}

void LTSweet::cleanup()
{
    components.clear();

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