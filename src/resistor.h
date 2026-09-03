#ifndef RESISTOR_H
#define RESISTOR_H

#include "component.h"

class Resistor : public Component
{
public:
    Resistor(const std::string& name = "R1", float x = 0.0f, float y = 0.0f, double resistance = 1000.0);

    void render(SDL_Renderer* renderer, const Camera& camera) override;

    double getResistance() const { return resistance; }
    void setResistance(double value) { resistance = value; }

private:
    double resistance; // Resistance value in Ohms
};

#endif // RESISTOR_H