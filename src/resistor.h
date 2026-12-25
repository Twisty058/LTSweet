#ifndef RESISTOR_H
#define RESISTOR_H

#include "component.h"

class Resistor : public Component
{
public:
    Resistor(const std::string& name = "R1", float x = 0.0f, float y = 0.0f, double resistance = 1000.0);

    ComponentType getType() const override { return ComponentType::Resistor; }
    std::string getValueLabel() const override { return formatEngineering(resistance, "Ohm"); }

    void render(SDL_Renderer* renderer, const Camera& camera) override;

    std::string serializeParams() const override;
    void deserializeParams(const std::string& params) override;

    double getResistance() const { return resistance; }
    void setResistance(double value) { resistance = (value > 1e-6) ? value : 1e-6; }

private:
    double resistance; // Resistance value in Ohms
};

#endif // RESISTOR_H
