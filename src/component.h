#ifndef COMPONENT_H
#define COMPONENT_H

#include <SDL3/SDL.h>
#include <string>
#include <vector>
#include "camera.h"

// Represents a physical terminal/connection point on a component
struct Pin
{
    std::string name;   // e.g., "1", "2", "ANODE", "CATHODE"
    float relX;         // Offset X relative to component origin in world units
    float relY;         // Offset Y relative to component origin in world units
    int nodeId;         // Associated electrical node (-1 if unconnected)

    Pin(const std::string& name, float relX, float relY)
        : name(name), relX(relX), relY(relY), nodeId(-1) {}
};

enum class Rotation
{
    DEG_0 = 0,
    DEG_90 = 90,
    DEG_180 = 180,
    DEG_270 = 270
};

class Component
{
public:

    Component(const std::string& name, float x = 0.0f, float y = 0.0f);
    virtual ~Component() = default;

    // Pure virtual rendering call — implemented by specific components
    virtual void render(SDL_Renderer* renderer, const Camera& camera) = 0;
    // Checks if a world coordinate (worldX, worldY) falls within the component's bounds
    virtual bool containsPoint(float worldX, float worldY) const;

    // Position and Orientation
    float getX() const { return posX; }
    float getY() const { return posY; }
    void setPosition(float x, float y) { posX = x; posY = y; }

    Rotation getRotation() const { return rotation; }
    void rotateClockwise();

    // Selection handling
    bool isSelected() const { return selected; }
    void setSelected(bool sel) { selected = sel; }

    // Pins / Terminals
    const std::vector<Pin>& getPins() const { return pins; }
    
    // World coordinates of a specific pin after applying rotation
    void getPinWorldPosition(size_t pinIndex, float& worldX, float& worldY) const;

    const std::string& getName() const { return name; }
    void setName(const std::string& newName) { name = newName; }

protected:
    std::string name;
    float posX;
    float posY;
    Rotation rotation;
    bool selected;
    std::vector<Pin> pins;
};

#endif // COMPONENT_H