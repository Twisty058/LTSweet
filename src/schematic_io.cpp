#include "schematic_io.h"
#include "extra_components.h"
#include <fstream>
#include <sstream>

bool SchematicIO::saveToFile(const std::string& path,
                             const std::vector<std::unique_ptr<Component>>& components,
                             const std::vector<Wire>& wires,
                             const SimulationSettings& settings,
                             const std::map<int, std::string>& nodeNames,
                             std::string& outError)
{
    std::ofstream out(path);
    if (!out.is_open())
    {
        outError = "Could not open file for writing: " + path;
        return false;
    }

    out << "LTSWEET 2\n";
    out << "SIM " << settings.stopTime << " " << settings.timeStep << " " << (settings.runTransient ? 1 : 0) << "\n";

    for (const auto& kv : nodeNames)
    {
        if (kv.first > 0 && !kv.second.empty())
        {
            out << "NODE " << kv.first << " " << kv.second << "\n";
        }
    }

    for (const auto& c : components)
    {
        out << "COMP "
            << componentTypeToString(c->getType()) << " "
            << c->getName() << " "
            << c->getX() << " "
            << c->getY() << " "
            << static_cast<int>(c->getRotation());
        std::string params = c->serializeParams();
        if (!params.empty())
            out << " " << params;
        out << "\n";
    }

    for (const auto& w : wires)
    {
        Point2D s = w.getStart();
        Point2D e = w.getEnd();
        out << "WIRE " << s.x << " " << s.y << " " << e.x << " " << e.y;
        if (w.noJunction) out << " 1";
        out << "\n";
    }

    return true;
}

bool SchematicIO::loadFromFile(const std::string& path,
                               std::vector<std::unique_ptr<Component>>& components,
                               std::vector<Wire>& wires,
                               SimulationSettings& settings,
                               std::map<int, std::string>& nodeNames,
                               std::string& outError)
{
    std::ifstream in(path);
    if (!in.is_open())
    {
        outError = "Could not open file for reading: " + path;
        return false;
    }

    std::vector<std::unique_ptr<Component>> newComps;
    std::vector<Wire> newWires;
    SimulationSettings newSettings = settings;
    std::map<int, std::string> newNodeNames;

    std::string line;
    while (std::getline(in, line))
    {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream iss(line);
        std::string tag;
        iss >> tag;

        if (tag == "LTSWEET")
        {
            continue;
        }
        else if (tag == "SIM")
        {
            int runTr = 1;
            iss >> newSettings.stopTime >> newSettings.timeStep >> runTr;
            newSettings.runTransient = (runTr != 0);
        }
        else if (tag == "NODE")
        {
            int id = 0;
            std::string nName;
            if (iss >> id >> nName)
            {
                if (id > 0 && !nName.empty())
                    newNodeNames[id] = nName;
            }
        }
        else if (tag == "COMP")
        {
            std::string typeStr, name;
            float x = 0.0f, y = 0.0f;
            int rot = 0;
            if (!(iss >> typeStr >> name >> x >> y >> rot)) continue;

            ComponentType type;
            if (!stringToComponentType(typeStr, type)) continue;

            auto comp = createComponentByType(type, name, x, y);
            if (!comp) continue;

            switch (rot)
            {
            case 90:  comp->setRotation(Rotation::DEG_90); break;
            case 180: comp->setRotation(Rotation::DEG_180); break;
            case 270: comp->setRotation(Rotation::DEG_270); break;
            default:  comp->setRotation(Rotation::DEG_0); break;
            }

            std::string rest;
            std::getline(iss, rest);
            if (!rest.empty())
                comp->deserializeParams(rest);

            newComps.push_back(std::move(comp));
        }
        else if (tag == "WIRE")
        {
            float sx, sy, ex, ey;
            if (iss >> sx >> sy >> ex >> ey)
            {
                Wire w(sx, sy, ex, ey);
                int nj = 0;
                if (iss >> nj) w.noJunction = (nj != 0);
                newWires.push_back(w);
            }
        }
    }

    components = std::move(newComps);
    wires = std::move(newWires);
    settings = newSettings;
    nodeNames = std::move(newNodeNames);
    return true;
}
