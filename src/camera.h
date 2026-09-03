#ifndef CAMERA_H
#define CAMERA_H

#include <SDL3/SDL.h>

class Camera
{
public:
    Camera();

    // Pan state
    float offsetX;
    float offsetY;

    // Zoom state
    float zoom;
    float minZoom;
    float maxZoom;

    // Pan tracking
    bool isPanning;
    float lastMouseX;
    float lastMouseY;

    // Coordinate conversions
    void screenToWorld(float screenX, float screenY, float& worldX, float& worldY) const;
    void worldToScreen(float worldX, float worldY, float& screenX, float& screenY) const;

    // Camera actions
    void startPan(float startX, float startY);
    void updatePan(float currentX, float currentY);
    void endPan();
    void zoomAt(float mouseX, float mouseY, float delta);
};

#endif // CAMERA_H