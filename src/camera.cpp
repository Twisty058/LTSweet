#include "camera.h"
#include <algorithm>

Camera::Camera()
    : offsetX(0.0f)
    , offsetY(0.0f)
    , zoom(1.0f)
    , minZoom(0.2f)
    , maxZoom(5.0f)
    , isPanning(false)
    , lastMouseX(0.0f)
    , lastMouseY(0.0f)
{
}

void Camera::screenToWorld(float screenX, float screenY, float& worldX, float& worldY) const
{
    worldX = (screenX - offsetX) / zoom;
    worldY = (screenY - offsetY) / zoom;
}

void Camera::worldToScreen(float worldX, float worldY, float& screenX, float& screenY) const
{
    screenX = (worldX * zoom) + offsetX;
    screenY = (worldY * zoom) + offsetY;
}

void Camera::startPan(float startX, float startY)
{
    isPanning = true;
    lastMouseX = startX;
    lastMouseY = startY;
}

void Camera::updatePan(float currentX, float currentY)
{
    if (!isPanning) return;

    float dx = currentX - lastMouseX;
    float dy = currentY - lastMouseY;

    offsetX += dx;
    offsetY += dy;

    lastMouseX = currentX;
    lastMouseY = currentY;
}

void Camera::endPan()
{
    isPanning = false;
}

void Camera::zoomAt(float mouseX, float mouseY, float delta)
{
    // Store world position before zoom
    float worldXBefore, worldYBefore;
    screenToWorld(mouseX, mouseY, worldXBefore, worldYBefore);

    // Apply zoom step
    float zoomFactor = (delta > 0) ? 1.15f : 0.85f;
    zoom = std::clamp(zoom * zoomFactor, minZoom, maxZoom);

    // Get screen position after applying new zoom
    float newScreenX, newScreenY;
    worldToScreen(worldXBefore, worldYBefore, newScreenX, newScreenY);

    // Adjust camera offset so world position stays pinned under the mouse cursor
    offsetX += (mouseX - newScreenX);
    offsetY += (mouseY - newScreenY);
}