#ifndef COMPONENT_H
#define COMPONENT_H

#include <SDL3/SDL.h>
#include <string>
#include <vector>
#include "camera.h"

enum class ComponentType
{
    Resistor,
    Capacitor,
    Inductor,
    VoltageSource,
    CurrentSource,
    Diode,
    OpAmp,
    Ground
};

// Represents a physical terminal/connection point on a component
struct Pin
{
    std::string name;   // e.g., "1", "2", "ANODE", "CATHODE", "IN+", "IN-", "OUT"
    float relX;         // Offset X relative to component origin in world units
    float relY;         // Offset Y relative to component origin in world units
    int nodeId;         // Associated electrical node (-1 if unconnected, 0 = GND)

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

// Format numbers with SI engineering prefixes (e.g. 1000, "Ω" -> "1kΩ")
std::string formatEngineering(double value, const std::string& unit);
// Parse engineering strings like "10k", "1u", "4.7m", "2.2n", "1Meg"
bool parseEngineering(const std::string& text, double& outValue);

const char* componentTypeToString(ComponentType type);
bool stringToComponentType(const std::string& str, ComponentType& outType);

class Component
{
public:
    Component(const std::string& name, float x = 0.0f, float y = 0.0f);
    virtual ~Component() = default;

    virtual ComponentType getType() const = 0;
    virtual std::string getValueLabel() const = 0;

    // Pure virtual rendering call — implemented by specific components
    virtual void render(SDL_Renderer* renderer, const Camera& camera) = 0;

    // Checks if a world coordinate (worldX, worldY) falls within the component's bounds
    virtual bool containsPoint(float worldX, float worldY) const;

    // Serialization of component-specific parameters (key=value tokens separated by spaces)
    virtual std::string serializeParams() const { return ""; }
    virtual void deserializeParams(const std::string& params) { (void)params; }

    // Position and Orientation
    float getX() const { return posX; }
    float getY() const { return posY; }
    void setPosition(float x, float y) { posX = x; posY = y; }

    Rotation getRotation() const { return rotation; }
    void setRotation(Rotation r) { rotation = r; }
    void rotateClockwise();

    // Selection handling
    bool isSelected() const { return selected; }
    void setSelected(bool sel) { selected = sel; }

    // Pins / Terminals
    const std::vector<Pin>& getPins() const { return pins; }
    std::vector<Pin>& getPinsMutable() { return pins; }

    // World coordinates of a specific pin after applying rotation
    void getPinWorldPosition(size_t pinIndex, float& worldX, float& worldY) const;

    const std::string& getName() const { return name; }
    void setName(const std::string& newName) { name = newName; }

    // Simulated branch current (populated by solver for DC / last transient step)
    double lastCurrent = 0.0;

protected:
    void transformLocalToWorld(float lx, float ly, float& wx, float& wy) const;
    void drawLocalLine(SDL_Renderer* renderer, const Camera& camera,
                       float x1, float y1, float x2, float y2) const;
    void drawLocalCircle(SDL_Renderer* renderer, const Camera& camera,
                         float cx, float cy, float radius, int segments = 24) const;
    void drawPinsAndLabels(SDL_Renderer* renderer, const Camera& camera) const;

    std::string name;
    float posX;
    float posY;
    Rotation rotation;
    bool selected;
    std::vector<Pin> pins;
};

#endif // COMPONENT_H
