#include "simulator.h"
#include "resistor.h"
#include "capacitor.h"
#include "extra_components.h"
#include <cmath>
#include <algorithm>
#include <numeric>
#include <sstream>

namespace
{
    // Disjoint Set Union (Union-Find)
    struct DSU
    {
        std::vector<int> parent;
        explicit DSU(int n) : parent(n)
        {
            std::iota(parent.begin(), parent.end(), 0);
        }
        int find(int a)
        {
            while (parent[a] != a)
            {
                parent[a] = parent[parent[a]];
                a = parent[a];
            }
            return a;
        }
        void unite(int a, int b)
        {
            a = find(a);
            b = find(b);
            if (a != b) parent[b] = a;
        }
    };

    inline bool nearPoint(float x1, float y1, float x2, float y2, float eps = 2.0f)
    {
        float dx = x1 - x2;
        float dy = y1 - y2;
        return (dx * dx + dy * dy) <= (eps * eps);
    }

    inline bool pointOnSegment(float px, float py, float x1, float y1, float x2, float y2, float eps = 2.0f)
    {
        float minX = std::min(x1, x2) - eps;
        float maxX = std::max(x1, x2) + eps;
        float minY = std::min(y1, y2) - eps;
        float maxY = std::max(y1, y2) + eps;
        if (px < minX || px > maxX || py < minY || py > maxY) return false;

        // Manhattan segments are strictly horizontal or vertical
        if (std::abs(y1 - y2) <= eps) return std::abs(py - y1) <= eps;
        if (std::abs(x1 - x2) <= eps) return std::abs(px - x1) <= eps;
        return false;
    }

    // Gaussian elimination with partial pivoting: solves A * x = b
    bool solveLinearSystem(std::vector<std::vector<double>>& A,
                           std::vector<double>& b,
                           std::vector<double>& x)
    {
        int n = static_cast<int>(b.size());
        x.assign(n, 0.0);
        if (n == 0) return true;

        for (int col = 0; col < n; ++col)
        {
            int pivot = col;
            double maxAbs = std::abs(A[col][col]);
            for (int row = col + 1; row < n; ++row)
            {
                double val = std::abs(A[row][col]);
                if (val > maxAbs)
                {
                    maxAbs = val;
                    pivot = row;
                }
            }

            if (maxAbs < 1e-18 || !std::isfinite(maxAbs))
            {
                return false;
            }

            if (pivot != col)
            {
                std::swap(A[col], A[pivot]);
                std::swap(b[col], b[pivot]);
            }

            double diag = A[col][col];
            for (int row = col + 1; row < n; ++row)
            {
                double factor = A[row][col] / diag;
                if (factor == 0.0) continue;
                A[row][col] = 0.0;
                for (int k = col + 1; k < n; ++k)
                {
                    A[row][k] -= factor * A[col][k];
                }
                b[row] -= factor * b[col];
            }
        }

        for (int row = n - 1; row >= 0; --row)
        {
            double sum = b[row];
            for (int k = row + 1; k < n; ++k)
            {
                sum -= A[row][k] * x[k];
            }
            x[row] = sum / A[row][row];
            if (!std::isfinite(x[row])) return false;
        }

        return true;
    }

    // Add conductance G between n1 and n2 (0 = GND)
    void stampConductance(std::vector<std::vector<double>>& A, int n1, int n2, double g)
    {
        if (n1 > 0) A[n1 - 1][n1 - 1] += g;
        if (n2 > 0) A[n2 - 1][n2 - 1] += g;
        if (n1 > 0 && n2 > 0)
        {
            A[n1 - 1][n2 - 1] -= g;
            A[n2 - 1][n1 - 1] -= g;
        }
    }

    // Add current source I flowing from n1 -> n2 into RHS vector b
    void stampCurrent(std::vector<double>& b, int n1, int n2, double current)
    {
        if (n1 > 0) b[n1 - 1] -= current;
        if (n2 > 0) b[n2 - 1] += current;
    }

    // Limit diode voltage change per Newton-Raphson step (pnjlim-style)
    double limitDiodeVoltage(double vNew, double vOld, double vt, double n)
    {
        double nvt = n * vt;
        double vCrit = nvt * std::log(nvt / (std::sqrt(2.0) * 1e-12));
        if (vNew > vCrit && std::abs(vNew - vOld) > 2.0 * nvt)
        {
            if (vOld > 0.0)
            {
                double arg = (vNew - vOld) / nvt;
                if (arg > 0.0)
                    vNew = vOld + nvt * (2.0 + std::log(arg - 2.0));
                else
                    vNew = vOld - nvt * std::log(1.0 + (vOld - vNew) / nvt);
            }
            else
            {
                vNew = nvt * std::log(vNew / nvt);
            }
        }
        return std::clamp(vNew, -50.0, 2.0);
    }

    struct DiodeState
    {
        Diode* comp;
        int nA;
        int nK;
        double vd = 0.0;
    };

    struct CapState
    {
        Capacitor* comp;
        int n1;
        int n2;
        double vPrev = 0.0;
    };

    struct IndState
    {
        Inductor* comp;
        int n1;
        int n2;
        int branchIdx;
        double iPrev = 0.0;
    };

    struct VSourceState
    {
        VoltageSource* comp;
        int nPos;
        int nNeg;
        int branchIdx;
    };

    struct OpAmpState
    {
        OpAmp* comp;
        int nPos;
        int nNeg;
        int nOut;
        int branchIdx;
        int clampMode = 0; // 0 = linear, +1 = +rail, -1 = -rail
    };
}

int CircuitSimulator::extractNetlist(std::vector<std::unique_ptr<Component>>& components,
                                     std::vector<Wire>& wires,
                                     bool& outHasGround,
                                     std::vector<JunctionDot>& outJunctions)
{
    outHasGround = false;
    outJunctions.clear();

    struct NodePt
    {
        float x, y;
        bool isPin;
        bool isGround;
        size_t compIdx;
        size_t pinIdx;
        size_t wireIdx;
    };

    std::vector<NodePt> pts;

    // 1. Collect all component pins
    for (size_t ci = 0; ci < components.size(); ++ci)
    {
        bool isGnd = (components[ci]->getType() == ComponentType::Ground);
        if (isGnd) outHasGround = true;

        const auto& pins = components[ci]->getPins();
        for (size_t pi = 0; pi < pins.size(); ++pi)
        {
            float wx, wy;
            components[ci]->getPinWorldPosition(pi, wx, wy);
            pts.push_back({ wx, wy, true, isGnd, ci, pi, 0 });
        }
    }

    // 2. Collect all wire endpoints (start and end)
    for (size_t wi = 0; wi < wires.size(); ++wi)
    {
        Point2D s = wires[wi].getStart();
        Point2D e = wires[wi].getEnd();
        size_t idxS = pts.size();
        pts.push_back({ s.x, s.y, false, false, 0, 0, wi });
        size_t idxE = pts.size();
        pts.push_back({ e.x, e.y, false, false, 0, 0, wi });
        // Always unite start & end of the same wire
        (void)idxS; (void)idxE;
    }

    if (pts.empty()) return 0;

    DSU dsu(static_cast<int>(pts.size()));

    // Unite start & end of each wire
    size_t wirePtStart = 0;
    for (const auto& p : pts)
    {
        if (!p.isPin) break;
        ++wirePtStart;
    }
    for (size_t wi = 0; wi < wires.size(); ++wi)
    {
        dsu.unite(static_cast<int>(wirePtStart + wi * 2),
                  static_cast<int>(wirePtStart + wi * 2 + 1));
    }

    // 3. Unite any two points that coincide
    for (size_t i = 0; i < pts.size(); ++i)
    {
        for (size_t j = i + 1; j < pts.size(); ++j)
        {
            if (nearPoint(pts[i].x, pts[i].y, pts[j].x, pts[j].y))
            {
                dsu.unite(static_cast<int>(i), static_cast<int>(j));
            }
        }
    }

    // 4. T-junctions: unite any point lying on a wire's Manhattan segments
    std::vector<JunctionDot> tJunctions;
    for (size_t i = 0; i < pts.size(); ++i)
    {
        for (size_t wi = 0; wi < wires.size(); ++wi)
        {
            // Skip interior T-junction connection if either wire is marked noJunction (Shift jump-over wire)
            if (wires[wi].noJunction) continue;
            if (!pts[i].isPin && wires[pts[i].wireIdx].noJunction) continue;

            Point2D s = wires[wi].getStart();
            Point2D e = wires[wi].getEnd();
            Point2D c(e.x, s.y);

            bool onH = pointOnSegment(pts[i].x, pts[i].y, s.x, s.y, c.x, c.y);
            bool onV = pointOnSegment(pts[i].x, pts[i].y, c.x, c.y, e.x, e.y);
            if (onH || onV)
            {
                dsu.unite(static_cast<int>(i), static_cast<int>(wirePtStart + wi * 2));
                // If the point lies strictly in the interior of this wire (not at its endpoints), record a T-junction dot
                if (!nearPoint(pts[i].x, pts[i].y, s.x, s.y) && !nearPoint(pts[i].x, pts[i].y, e.x, e.y))
                {
                    tJunctions.push_back({ pts[i].x, pts[i].y });
                }
            }
        }
    }

    // 5. Find ground roots
    std::vector<int> groundRoots;
    for (size_t i = 0; i < pts.size(); ++i)
    {
        if (pts[i].isGround)
        {
            groundRoots.push_back(dsu.find(static_cast<int>(i)));
        }
    }

    // Map DSU root -> electrical node ID (0 = GND, 1..N = regular nodes)
    std::map<int, int> rootToNode;
    for (int gr : groundRoots) rootToNode[gr] = 0;

    int nextNodeId = 1;
    for (size_t i = 0; i < pts.size(); ++i)
    {
        int root = dsu.find(static_cast<int>(i));
        if (rootToNode.find(root) == rootToNode.end())
        {
            rootToNode[root] = nextNodeId++;
        }
    }

    // Write back node IDs to pins & wires
    for (size_t i = 0; i < pts.size(); ++i)
    {
        int nodeId = rootToNode[dsu.find(static_cast<int>(i))];
        if (pts[i].isPin)
        {
            components[pts[i].compIdx]->getPinsMutable()[pts[i].pinIdx].nodeId = nodeId;
        }
        else
        {
            wires[pts[i].wireIdx].nodeId = nodeId;
        }
    }

    // Collect visual junction dots where 3+ connections meet at the same coordinate
    std::vector<std::pair<JunctionDot, int>> buckets;
    for (const auto& p : pts)
    {
        bool found = false;
        for (auto& b : buckets)
        {
            if (nearPoint(p.x, p.y, b.first.x, b.first.y))
            {
                b.second++;
                found = true;
                break;
            }
        }
        if (!found) buckets.push_back({ { p.x, p.y }, 1 });
    }
    for (const auto& b : buckets)
    {
        if (b.second >= 3) outJunctions.push_back(b.first);
    }
    for (const auto& tj : tJunctions)
    {
        bool dup = false;
        for (const auto& existing : outJunctions)
        {
            if (nearPoint(tj.x, tj.y, existing.x, existing.y))
            {
                dup = true;
                break;
            }
        }
        if (!dup) outJunctions.push_back(tj);
    }

    return nextNodeId - 1;
}

SimulationResult CircuitSimulator::simulate(std::vector<std::unique_ptr<Component>>& components,
                                            std::vector<Wire>& wires,
                                            const SimulationSettings& settings)
{
    SimulationResult result;
    result.numNodes = extractNetlist(components, wires, result.hasGround, result.junctions);

    if (components.empty())
    {
        result.statusMessage = "No components on schematic.";
        return result;
    }

    if (!result.hasGround)
    {
        result.statusMessage = "Missing Ground (GND) reference! Place a GND component.";
        return result;
    }

    if (result.numNodes <= 0)
    {
        result.statusMessage = "All pins are connected to ground or no nodes found.";
        return result;
    }

    // Gather component lists for stamping
    std::vector<Resistor*> resistors;
    std::vector<CapState> caps;
    std::vector<IndState> inds;
    std::vector<VSourceState> vsources;
    std::vector<CurrentSource*> isources;
    std::vector<DiodeState> diodes;
    std::vector<OpAmpState> opamps;

    int branchCursor = result.numNodes;

    for (auto& up : components)
    {
        Component* c = up.get();
        const auto& pins = c->getPins();
        switch (c->getType())
        {
        case ComponentType::Resistor:
            if (pins.size() >= 2)
                resistors.push_back(static_cast<Resistor*>(c));
            break;
        case ComponentType::Capacitor:
            if (pins.size() >= 2)
                caps.push_back({ static_cast<Capacitor*>(c), pins[0].nodeId, pins[1].nodeId, 0.0 });
            break;
        case ComponentType::Inductor:
            if (pins.size() >= 2)
                inds.push_back({ static_cast<Inductor*>(c), pins[0].nodeId, pins[1].nodeId, branchCursor++, 0.0 });
            break;
        case ComponentType::VoltageSource:
            if (pins.size() >= 2)
                vsources.push_back({ static_cast<VoltageSource*>(c), pins[0].nodeId, pins[1].nodeId, branchCursor++ });
            break;
        case ComponentType::CurrentSource:
            if (pins.size() >= 2)
                isources.push_back(static_cast<CurrentSource*>(c));
            break;
        case ComponentType::Diode:
            if (pins.size() >= 2)
                diodes.push_back({ static_cast<Diode*>(c), pins[0].nodeId, pins[1].nodeId, 0.0 });
            break;
        case ComponentType::OpAmp:
            if (pins.size() >= 3)
                opamps.push_back({ static_cast<OpAmp*>(c), pins[0].nodeId, pins[1].nodeId, pins[2].nodeId, branchCursor++, 0 });
            break;
        case ComponentType::Ground:
            break;
        }
    }

    int matSize = branchCursor;
    const double gmin = 1e-12;

    // Helper lambda to solve one time point (or DC operating point) using Newton-Raphson
    auto solveStep = [&](double t, double dt, bool isDC, std::vector<double>& outSolution) -> bool
    {
        outSolution.assign(matSize, 0.0);
        const int maxIter = (diodes.empty() && opamps.empty()) ? 1 : 60;

        for (int iter = 0; iter < maxIter; ++iter)
        {
            std::vector<std::vector<double>> A(matSize, std::vector<double>(matSize, 0.0));
            std::vector<double> b(matSize, 0.0);

            // Gmin stabilization on every node
            for (int n = 1; n <= result.numNodes; ++n)
                A[n - 1][n - 1] += gmin;

            // Resistors
            for (Resistor* r : resistors)
            {
                int n1 = r->getPins()[0].nodeId;
                int n2 = r->getPins()[1].nodeId;
                if (n1 >= 0 && n2 >= 0)
                    stampConductance(A, n1, n2, 1.0 / r->getResistance());
            }

            // Current Sources
            for (CurrentSource* is : isources)
            {
                int n1 = is->getPins()[0].nodeId;
                int n2 = is->getPins()[1].nodeId;
                if (n1 >= 0 && n2 >= 0)
                    stampCurrent(b, n1, n2, is->getCurrentAtTime(t, isDC));
            }

            // Capacitors (open at DC, Backward Euler companion model in transient)
            if (!isDC && dt > 0.0)
            {
                for (const auto& cap : caps)
                {
                    if (cap.n1 >= 0 && cap.n2 >= 0)
                    {
                        double geq = cap.comp->getCapacity() / dt;
                        double ieq = geq * cap.vPrev;
                        stampConductance(A, cap.n1, cap.n2, geq);
                        // Equivalent current source points from n2 -> n1
                        stampCurrent(b, cap.n2, cap.n1, ieq);
                    }
                }
            }

            // Inductors (branch current equation: V1 - V2 - (L/dt)*I = -(L/dt)*I_prev)
            for (const auto& ind : inds)
            {
                int k = ind.branchIdx;
                if (ind.n1 > 0)
                {
                    A[ind.n1 - 1][k] += 1.0;
                    A[k][ind.n1 - 1] += 1.0;
                }
                if (ind.n2 > 0)
                {
                    A[ind.n2 - 1][k] -= 1.0;
                    A[k][ind.n2 - 1] -= 1.0;
                }
                if (!isDC && dt > 0.0)
                {
                    double rEq = ind.comp->getInductance() / dt;
                    A[k][k] -= rEq;
                    b[k] = -rEq * ind.iPrev;
                }
                else
                {
                    A[k][k] -= 1e-6; // Tiny ESR for DC numerical stability
                    b[k] = 0.0;
                }
            }

            // Voltage Sources: V(nPos) - V(nNeg) = V(t)
            for (const auto& vs : vsources)
            {
                int k = vs.branchIdx;
                if (vs.nPos > 0)
                {
                    A[vs.nPos - 1][k] += 1.0;
                    A[k][vs.nPos - 1] += 1.0;
                }
                if (vs.nNeg > 0)
                {
                    A[vs.nNeg - 1][k] -= 1.0;
                    A[k][vs.nNeg - 1] -= 1.0;
                }
                b[k] = vs.comp->getVoltageAtTime(t, isDC);
            }

            // Ideal Op-Amps with rail clamping
            for (const auto& oa : opamps)
            {
                int k = oa.branchIdx;
                if (oa.nOut > 0)
                {
                    A[oa.nOut - 1][k] += 1.0;
                    A[k][oa.nOut - 1] += 1.0;
                }
                if (oa.clampMode == 0)
                {
                    // Vout - A*(V+ - V-) = 0  =>  Vout - A*V+ + A*V- = 0
                    double gain = oa.comp->openLoopGain;
                    if (oa.nPos > 0) A[k][oa.nPos - 1] -= gain;
                    if (oa.nNeg > 0) A[k][oa.nNeg - 1] += gain;
                    b[k] = 0.0;
                }
                else
                {
                    b[k] = (oa.clampMode > 0) ? oa.comp->railPos : oa.comp->railNeg;
                }
            }

            // Diodes (Shockley linearization)
            for (const auto& d : diodes)
            {
                double nvt = d.comp->idealityFactor * d.comp->thermalVoltage;
                double vd = std::clamp(d.vd, -50.0, 2.0);
                double expArg = std::min(vd / nvt, 35.0);
                double ex = std::exp(expArg);
                double id = d.comp->saturationCurrent * (ex - 1.0);
                double gd = (d.comp->saturationCurrent / nvt) * ex + gmin;
                double ieq = id - gd * vd;

                stampConductance(A, d.nA, d.nK, gd);
                stampCurrent(b, d.nA, d.nK, ieq);
            }

            std::vector<double> sol;
            if (!solveLinearSystem(A, b, sol))
            {
                return false;
            }

            double maxDelta = 0.0;
            for (int i = 0; i < matSize; ++i)
            {
                maxDelta = std::max(maxDelta, std::abs(sol[i] - outSolution[i]));
            }
            outSolution = sol;

            // Update diode operating points with voltage limiting
            for (auto& d : diodes)
            {
                double vA = (d.nA > 0) ? sol[d.nA - 1] : 0.0;
                double vK = (d.nK > 0) ? sol[d.nK - 1] : 0.0;
                double vNew = limitDiodeVoltage(vA - vK, d.vd, d.comp->thermalVoltage, d.comp->idealityFactor);
                maxDelta = std::max(maxDelta, std::abs(vNew - d.vd));
                d.vd = vNew;
            }

            // Update op-amp rail clamp state
            bool clampChanged = false;
            for (auto& oa : opamps)
            {
                double vP = (oa.nPos > 0) ? sol[oa.nPos - 1] : 0.0;
                double vN = (oa.nNeg > 0) ? sol[oa.nNeg - 1] : 0.0;
                double vIdeal = oa.comp->openLoopGain * (vP - vN);
                int newMode = 0;
                if (vIdeal > oa.comp->railPos) newMode = 1;
                else if (vIdeal < oa.comp->railNeg) newMode = -1;
                if (newMode != oa.clampMode)
                {
                    oa.clampMode = newMode;
                    clampChanged = true;
                }
            }

            if (!clampChanged && maxDelta < 1e-6)
            {
                break;
            }
        }

        return true;
    };

    // Helper to extract node voltages & component currents from a solution vector
    auto recordCurrents = [&](const std::vector<double>& sol, double t, double dt, bool isDC,
                              std::map<std::string, double>& outCurrents)
    {
        auto nodeV = [&](int n) -> double { return (n > 0 && n - 1 < static_cast<int>(sol.size())) ? sol[n - 1] : 0.0; };

        for (Resistor* r : resistors)
        {
            double i = (nodeV(r->getPins()[0].nodeId) - nodeV(r->getPins()[1].nodeId)) / r->getResistance();
            outCurrents[r->getName()] = i;
            r->lastCurrent = i;
        }
        for (const auto& cap : caps)
        {
            double v = nodeV(cap.n1) - nodeV(cap.n2);
            double i = (!isDC && dt > 0.0) ? (cap.comp->getCapacity() / dt) * (v - cap.vPrev) : 0.0;
            outCurrents[cap.comp->getName()] = i;
            cap.comp->lastCurrent = i;
        }
        for (const auto& ind : inds)
        {
            double i = sol[ind.branchIdx];
            outCurrents[ind.comp->getName()] = i;
            ind.comp->lastCurrent = i;
        }
        for (const auto& vs : vsources)
        {
            double i = sol[vs.branchIdx];
            outCurrents[vs.comp->getName()] = i;
            vs.comp->lastCurrent = i;
        }
        for (CurrentSource* is : isources)
        {
            double i = is->getCurrentAtTime(t, isDC);
            outCurrents[is->getName()] = i;
            is->lastCurrent = i;
        }
        for (const auto& d : diodes)
        {
            double nvt = d.comp->idealityFactor * d.comp->thermalVoltage;
            double vd = std::clamp(nodeV(d.nA) - nodeV(d.nK), -50.0, 2.0);
            double i = d.comp->saturationCurrent * (std::exp(std::min(vd / nvt, 35.0)) - 1.0);
            outCurrents[d.comp->getName()] = i;
            d.comp->lastCurrent = i;
        }
        for (const auto& oa : opamps)
        {
            double i = sol[oa.branchIdx];
            outCurrents[oa.comp->getName()] = i;
            oa.comp->lastCurrent = i;
        }
    };

    // --- 1. DC Operating Point ---
    std::vector<double> dcSol;
    if (!solveStep(0.0, 0.0, true, dcSol))
    {
        result.statusMessage = "DC solver failed (singular matrix). Check for floating nodes or voltage loops.";
        return result;
    }

    result.dcNodeVoltages.assign(result.numNodes + 1, 0.0);
    for (int n = 1; n <= result.numNodes; ++n)
        result.dcNodeVoltages[n] = dcSol[n - 1];

    recordCurrents(dcSol, 0.0, 0.0, true, result.dcComponentCurrents);

    // Initialize transient state from DC operating point
    for (auto& cap : caps)
    {
        double v1 = (cap.n1 > 0) ? dcSol[cap.n1 - 1] : 0.0;
        double v2 = (cap.n2 > 0) ? dcSol[cap.n2 - 1] : 0.0;
        cap.vPrev = v1 - v2;
    }
    for (auto& ind : inds)
    {
        ind.iPrev = dcSol[ind.branchIdx];
    }

    // --- 2. Transient Analysis ---
    if (settings.runTransient && settings.stopTime > 0.0 && settings.timeStep > 0.0)
    {
        int numSteps = static_cast<int>(std::ceil(settings.stopTime / settings.timeStep));
        numSteps = std::clamp(numSteps, 2, 10000);
        double dt = settings.stopTime / numSteps;

        result.time.reserve(numSteps + 1);
        for (int n = 1; n <= result.numNodes; ++n)
            result.nodeWaveforms[n].reserve(numSteps + 1);

        // t = 0 point from DC operating point
        result.time.push_back(0.0);
        for (int n = 1; n <= result.numNodes; ++n)
            result.nodeWaveforms[n].push_back(dcSol[n - 1]);
        for (const auto& kv : result.dcComponentCurrents)
            result.currentWaveforms[kv.first].push_back(kv.second);

        std::vector<double> sol = dcSol;
        for (int step = 1; step <= numSteps; ++step)
        {
            double t = step * dt;
            if (!solveStep(t, dt, false, sol))
            {
                std::ostringstream oss;
                oss << "Transient solver failed at t = " << formatEngineering(t, "s");
                result.statusMessage = oss.str();
                return result;
            }

            result.time.push_back(t);
            for (int n = 1; n <= result.numNodes; ++n)
                result.nodeWaveforms[n].push_back(sol[n - 1]);

            std::map<std::string, double> stepCurrents;
            recordCurrents(sol, t, dt, false, stepCurrents);
            for (const auto& kv : stepCurrents)
                result.currentWaveforms[kv.first].push_back(kv.second);

            // Advance companion states
            for (auto& cap : caps)
            {
                double v1 = (cap.n1 > 0) ? sol[cap.n1 - 1] : 0.0;
                double v2 = (cap.n2 > 0) ? sol[cap.n2 - 1] : 0.0;
                cap.vPrev = v1 - v2;
            }
            for (auto& ind : inds)
            {
                ind.iPrev = sol[ind.branchIdx];
            }
        }
    }

    result.success = true;
    std::ostringstream oss;
    oss << "OK | " << result.numNodes << " nodes";
    if (!result.time.empty())
        oss << " | " << result.time.size() << " transient points";
    result.statusMessage = oss.str();
    return result;
}
