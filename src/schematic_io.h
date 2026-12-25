#ifndef SCHEMATIC_IO_H
#define SCHEMATIC_IO_H

#include <string>
#include <vector>
#include <map>
#include <memory>
#include "component.h"
#include "wire.h"
#include "simulator.h"

class SchematicIO
{
public:
    static bool saveToFile(const std::string& path,
                           const std::vector<std::unique_ptr<Component>>& components,
                           const std::vector<Wire>& wires,
                           const SimulationSettings& settings,
                           const std::map<int, std::string>& nodeNames,
                           std::string& outError);

    static bool loadFromFile(const std::string& path,
                             std::vector<std::unique_ptr<Component>>& components,
                             std::vector<Wire>& wires,
                             SimulationSettings& settings,
                             std::map<int, std::string>& nodeNames,
                             std::string& outError);
};

#endif // SCHEMATIC_IO_H
