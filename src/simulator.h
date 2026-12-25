#ifndef SIMULATOR_H
#define SIMULATOR_H

#include <vector>
#include <string>
#include <map>
#include <memory>
#include "component.h"
#include "wire.h"

struct JunctionDot
{
    float x;
    float y;
};

struct SimulationSettings
{
    double stopTime = 0.01;     // 10 ms default
    double timeStep = 0.00005;  // 50 us default (200 points)
    bool runTransient = true;   // If false, DC operating point only
};

struct SimulationResult
{
    bool success = false;
    std::string statusMessage;

    int numNodes = 0; // Excluding ground (node 0)
    bool hasGround = false;

    // DC Operating Point
    std::vector<double> dcNodeVoltages; // index = nodeId (0 is always 0.0V)
    std::map<std::string, double> dcComponentCurrents;

    // Transient Analysis
    std::vector<double> time;
    std::map<int, std::vector<double>> nodeWaveforms; // nodeId -> V(t)
    std::map<std::string, std::vector<double>> currentWaveforms; // comp name -> I(t)

    // Detected electrical junctions for rendering
    std::vector<JunctionDot> junctions;
};

class CircuitSimulator
{
public:
    // Extracts electrical nodes from components + wires and writes pin.nodeId & wire.nodeId.
    // Returns number of non-ground nodes (0 if no ground is present or no nodes).
    static int extractNetlist(std::vector<std::unique_ptr<Component>>& components,
                              std::vector<Wire>& wires,
                              bool& outHasGround,
                              std::vector<JunctionDot>& outJunctions);

    // Runs DC operating point + optional Transient analysis
    static SimulationResult simulate(std::vector<std::unique_ptr<Component>>& components,
                                     std::vector<Wire>& wires,
                                     const SimulationSettings& settings);
};

#endif // SIMULATOR_H
