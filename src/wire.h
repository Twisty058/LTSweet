#ifndef WIRE_H
#define WIRE_H

#include <SDL3/SDL.h>
#include <vector>
#include "camera.h"

struct Point2D
{
    float x;
    float y;

    Point2D(float x = 0.0f, float y = 0.0f) : x(x), y(y) {}
};

class Wire
{
public:
    Wire(float startX = 0.0f, float startY = 0.0f, float endX = 0.0f, float endY = 0.0f);

    void setStart(float x, float y) { start.x = x; start.y = y; }
    void setEnd(float x, float y) { end.x = x; end.y = y; }

    Point2D getStart() const { return start; }
    Point2D getEnd() const { return end; }

    // Renders the orthogonal wire line segments
    void render(SDL_Renderer* renderer, const Camera& camera) const;

    // Hit testing to select wires
    bool containsPoint(float worldX, float worldY, float tolerance = 8.0f) const;

    bool isSelected() const { return selected; }
    void setSelected(bool sel) { selected = sel; }

    // Associated electrical node ID (-1 = unassigned)
    int nodeId;

    // If true, this wire jumps over other wires and will not form T-junctions
    bool noJunction = false;

private:
    Point2D start;
    Point2D end;
    bool selected;
};

#endif // WIRE_H