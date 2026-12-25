#ifndef CAPACITOR_H
#define CAPACITOR_H

#include "component.h"

class Capacitor : public Component
{
public:
    Capacitor(const std::string& name = "C1", float x = 0.0f, float y = 0.0f, double capacity = 1e-6);

    ComponentType getType() const override { return ComponentType::Capacitor; }
    std::string getValueLabel() const override { return formatEngineering(capacity, "F"); }

    void render(SDL_Renderer* renderer, const Camera& camera) override;

    std::string serializeParams() const override;
    void deserializeParams(const std::string& params) override;

    double getCapacity() const { return capacity; }
    void setCapacity(double value) { capacity = (value > 1e-15) ? value : 1e-15; }

private:
    double capacity; // Capacitance value in Farads
};

#endif // CAPACITOR_H
