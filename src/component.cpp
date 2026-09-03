#include "component.h"
#include <cmath>

Component::Component(const std::string& name, float x, float y)
    : name(name)
    , posX(x)
    , posY(y)
    , rotation(Rotation::DEG_0)
    , selected(false)
{
}

void Component::rotateClockwise()
{
    switch (rotation)
    {
    case Rotation::DEG_0:   rotation = Rotation::DEG_90; break;
    case Rotation::DEG_90:  rotation = Rotation::DEG_180; break;
    case Rotation::DEG_180: rotation = Rotation::DEG_270; break;
    case Rotation::DEG_270: rotation = Rotation::DEG_0; break;
    }
}
// Add to src/component.cpp:

bool Component::containsPoint(float worldX, float worldY) const
{
    // Simple bounding box check (+/- 50 units around center)
    // Works well for 100-unit wide resistors
    float halfWidth = 50.0f;
    float halfHeight = 25.0f;

    // Adjust box orientation based on rotation
    if (rotation == Rotation::DEG_90 || rotation == Rotation::DEG_270)
    {
        std::swap(halfWidth, halfHeight);
    }

    return (worldX >= posX - halfWidth && worldX <= posX + halfWidth &&
            worldY >= posY - halfHeight && worldY <= posY + halfHeight);
}

void Component::getPinWorldPosition(size_t pinIndex, float& worldX, float& worldY) const
{
    if (pinIndex >= pins.size())
    {
        worldX = posX;
        worldY = posY;
        return;
    }

    const Pin& pin = pins[pinIndex];
    float rx = pin.relX;
    float ry = pin.relY;

    // Transform relative pin offset based on component rotation
    switch (rotation)
    {
    case Rotation::DEG_0:
        worldX = posX + rx;
        worldY = posY + ry;
        break;
    case Rotation::DEG_90:
        worldX = posX - ry;
        worldY = posY + rx;
        break;
    case Rotation::DEG_180:
        worldX = posX - rx;
        worldY = posY - ry;
        break;
    case Rotation::DEG_270:
        worldX = posX + ry;
        worldY = posY - rx;
        break;
    }
}