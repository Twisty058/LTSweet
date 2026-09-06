#ifndef CAPACITOR_H
#define CAPACITOR_H

#include "component.h"

class Capacitor : public Component
{
public:
    Capacitor(const std::string& name = "C1", float x = 0.0f, float y = 0.0f, double capacity = 1000.0);

    void render(SDL_Renderer* renderer, const Camera& camera) override;

    double getCapacity() const { return capacity; }
    void setCapacity(double value) { capacity = value; }

private:
    double capacity; // Resistance value in Ohms
};

#endif //CAPACITOR_H