#include "ltsweet.h"
#include "schematic_io.h"
#include "expr_eval.h"
#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_sdlrenderer3.h"
#include <iostream>
#include <cmath>
#include <algorithm>
#include <cstring>
#include <cstdio>

namespace
{
    const ImU32 TRACE_COLORS[] = {
        IM_COL32(80, 220, 100, 255),
        IM_COL32(80, 180, 255, 255),
        IM_COL32(255, 190, 60, 255),
        IM_COL32(255, 100, 120, 255),
        IM_COL32(200, 130, 255, 255),
        IM_COL32(80, 235, 225, 255),
        IM_COL32(255, 140, 70, 255),
        IM_COL32(220, 220, 100, 255)
    };
    const int NUM_TRACE_COLORS = sizeof(TRACE_COLORS) / sizeof(TRACE_COLORS[0]);

    const SDL_DialogFileFilter LTSWEET_FILE_FILTERS[] = {
        { "LTSweet Schematic", "ltsweet" },
        { "All Files", "*" }
    };

    bool editEngineeringDouble(const char* label, double& value, const char* unit)
    {
        static char buf[64];
        std::string cur = formatEngineering(value, unit);
        std::snprintf(buf, sizeof(buf), "%s", cur.c_str());

        if (ImGui::InputText(label, buf, sizeof(buf), ImGuiInputTextFlags_EnterReturnsTrue))
        {
            double parsed = value;
            if (parseEngineering(buf, parsed))
            {
                value = parsed;
                return true;
            }
        }
        return false;
    }

    void rotateRotationCW(Rotation& r)
    {
        switch (r)
        {
        case Rotation::DEG_0:   r = Rotation::DEG_90; break;
        case Rotation::DEG_90:  r = Rotation::DEG_180; break;
        case Rotation::DEG_180: r = Rotation::DEG_270; break;
        case Rotation::DEG_270: r = Rotation::DEG_0; break;
        }
    }

    bool pointInRect(float px, float py, float minX, float minY, float maxX, float maxY)
    {
        return px >= minX && px <= maxX && py >= minY && py <= maxY;
    }
}

LTSweet::LTSweet()
    : running(false)
    , window(nullptr)
    , renderer(nullptr)
{
}

LTSweet::~LTSweet()
{
    cleanup();
}

bool LTSweet::init()
{
    if (!SDL_Init(SDL_INIT_VIDEO))
    {
        std::cout << "SDL_Init failed: " << SDL_GetError() << std::endl;
        return false;
    }

    window = SDL_CreateWindow(
        "LTSweet - Circuit Simulator",
        1280,
        800,
        SDL_WINDOW_RESIZABLE
    );

    if (window == nullptr)
    {
        std::cout << "SDL_CreateWindow failed: " << SDL_GetError() << std::endl;
        return false;
    }

    renderer = SDL_CreateRenderer(window, nullptr);
    if (renderer == nullptr)
    {
        std::cout << "SDL_CreateRenderer failed: " << SDL_GetError() << std::endl;
        return false;
    }
    SDL_SetRenderVSync(renderer, 1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    ImGui::StyleColorsDark();

    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 4.0f;
    style.FrameRounding = 3.0f;
    style.GrabRounding = 3.0f;

    ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
    ImGui_ImplSDLRenderer3_Init(renderer);

    loadExampleRC();
    runSimulation();

    running = true;
    return true;
}

void LTSweet::run()
{
    while (running)
    {
        processEvents();
        update();
        render();
    }
}

std::string LTSweet::getNodeDisplayName(int nodeId) const
{
    if (nodeId == 0) return "0";
    if (nodeId < 0) return "?";
    auto it = customNodeNames.find(nodeId);
    if (it != customNodeNames.end() && !it->second.empty())
        return it->second;
    return "N" + std::to_string(nodeId);
}

std::string LTSweet::generateComponentName(ComponentType type)
{
    std::string prefix = componentTypeToString(type);
    if (type == ComponentType::OpAmp) prefix = "U";
    if (type == ComponentType::Ground) return "GND";

    int maxNum = 0;
    for (const auto& c : components)
    {
        if (c->getType() == type)
        {
            const std::string& n = c->getName();
            if (n.rfind(prefix, 0) == 0 && n.size() > prefix.size())
            {
                int num = std::atoi(n.c_str() + prefix.size());
                if (num > maxNum) maxNum = num;
            }
        }
    }
    return prefix + std::to_string(maxNum + 1);
}

void LTSweet::clearSelection()
{
    for (Component* c : selectedComponents)
        c->setSelected(false);
    selectedComponents.clear();
    selectedWires.clear();
    syncWireSelectionFlags();
}

void LTSweet::syncWireSelectionFlags()
{
    for (auto& w : wires) w.setSelected(false);
    for (int idx : selectedWires)
    {
        if (idx >= 0 && idx < static_cast<int>(wires.size()))
            wires[idx].setSelected(true);
    }
}

void LTSweet::selectComponent(Component* c, bool additive)
{
    if (!additive) clearSelection();
    if (!c) return;

    auto it = std::find(selectedComponents.begin(), selectedComponents.end(), c);
    if (it != selectedComponents.end())
    {
        if (additive)
        {
            c->setSelected(false);
            selectedComponents.erase(it);
        }
    }
    else
    {
        c->setSelected(true);
        selectedComponents.push_back(c);
    }
}

void LTSweet::selectWire(int wireIdx, bool additive)
{
    if (!additive) clearSelection();
    if (wireIdx < 0 || wireIdx >= static_cast<int>(wires.size())) return;

    auto it = std::find(selectedWires.begin(), selectedWires.end(), wireIdx);
    if (it != selectedWires.end())
    {
        if (additive) selectedWires.erase(it);
    }
    else
    {
        selectedWires.push_back(wireIdx);
    }
    syncWireSelectionFlags();
}

Component* LTSweet::primarySelectedComponent() const
{
    return (selectedComponents.size() == 1 && selectedWires.empty()) ? selectedComponents[0] : nullptr;
}

void LTSweet::startPlacing(ComponentType type)
{
    toolMode = ToolMode::PlaceComponent;
    placingType = type;
    placingRotation = (type == ComponentType::VoltageSource || type == ComponentType::CurrentSource)
        ? Rotation::DEG_90
        : Rotation::DEG_0;
    isWireStartSet = false;
    isDraggingSelection = false;
    isBoxSelecting = false;
}

void LTSweet::cancelActiveTool()
{
    if (toolMode == ToolMode::Wire && isWireStartSet)
    {
        isWireStartSet = false;
    }
    else
    {
        toolMode = ToolMode::Select;
        isWireStartSet = false;
        isBoxSelecting = false;
    }
}

void LTSweet::rotateSelected()
{
    if (toolMode == ToolMode::PlaceComponent)
    {
        rotateRotationCW(placingRotation);
        return;
    }
    if (!selectedComponents.empty())
    {
        pushUndoSnapshot();
        for (Component* c : selectedComponents)
            c->rotateClockwise();
        refreshNetlist();
    }
}

void LTSweet::deleteSelected()
{
    if (selectedComponents.empty() && selectedWires.empty())
        return;

    pushUndoSnapshot();
    bool changed = false;

    if (!selectedComponents.empty())
    {
        std::set<Component*> toDelete(selectedComponents.begin(), selectedComponents.end());
        components.erase(
            std::remove_if(components.begin(), components.end(),
                           [&](const std::unique_ptr<Component>& c) { return toDelete.count(c.get()) > 0; }),
            components.end()
        );
        selectedComponents.clear();
        isDraggingSelection = false;
        changed = true;
    }

    if (!selectedWires.empty())
    {
        std::sort(selectedWires.begin(), selectedWires.end(), std::greater<int>());
        selectedWires.erase(std::unique(selectedWires.begin(), selectedWires.end()), selectedWires.end());
        for (int idx : selectedWires)
        {
            if (idx >= 0 && idx < static_cast<int>(wires.size()))
                wires.erase(wires.begin() + idx);
        }
        selectedWires.clear();
        changed = true;
    }

    if (changed)
    {
        syncWireSelectionFlags();
        refreshNetlist();
    }
}

void LTSweet::pushUndoSnapshot()
{
    SchematicSnapshot snap;
    snap.comps.reserve(components.size());
    for (const auto& c : components)
    {
        snap.comps.push_back({
            c->getType(),
            c->getName(),
            c->getX(),
            c->getY(),
            c->getRotation(),
            c->serializeParams()
        });
    }
    snap.wires = wires;
    snap.nodeNames = customNodeNames;

    undoStack.push_back(std::move(snap));
    if (undoStack.size() > 60)
        undoStack.erase(undoStack.begin());
}

void LTSweet::undo()
{
    if (undoStack.empty()) return;

    SchematicSnapshot snap = std::move(undoStack.back());
    undoStack.pop_back();

    components.clear();
    wires.clear();
    selectedComponents.clear();
    selectedWires.clear();
    isDraggingSelection = false;
    isBoxSelecting = false;
    isWireStartSet = false;

    for (const auto& cc : snap.comps)
    {
        auto c = createComponentByType(cc.type, cc.name, cc.x, cc.y);
        if (!c) continue;
        c->setRotation(cc.rotation);
        if (!cc.params.empty()) c->deserializeParams(cc.params);
        components.push_back(std::move(c));
    }
    wires = std::move(snap.wires);
    customNodeNames = std::move(snap.nodeNames);

    syncWireSelectionFlags();
    refreshNetlist();
    fileStatusMessage = "Undo";
}

void LTSweet::copySelected()
{
    if (selectedComponents.empty() && selectedWires.empty()) return;

    clipboardComps.clear();
    clipboardWires.clear();
    pasteCount = 0;

    for (Component* c : selectedComponents)
    {
        clipboardComps.push_back({
            c->getType(),
            c->getName(),
            c->getX(),
            c->getY(),
            c->getRotation(),
            c->serializeParams()
        });
    }
    for (int idx : selectedWires)
    {
        if (idx >= 0 && idx < static_cast<int>(wires.size()))
            clipboardWires.push_back(wires[idx]);
    }
    fileStatusMessage = "Copied " + std::to_string(clipboardComps.size()) + " comp, " +
                        std::to_string(clipboardWires.size()) + " wire";
}

void LTSweet::pasteClipboard()
{
    if (clipboardComps.empty() && clipboardWires.empty()) return;

    pushUndoSnapshot();
    clearSelection();

    ++pasteCount;
    float offset = grid.getSpacing() * static_cast<float>(pasteCount);

    for (const auto& cc : clipboardComps)
    {
        std::string newName = generateComponentName(cc.type);
        auto c = createComponentByType(cc.type, newName, cc.x + offset, cc.y + offset);
        if (!c) continue;
        c->setRotation(cc.rotation);
        if (!cc.params.empty()) c->deserializeParams(cc.params);
        c->setSelected(true);
        selectedComponents.push_back(c.get());
        components.push_back(std::move(c));
    }

    for (const auto& cw : clipboardWires)
    {
        Point2D s = cw.getStart();
        Point2D e = cw.getEnd();
        int newIdx = static_cast<int>(wires.size());
        wires.emplace_back(s.x + offset, s.y + offset, e.x + offset, e.y + offset);
        selectedWires.push_back(newIdx);
    }

    syncWireSelectionFlags();
    refreshNetlist();
    fileStatusMessage = "Pasted";
}

void LTSweet::refreshNetlist()
{
    CircuitSimulator::extractNetlist(components, wires, hasGround, junctions);
}

void LTSweet::recomputeCustomTraces()
{
    for (auto& ct : customTraces)
    {
        ct.error.clear();
        if (!simResult.success || simResult.time.empty())
        {
            ct.values.clear();
            continue;
        }
        if (!ExprEval::evaluateTrace(ct.expression, simResult, customNodeNames, ct.values, ct.error))
        {
            ct.values.clear();
        }
    }
}

void LTSweet::runSimulation()
{
    simResult = CircuitSimulator::simulate(components, wires, simSettings);
    hasGround = simResult.hasGround;
    junctions = simResult.junctions;

    if (simResult.success && visibleNodeTraces.empty() && visibleCurrentTraces.empty() && customTraces.empty())
    {
        for (int n = 1; n <= std::min(simResult.numNodes, 3); ++n)
            visibleNodeTraces.insert(n);
    }
    recomputeCustomTraces();
    showWaveformPanel = true;
}

void LTSweet::clearSchematic()
{
    components.clear();
    wires.clear();
    selectedComponents.clear();
    selectedWires.clear();
    isDraggingSelection = false;
    isBoxSelecting = false;
    isWireStartSet = false;
    customNodeNames.clear();
    simResult = SimulationResult();
    visibleNodeTraces.clear();
    visibleCurrentTraces.clear();
    customTraces.clear();
    junctions.clear();
    hasGround = false;
    fileStatusMessage.clear();
}

// ==================== Native File Dialogs ====================
void SDLCALL LTSweet::onSaveFileChosen(void* userdata, const char* const* filelist, int filter)
{
    (void)filter;
    if (!filelist || !filelist[0]) return;
    auto* app = static_cast<LTSweet*>(userdata);
    std::lock_guard<std::mutex> lock(app->dialogMutex);
    app->pendingFilePath = filelist[0];
    app->hasPendingSave = true;
}

void SDLCALL LTSweet::onOpenFileChosen(void* userdata, const char* const* filelist, int filter)
{
    (void)filter;
    if (!filelist || !filelist[0]) return;
    auto* app = static_cast<LTSweet*>(userdata);
    std::lock_guard<std::mutex> lock(app->dialogMutex);
    app->pendingFilePath = filelist[0];
    app->hasPendingLoad = true;
}

void LTSweet::openSaveFileDialog()
{
    SDL_ShowSaveFileDialog(
        onSaveFileChosen,
        this,
        window,
        LTSWEET_FILE_FILTERS,
        2,
        "circuit.ltsweet"
    );
}

void LTSweet::openLoadFileDialog()
{
    SDL_ShowOpenFileDialog(
        onOpenFileChosen,
        this,
        window,
        LTSWEET_FILE_FILTERS,
        2,
        nullptr,
        false
    );
}

void LTSweet::centerCameraOnCircuit()
{
    int w = 1280, h = 800;
    SDL_GetWindowSize(window, &w, &h);

    float viewW = showInspectorPanel ? (w - 310.0f) : static_cast<float>(w);
    float viewH = showWaveformPanel ? (h - 240.0f) : static_cast<float>(h);

    if (components.empty())
    {
        camera.offsetX = viewW * 0.5f;
        camera.offsetY = viewH * 0.5f;
        camera.zoom = 1.0f;
        return;
    }

    float minX = 1e9f, maxX = -1e9f, minY = 1e9f, maxY = -1e9f;
    for (const auto& c : components)
    {
        minX = std::min(minX, c->getX());
        maxX = std::max(maxX, c->getX());
        minY = std::min(minY, c->getY());
        maxY = std::max(maxY, c->getY());
    }
    float cx = (minX + maxX) * 0.5f;
    float cy = (minY + maxY) * 0.5f;

    camera.zoom = 1.15f;
    camera.offsetX = viewW * 0.5f - cx * camera.zoom;
    camera.offsetY = viewH * 0.5f + 25.0f - cy * camera.zoom;
}

void LTSweet::loadExampleRC()
{
    clearSchematic();

    auto v1 = std::make_unique<VoltageSource>("V1", -150.0f, 0.0f, 0.0);
    v1->setRotation(Rotation::DEG_90);
    v1->waveform = WaveformType::Pulse;
    v1->dcVoltage = 0.0;
    v1->amplitude = 5.0;
    v1->frequency = 500.0;
    v1->dutyCycle = 0.5;

    auto r1 = std::make_unique<Resistor>("R1", 0.0f, -50.0f, 1000.0);
    auto c1 = std::make_unique<Capacitor>("C1", 125.0f, 0.0f, 0.47e-6);
    c1->setRotation(Rotation::DEG_90);
    auto gnd = std::make_unique<Ground>("GND", -150.0f, 75.0f);

    components.push_back(std::move(v1));
    components.push_back(std::move(r1));
    components.push_back(std::move(c1));
    components.push_back(std::move(gnd));

    wires.emplace_back(-150.0f, -50.0f, -50.0f, -50.0f);
    wires.emplace_back(50.0f, -50.0f, 125.0f, -50.0f);
    wires.emplace_back(125.0f, 50.0f, -150.0f, 50.0f);
    wires.emplace_back(-150.0f, 50.0f, -150.0f, 75.0f);

    simSettings.stopTime = 0.004;
    simSettings.timeStep = 0.00001;
    simSettings.runTransient = true;

    refreshNetlist();
    // Friendly default names
    if (wires[0].nodeId > 0) customNodeNames[wires[0].nodeId] = "Vin";
    if (wires[1].nodeId > 0) customNodeNames[wires[1].nodeId] = "Vout";
    centerCameraOnCircuit();
}

void LTSweet::loadExampleRLC()
{
    clearSchematic();

    auto v1 = std::make_unique<VoltageSource>("V1", -175.0f, 0.0f, 5.0);
    v1->setRotation(Rotation::DEG_90);
    v1->waveform = WaveformType::Pulse;
    v1->dcVoltage = 0.0;
    v1->amplitude = 5.0;
    v1->frequency = 200.0;
    v1->dutyCycle = 0.5;

    auto r1 = std::make_unique<Resistor>("R1", -50.0f, -50.0f, 100.0);
    auto l1 = std::make_unique<Inductor>("L1", 75.0f, -50.0f, 0.05);
    auto c1 = std::make_unique<Capacitor>("C1", 150.0f, 0.0f, 1e-6);
    c1->setRotation(Rotation::DEG_90);
    auto gnd = std::make_unique<Ground>("GND", -175.0f, 75.0f);

    components.push_back(std::move(v1));
    components.push_back(std::move(r1));
    components.push_back(std::move(l1));
    components.push_back(std::move(c1));
    components.push_back(std::move(gnd));

    wires.emplace_back(-175.0f, -50.0f, -100.0f, -50.0f);
    wires.emplace_back(0.0f, -50.0f, 25.0f, -50.0f);
    wires.emplace_back(125.0f, -50.0f, 150.0f, -50.0f);
    wires.emplace_back(150.0f, 50.0f, -175.0f, 50.0f);
    wires.emplace_back(-175.0f, 50.0f, -175.0f, 75.0f);

    simSettings.stopTime = 0.008;
    simSettings.timeStep = 0.00002;
    simSettings.runTransient = true;

    refreshNetlist();
    centerCameraOnCircuit();
}

void LTSweet::loadExampleDiodeRectifier()
{
    clearSchematic();

    auto v1 = std::make_unique<VoltageSource>("V1", -150.0f, 0.0f, 0.0);
    v1->setRotation(Rotation::DEG_90);
    v1->waveform = WaveformType::Sine;
    v1->dcVoltage = 0.0;
    v1->amplitude = 5.0;
    v1->frequency = 500.0;

    auto d1 = std::make_unique<Diode>("D1", 0.0f, -50.0f);
    auto r1 = std::make_unique<Resistor>("R1", 125.0f, 0.0f, 1000.0);
    r1->setRotation(Rotation::DEG_90);
    auto gnd = std::make_unique<Ground>("GND", -150.0f, 75.0f);

    components.push_back(std::move(v1));
    components.push_back(std::move(d1));
    components.push_back(std::move(r1));
    components.push_back(std::move(gnd));

    wires.emplace_back(-150.0f, -50.0f, -50.0f, -50.0f);
    wires.emplace_back(50.0f, -50.0f, 125.0f, -50.0f);
    wires.emplace_back(125.0f, 50.0f, -150.0f, 50.0f);
    wires.emplace_back(-150.0f, 50.0f, -150.0f, 75.0f);

    simSettings.stopTime = 0.006;
    simSettings.timeStep = 0.000015;
    simSettings.runTransient = true;

    refreshNetlist();
    centerCameraOnCircuit();
}

void LTSweet::loadExampleOpAmp()
{
    clearSchematic();

    auto v1 = std::make_unique<VoltageSource>("V1", -250.0f, 75.0f, 0.0);
    v1->setRotation(Rotation::DEG_90);
    v1->waveform = WaveformType::Sine;
    v1->dcVoltage = 0.0;
    v1->amplitude = 2.0;
    v1->frequency = 500.0;

    auto rIn = std::make_unique<Resistor>("R1", -125.0f, 25.0f, 1000.0);
    auto rF = std::make_unique<Resistor>("R2", 25.0f, -75.0f, 2000.0);
    auto u1 = std::make_unique<OpAmp>("U1", 25.0f, 0.0f);
    auto gnd1 = std::make_unique<Ground>("GND", -250.0f, 125.0f);
    auto gnd2 = std::make_unique<Ground>("GND", -50.0f, -25.0f);

    components.push_back(std::move(v1));
    components.push_back(std::move(rIn));
    components.push_back(std::move(rF));
    components.push_back(std::move(u1));
    components.push_back(std::move(gnd1));
    components.push_back(std::move(gnd2));

    wires.emplace_back(-250.0f, 25.0f, -175.0f, 25.0f);
    wires.emplace_back(-75.0f, 25.0f, -25.0f, 25.0f);
    // Feedback: (-75, 25) up to (-75, -75) -> R2.1 at (-25, -75) (avoids GND2 at (-50, -25))
    wires.emplace_back(-75.0f, 25.0f, -75.0f, -75.0f);
    wires.emplace_back(-75.0f, -75.0f, -25.0f, -75.0f);
    wires.emplace_back(75.0f, -75.0f, 75.0f, 0.0f);
    wires.emplace_back(-25.0f, -25.0f, -50.0f, -25.0f);

    simSettings.stopTime = 0.006;
    simSettings.timeStep = 0.000015;
    simSettings.runTransient = true;

    refreshNetlist();
    centerCameraOnCircuit();
}

void LTSweet::processEvents()
{
    SDL_Event event;
    ImGuiIO& io = ImGui::GetIO();

    while (SDL_PollEvent(&event))
    {
        ImGui_ImplSDL3_ProcessEvent(&event);

        if (event.type == SDL_EVENT_QUIT)
        {
            running = false;
            continue;
        }

        // Use WantTextInput instead of WantCaptureKeyboard so clicking toolbar/inspector
        // does not swallow hotkeys like R (rotate), W (wire), Del, F5, etc.
        bool isTypingText = io.WantTextInput;
        bool uiWantsMouse = io.WantCaptureMouse;
        SDL_Keymod mod = SDL_GetModState();
        bool shiftHeld = (mod & SDL_KMOD_SHIFT) != 0;

        if (event.type == SDL_EVENT_KEY_DOWN && !isTypingText)
        {
            SDL_Keycode key = event.key.key;
            if (key == SDLK_ESCAPE)
            {
                cancelActiveTool();
            }
            else if (key == SDLK_R)
            {
                rotateSelected();
            }
            else if (key == SDLK_W)
            {
                toolMode = (toolMode == ToolMode::Wire) ? ToolMode::Select : ToolMode::Wire;
                isWireStartSet = false;
            }
            else if (key == SDLK_S && ((mod & SDL_KMOD_CTRL) == 0))
            {
                toolMode = ToolMode::Select;
                isWireStartSet = false;
                isBoxSelecting = false;
            }
            else if (key == SDLK_DELETE || key == SDLK_BACKSPACE)
            {
                deleteSelected();
            }
            else if (key == SDLK_F5)
            {
                runSimulation();
            }
            else if (key == SDLK_A && ((mod & SDL_KMOD_CTRL) != 0))
            {
                // Ctrl+A selects all components and wires
                clearSelection();
                for (const auto& c : components)
                {
                    c->setSelected(true);
                    selectedComponents.push_back(c.get());
                }
                for (int i = 0; i < static_cast<int>(wires.size()); ++i)
                    selectedWires.push_back(i);
                syncWireSelectionFlags();
            }
            else if (key == SDLK_Z && ((mod & SDL_KMOD_CTRL) != 0))
            {
                undo();
            }
            else if (key == SDLK_C && ((mod & SDL_KMOD_CTRL) != 0))
            {
                copySelected();
            }
            else if (key == SDLK_V && ((mod & SDL_KMOD_CTRL) != 0))
            {
                pasteClipboard();
            }
            else if (key == SDLK_1) startPlacing(ComponentType::Resistor);
            else if (key == SDLK_2) startPlacing(ComponentType::Capacitor);
            else if (key == SDLK_3) startPlacing(ComponentType::Inductor);
            else if (key == SDLK_4) startPlacing(ComponentType::VoltageSource);
            else if (key == SDLK_5) startPlacing(ComponentType::CurrentSource);
            else if (key == SDLK_6) startPlacing(ComponentType::Diode);
            else if (key == SDLK_7) startPlacing(ComponentType::OpAmp);
            else if (key == SDLK_G) startPlacing(ComponentType::Ground);
        }
        else if (event.type == SDL_EVENT_MOUSE_MOTION)
        {
            float mouseX = event.motion.x;
            float mouseY = event.motion.y;
            camera.screenToWorld(mouseX, mouseY, mouseWorldX, mouseWorldY);
            float gs = grid.getSpacing();
            mouseSnappedX = std::round(mouseWorldX / gs) * gs;
            mouseSnappedY = std::round(mouseWorldY / gs) * gs;

            if (toolMode == ToolMode::Wire && isWireStartSet)
            {
                currentWire.setEnd(mouseSnappedX, mouseSnappedY);
                currentWire.noJunction = shiftHeld;
            }
            else if (isDraggingSelection)
            {
                float dx = std::round((mouseWorldX - dragAnchorWorldX) / gs) * gs;
                float dy = std::round((mouseWorldY - dragAnchorWorldY) / gs) * gs;
                for (const auto& item : dragStartCompPos)
                    item.first->setPosition(item.second.x + dx, item.second.y + dy);
                for (const auto& item : dragStartWirePos)
                {
                    int widx = item.first;
                    if (widx >= 0 && widx < static_cast<int>(wires.size()))
                    {
                        wires[widx].setStart(item.second.first.x + dx, item.second.first.y + dy);
                        wires[widx].setEnd(item.second.second.x + dx, item.second.second.y + dy);
                    }
                }
            }
            else if (isBoxSelecting)
            {
                boxEndScreenX = mouseX;
                boxEndScreenY = mouseY;
            }
            else if (camera.isPanning)
            {
                camera.updatePan(mouseX, mouseY);
            }
        }
        else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && !uiWantsMouse)
        {
            float mouseX = event.button.x;
            float mouseY = event.button.y;
            camera.screenToWorld(mouseX, mouseY, mouseWorldX, mouseWorldY);
            float gs = grid.getSpacing();
            mouseSnappedX = std::round(mouseWorldX / gs) * gs;
            mouseSnappedY = std::round(mouseWorldY / gs) * gs;

            if (event.button.button == SDL_BUTTON_LEFT)
            {
                if (toolMode == ToolMode::Wire)
                {
                    if (!isWireStartSet)
                    {
                        currentWire.setStart(mouseSnappedX, mouseSnappedY);
                        currentWire.setEnd(mouseSnappedX, mouseSnappedY);
                        isWireStartSet = true;
                    }
                    else
                    {
                        Point2D s = currentWire.getStart();
                        if (s.x != mouseSnappedX || s.y != mouseSnappedY)
                        {
                            pushUndoSnapshot();
                            currentWire.setEnd(mouseSnappedX, mouseSnappedY);
                            currentWire.noJunction = shiftHeld;
                            wires.push_back(currentWire);
                            refreshNetlist();
                        }
                        currentWire.setStart(mouseSnappedX, mouseSnappedY);
                        currentWire.setEnd(mouseSnappedX, mouseSnappedY);
                        currentWire.noJunction = false;
                    }
                    continue;
                }

                if (toolMode == ToolMode::PlaceComponent)
                {
                    std::string name = generateComponentName(placingType);
                    auto comp = createComponentByType(placingType, name, mouseSnappedX, mouseSnappedY);
                    if (comp)
                    {
                        pushUndoSnapshot();
                        comp->setRotation(placingRotation);
                        selectComponent(comp.get(), false);
                        components.push_back(std::move(comp));
                        refreshNetlist();
                    }
                    continue;
                }

                // Select mode: hit test components first
                Component* hit = nullptr;
                for (auto it = components.rbegin(); it != components.rend(); ++it)
                {
                    if ((*it)->containsPoint(mouseWorldX, mouseWorldY))
                    {
                        hit = it->get();
                        break;
                    }
                }

                if (hit != nullptr)
                {
                    bool alreadySelected = std::find(selectedComponents.begin(), selectedComponents.end(), hit) != selectedComponents.end();
                    if (shiftHeld)
                    {
                        selectComponent(hit, true);
                    }
                    else if (!alreadySelected)
                    {
                        selectComponent(hit, false);
                    }

                    // Start dragging all currently selected items together
                    if (!selectedComponents.empty())
                    {
                        pushUndoSnapshot();
                        isDraggingSelection = true;
                        dragAnchorWorldX = mouseWorldX;
                        dragAnchorWorldY = mouseWorldY;
                        dragStartCompPos.clear();
                        dragStartWirePos.clear();
                        for (Component* c : selectedComponents)
                            dragStartCompPos.push_back({ c, Point2D(c->getX(), c->getY()) });
                        for (int widx : selectedWires)
                        {
                            if (widx >= 0 && widx < static_cast<int>(wires.size()))
                                dragStartWirePos.push_back({ widx, { wires[widx].getStart(), wires[widx].getEnd() } });
                        }
                    }
                }
                else
                {
                    // Check wires
                    int hitWire = -1;
                    for (int i = static_cast<int>(wires.size()) - 1; i >= 0; --i)
                    {
                        if (wires[i].containsPoint(mouseWorldX, mouseWorldY, 10.0f / camera.zoom))
                        {
                            hitWire = i;
                            break;
                        }
                    }

                    if (hitWire >= 0)
                    {
                        bool alreadySelected = std::find(selectedWires.begin(), selectedWires.end(), hitWire) != selectedWires.end();
                        if (shiftHeld)
                            selectWire(hitWire, true);
                        else if (!alreadySelected)
                            selectWire(hitWire, false);

                        // Also toggle this node's waveform on plain click
                        if (!shiftHeld)
                        {
                            int nId = wires[hitWire].nodeId;
                            if (nId > 0 && simResult.success)
                            {
                                if (visibleNodeTraces.count(nId))
                                    visibleNodeTraces.erase(nId);
                                else
                                    visibleNodeTraces.insert(nId);
                                showWaveformPanel = true;
                            }
                        }
                    }
                    else
                    {
                        // Start marquee box selection on empty canvas
                        if (!shiftHeld) clearSelection();
                        isBoxSelecting = true;
                        boxStartScreenX = boxEndScreenX = mouseX;
                        boxStartScreenY = boxEndScreenY = mouseY;
                    }
                }
            }
            else if (event.button.button == SDL_BUTTON_RIGHT || event.button.button == SDL_BUTTON_MIDDLE)
            {
                if (toolMode != ToolMode::Select && event.button.button == SDL_BUTTON_RIGHT)
                    cancelActiveTool();
                else
                    camera.startPan(mouseX, mouseY);
            }
        }
        else if (event.type == SDL_EVENT_MOUSE_BUTTON_UP)
        {
            if (event.button.button == SDL_BUTTON_LEFT)
            {
                if (isDraggingSelection)
                {
                    isDraggingSelection = false;
                    // Drop undo snapshot if nothing actually moved
                    bool moved = false;
                    for (const auto& item : dragStartCompPos)
                    {
                        if (item.first->getX() != item.second.x || item.first->getY() != item.second.y)
                        {
                            moved = true;
                            break;
                        }
                    }
                    if (!moved && !undoStack.empty())
                        undoStack.pop_back();
                    dragStartCompPos.clear();
                    dragStartWirePos.clear();
                    refreshNetlist();
                }

                if (isBoxSelecting)
                {
                    isBoxSelecting = false;
                    float dx = std::abs(boxEndScreenX - boxStartScreenX);
                    float dy = std::abs(boxEndScreenY - boxStartScreenY);
                    if (dx > 4.0f || dy > 4.0f)
                    {
                        float wx1, wy1, wx2, wy2;
                        camera.screenToWorld(std::min(boxStartScreenX, boxEndScreenX),
                                             std::min(boxStartScreenY, boxEndScreenY), wx1, wy1);
                        camera.screenToWorld(std::max(boxStartScreenX, boxEndScreenX),
                                             std::max(boxStartScreenY, boxEndScreenY), wx2, wy2);

                        for (const auto& c : components)
                        {
                            if (pointInRect(c->getX(), c->getY(), wx1, wy1, wx2, wy2))
                            {
                                if (std::find(selectedComponents.begin(), selectedComponents.end(), c.get()) == selectedComponents.end())
                                {
                                    c->setSelected(true);
                                    selectedComponents.push_back(c.get());
                                }
                            }
                        }

                        for (int i = 0; i < static_cast<int>(wires.size()); ++i)
                        {
                            Point2D s = wires[i].getStart();
                            Point2D e = wires[i].getEnd();
                            Point2D corner(e.x, s.y);
                            if (pointInRect(s.x, s.y, wx1, wy1, wx2, wy2) ||
                                pointInRect(e.x, e.y, wx1, wy1, wx2, wy2) ||
                                pointInRect(corner.x, corner.y, wx1, wy1, wx2, wy2))
                            {
                                if (std::find(selectedWires.begin(), selectedWires.end(), i) == selectedWires.end())
                                    selectedWires.push_back(i);
                            }
                        }
                        syncWireSelectionFlags();
                    }
                }
            }
            camera.endPan();
        }
        else if (event.type == SDL_EVENT_MOUSE_WHEEL && !uiWantsMouse)
        {
            float mouseX, mouseY;
            SDL_GetMouseState(&mouseX, &mouseY);
            camera.zoomAt(mouseX, mouseY, event.wheel.y);
        }
    }
}

void LTSweet::update()
{
    // Handle completed native Save / Open file dialogs on the main thread
    std::string pathToProcess;
    bool doSave = false;
    bool doLoad = false;

    {
        std::lock_guard<std::mutex> lock(dialogMutex);
        if (hasPendingSave)
        {
            doSave = true;
            pathToProcess = pendingFilePath;
            hasPendingSave = false;
        }
        else if (hasPendingLoad)
        {
            doLoad = true;
            pathToProcess = pendingFilePath;
            hasPendingLoad = false;
        }
    }

    if (doSave)
    {
        // Append .ltsweet if user didn't provide an extension
        if (pathToProcess.find('.') == std::string::npos)
            pathToProcess += ".ltsweet";

        std::string err;
        if (SchematicIO::saveToFile(pathToProcess, components, wires, simSettings, customNodeNames, err))
            fileStatusMessage = "Saved: " + pathToProcess;
        else
            fileStatusMessage = err;
    }
    else if (doLoad)
    {
        std::string err;
        if (SchematicIO::loadFromFile(pathToProcess, components, wires, simSettings, customNodeNames, err))
        {
            selectedComponents.clear();
            selectedWires.clear();
            visibleNodeTraces.clear();
            visibleCurrentTraces.clear();
            refreshNetlist();
            centerCameraOnCircuit();
            runSimulation();
            fileStatusMessage = "Loaded: " + pathToProcess;
        }
        else
        {
            fileStatusMessage = err;
        }
    }
}

void LTSweet::render()
{
    int width = 0, height = 0;
    SDL_GetWindowSize(window, &width, &height);

    ImGui_ImplSDLRenderer3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();

    renderUI();
    ImGui::Render();

    // 1. Background Grid
    grid.render(renderer, width, height, camera);

    // 2. Permanent Wires
    for (const auto& wire : wires)
    {
        wire.render(renderer, camera);
    }

    // 2b. Visual bridge/gap at unconnected wire crossings (different nodeIds)
    struct Seg { float x1, y1, x2, y2; int nodeId; bool selected; };
    std::vector<Seg> hSegs, vSegs;
    for (const auto& w : wires)
    {
        Point2D s = w.getStart();
        Point2D e = w.getEnd();
        Point2D c(e.x, s.y);
        if (std::abs(s.x - c.x) > 1.0f)
            hSegs.push_back({ std::min(s.x, c.x), s.y, std::max(s.x, c.x), s.y, w.nodeId, w.isSelected() });
        if (std::abs(c.y - e.y) > 1.0f)
            vSegs.push_back({ c.x, std::min(c.y, e.y), c.x, std::max(c.y, e.y), w.nodeId, w.isSelected() });
    }
    for (const auto& h : hSegs)
    {
        for (const auto& v : vSegs)
        {
            if (h.nodeId >= 0 && v.nodeId >= 0 && h.nodeId == v.nodeId) continue;
            // Strict interior crossing check
            if (v.x1 > h.x1 + 2.0f && v.x1 < h.x2 - 2.0f &&
                h.y1 > v.y1 + 2.0f && h.y1 < v.y2 - 2.0f)
            {
                float sx, sy;
                camera.worldToScreen(v.x1, h.y1, sx, sy);
                float r = 7.0f * camera.zoom;
                // Dark background gap along the vertical wire
                SDL_SetRenderDrawColor(renderer, 25, 25, 25, 255);
                SDL_FRect gap = { sx - 3.0f, sy - r, 6.0f, r * 2.0f };
                SDL_RenderFillRect(renderer, &gap);
                // Small semicircular jump arc on the vertical wire
                if (v.selected) SDL_SetRenderDrawColor(renderer, 255, 85, 85, 255);
                else SDL_SetRenderDrawColor(renderer, 0, 200, 100, 255);
                const int segs = 10;
                float px = sx, py = sy - r;
                for (int k = 1; k <= segs; ++k)
                {
                    float a = -1.5707963f + (static_cast<float>(k) / segs) * 3.1415926f;
                    float nx = sx + r * std::cos(a);
                    float ny = sy + r * std::sin(a);
                    SDL_RenderLine(renderer, px, py, nx, ny);
                    px = nx;
                    py = ny;
                }
            }
        }
    }

    // 3. T-Junction dots (only where wires/pins are electrically connected)
    SDL_SetRenderDrawColor(renderer, 0, 230, 110, 255);
    for (const auto& j : junctions)
    {
        float sx, sy;
        camera.worldToScreen(j.x, j.y, sx, sy);
        SDL_FRect r = { sx - 4.0f, sy - 4.0f, 8.0f, 8.0f };
        SDL_RenderFillRect(renderer, &r);
    }

    // 4. Node labels on wires (shows custom node names!)
    if (showNodeLabels)
    {
        for (const auto& wire : wires)
        {
            if (wire.nodeId >= 0)
            {
                Point2D s = wire.getStart();
                Point2D e = wire.getEnd();
                float midX = (s.x + e.x) * 0.5f;
                float midY = s.y;
                float sx, sy;
                camera.worldToScreen(midX, midY, sx, sy);
                std::string label = getNodeDisplayName(wire.nodeId);
                bool hasCustom = (customNodeNames.count(wire.nodeId) > 0 && !customNodeNames[wire.nodeId].empty());
                if (hasCustom)
                    SDL_SetRenderDrawColor(renderer, 255, 220, 100, 255);
                else
                    SDL_SetRenderDrawColor(renderer, 100, 220, 140, 210);
                SDL_RenderDebugText(renderer, sx + 4.0f, sy - 11.0f, label.c_str());
            }
        }
    }

    // 5. Preview Wire
    if (toolMode == ToolMode::Wire && isWireStartSet)
    {
        currentWire.render(renderer, camera);
    }

    // 6. Components
    for (const auto& comp : components)
    {
        comp->render(renderer, camera);
    }

    // 7. Ghost Component while placing
    if (toolMode == ToolMode::PlaceComponent)
    {
        auto ghost = createComponentByType(placingType, "", mouseSnappedX, mouseSnappedY);
        if (ghost)
        {
            ghost->setRotation(placingRotation);
            ghost->setSelected(true);
            ghost->render(renderer, camera);
        }
    }

    // 8. Marquee Selection Box
    if (isBoxSelecting)
    {
        float x = std::min(boxStartScreenX, boxEndScreenX);
        float y = std::min(boxStartScreenY, boxEndScreenY);
        float w = std::abs(boxEndScreenX - boxStartScreenX);
        float h = std::abs(boxEndScreenY - boxStartScreenY);
        SDL_FRect box = { x, y, w, h };

        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer, 70, 160, 255, 45);
        SDL_RenderFillRect(renderer, &box);
        SDL_SetRenderDrawColor(renderer, 90, 185, 255, 220);
        SDL_RenderRect(renderer, &box);
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
    }

    // 9. ImGui Overlay
    ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);

    SDL_RenderPresent(renderer);
}

void LTSweet::renderUI()
{
    renderMenuBar();
    renderToolbar();
    if (showInspectorPanel) renderInspectorPanel();
    if (showWaveformPanel) renderWaveformPanel();
}

void LTSweet::renderMenuBar()
{
    if (ImGui::BeginMainMenuBar())
    {
        if (ImGui::BeginMenu("File"))
        {
            if (ImGui::MenuItem("New Empty Schematic")) clearSchematic();
            if (ImGui::BeginMenu("Examples"))
            {
                if (ImGui::MenuItem("RC Low-Pass Filter")) { loadExampleRC(); runSimulation(); }
                if (ImGui::MenuItem("RLC Step Response")) { loadExampleRLC(); runSimulation(); }
                if (ImGui::MenuItem("Diode Half-Wave Rectifier")) { loadExampleDiodeRectifier(); runSimulation(); }
                if (ImGui::MenuItem("Inverting Op-Amp")) { loadExampleOpAmp(); runSimulation(); }
                ImGui::EndMenu();
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Save As...")) openSaveFileDialog();
            if (ImGui::MenuItem("Open...")) openLoadFileDialog();
            ImGui::Separator();
            if (ImGui::MenuItem("Exit")) running = false;
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Edit"))
        {
            if (ImGui::MenuItem("Undo", "Ctrl+Z", false, !undoStack.empty())) undo();
            if (ImGui::MenuItem("Copy", "Ctrl+C")) copySelected();
            if (ImGui::MenuItem("Paste", "Ctrl+V")) pasteClipboard();
            ImGui::Separator();
            if (ImGui::MenuItem("Select Tool", "S / Esc")) cancelActiveTool();
            if (ImGui::MenuItem("Wire Tool", "W")) { toolMode = ToolMode::Wire; isWireStartSet = false; }
            if (ImGui::MenuItem("Select All", "Ctrl+A"))
            {
                clearSelection();
                for (const auto& c : components) { c->setSelected(true); selectedComponents.push_back(c.get()); }
                for (int i = 0; i < static_cast<int>(wires.size()); ++i) selectedWires.push_back(i);
                syncWireSelectionFlags();
            }
            if (ImGui::MenuItem("Rotate Selected", "R")) rotateSelected();
            if (ImGui::MenuItem("Delete Selected", "Del")) deleteSelected();
            ImGui::Separator();
            if (ImGui::MenuItem("Center View")) centerCameraOnCircuit();
            ImGui::MenuItem("Show Node Labels", nullptr, &showNodeLabels);
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Place"))
        {
            if (ImGui::MenuItem("Resistor (R)", "1")) startPlacing(ComponentType::Resistor);
            if (ImGui::MenuItem("Capacitor (C)", "2")) startPlacing(ComponentType::Capacitor);
            if (ImGui::MenuItem("Inductor (L)", "3")) startPlacing(ComponentType::Inductor);
            if (ImGui::MenuItem("Voltage Source (V)", "4")) startPlacing(ComponentType::VoltageSource);
            if (ImGui::MenuItem("Current Source (I)", "5")) startPlacing(ComponentType::CurrentSource);
            if (ImGui::MenuItem("Diode (D)", "6")) startPlacing(ComponentType::Diode);
            if (ImGui::MenuItem("Op-Amp (U)", "7")) startPlacing(ComponentType::OpAmp);
            if (ImGui::MenuItem("Ground (GND)", "G")) startPlacing(ComponentType::Ground);
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Simulate"))
        {
            if (ImGui::MenuItem("Run Simulation", "F5")) runSimulation();
            ImGui::MenuItem("Inspector Panel", nullptr, &showInspectorPanel);
            ImGui::MenuItem("Waveform Viewer", nullptr, &showWaveformPanel);
            ImGui::EndMenu();
        }

        ImGui::EndMainMenuBar();
    }
}

void LTSweet::renderToolbar()
{
    ImGuiIO& io = ImGui::GetIO();
    float menuH = ImGui::GetFrameHeight();
    ImGui::SetNextWindowPos(ImVec2(0, menuH));
    ImGui::SetNextWindowSize(ImVec2(io.DisplaySize.x, 38.0f));
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                             ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
                             ImGuiWindowFlags_NoSavedSettings;

    ImGui::Begin("Toolbar", nullptr, flags);

    auto toolButton = [&](const char* label, bool active, auto onClick) {
        if (active) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.25f, 0.55f, 0.85f, 1.0f));
        if (ImGui::Button(label)) onClick();
        if (active) ImGui::PopStyleColor();
        ImGui::SameLine();
    };

    toolButton("Select (S)", toolMode == ToolMode::Select, [&]() { toolMode = ToolMode::Select; isWireStartSet = false; });
    toolButton("Wire (W)", toolMode == ToolMode::Wire, [&]() { toolMode = ToolMode::Wire; isWireStartSet = false; });

    ImGui::TextDisabled("|"); ImGui::SameLine();
    toolButton("R", toolMode == ToolMode::PlaceComponent && placingType == ComponentType::Resistor, [&]() { startPlacing(ComponentType::Resistor); });
    toolButton("C", toolMode == ToolMode::PlaceComponent && placingType == ComponentType::Capacitor, [&]() { startPlacing(ComponentType::Capacitor); });
    toolButton("L", toolMode == ToolMode::PlaceComponent && placingType == ComponentType::Inductor, [&]() { startPlacing(ComponentType::Inductor); });
    toolButton("V", toolMode == ToolMode::PlaceComponent && placingType == ComponentType::VoltageSource, [&]() { startPlacing(ComponentType::VoltageSource); });
    toolButton("I", toolMode == ToolMode::PlaceComponent && placingType == ComponentType::CurrentSource, [&]() { startPlacing(ComponentType::CurrentSource); });
    toolButton("D", toolMode == ToolMode::PlaceComponent && placingType == ComponentType::Diode, [&]() { startPlacing(ComponentType::Diode); });
    toolButton("OpAmp", toolMode == ToolMode::PlaceComponent && placingType == ComponentType::OpAmp, [&]() { startPlacing(ComponentType::OpAmp); });
    toolButton("GND", toolMode == ToolMode::PlaceComponent && placingType == ComponentType::Ground, [&]() { startPlacing(ComponentType::Ground); });

    ImGui::TextDisabled("|"); ImGui::SameLine();
    if (ImGui::Button("Rotate (R)")) rotateSelected();
    ImGui::SameLine();
    if (ImGui::Button("Del")) deleteSelected();
    ImGui::SameLine();

    ImGui::TextDisabled("|"); ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.62f, 0.28f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.24f, 0.75f, 0.36f, 1.0f));
    if (ImGui::Button("Run (F5)")) runSimulation();
    ImGui::PopStyleColor(2);
    ImGui::SameLine();

    if (!simResult.statusMessage.empty())
    {
        ImVec4 col = simResult.success ? ImVec4(0.45f, 0.95f, 0.55f, 1.0f) : ImVec4(1.0f, 0.45f, 0.4f, 1.0f);
        ImGui::TextColored(col, "%s", simResult.statusMessage.c_str());
    }

    ImGui::End();
}

void LTSweet::renderInspectorPanel()
{
    ImGuiIO& io = ImGui::GetIO();
    float topY = ImGui::GetFrameHeight() + 38.0f;
    float panelW = 310.0f;
    float panelH = io.DisplaySize.y - topY;

    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - panelW, topY), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(panelW, panelH), ImGuiCond_Always);

    ImGui::Begin("Inspector & Simulation", &showInspectorPanel, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize);

    if (!fileStatusMessage.empty())
    {
        ImGui::TextColored(ImVec4(0.6f, 0.85f, 1.0f, 1.0f), "%s", fileStatusMessage.c_str());
        ImGui::Separator();
    }

    // --- Selection Properties ---
    if (ImGui::CollapsingHeader("Properties", ImGuiTreeNodeFlags_DefaultOpen))
    {
        size_t totalSel = selectedComponents.size() + selectedWires.size();
        Component* singleComp = primarySelectedComponent();

        if (totalSel > 1)
        {
            ImGui::Text("%zu components, %zu wires selected", selectedComponents.size(), selectedWires.size());
            if (!selectedComponents.empty())
            {
                if (ImGui::Button("Rotate All (R)")) rotateSelected();
                ImGui::SameLine();
            }
            if (ImGui::Button("Delete All (Del)")) deleteSelected();
        }
        else if (singleComp)
        {
            char nameBuf[64];
            std::snprintf(nameBuf, sizeof(nameBuf), "%s", singleComp->getName().c_str());
            if (ImGui::InputText("Name", nameBuf, sizeof(nameBuf)))
                singleComp->setName(nameBuf);

            ImGui::Text("Type: %s | Rot: %d deg",
                        componentTypeToString(singleComp->getType()),
                        static_cast<int>(singleComp->getRotation()));

            if (ImGui::Button("Rotate CW (R)")) rotateSelected();
            ImGui::SameLine();
            if (ImGui::Button("Delete (Del)")) { deleteSelected(); singleComp = nullptr; }

            if (singleComp)
            {
                switch (singleComp->getType())
                {
                case ComponentType::Resistor:
                {
                    auto* r = static_cast<Resistor*>(singleComp);
                    double val = r->getResistance();
                    if (editEngineeringDouble("Resistance", val, "Ohm")) r->setResistance(val);
                    break;
                }
                case ComponentType::Capacitor:
                {
                    auto* c = static_cast<Capacitor*>(singleComp);
                    double val = c->getCapacity();
                    if (editEngineeringDouble("Capacitance", val, "F")) c->setCapacity(val);
                    break;
                }
                case ComponentType::Inductor:
                {
                    auto* l = static_cast<Inductor*>(singleComp);
                    double val = l->getInductance();
                    if (editEngineeringDouble("Inductance", val, "H")) l->setInductance(val);
                    break;
                }
                case ComponentType::VoltageSource:
                {
                    auto* v = static_cast<VoltageSource*>(singleComp);
                    int wf = static_cast<int>(v->waveform);
                    const char* wfItems[] = { "DC", "Sine", "Pulse" };
                    if (ImGui::Combo("Waveform", &wf, wfItems, 3))
                        v->waveform = static_cast<WaveformType>(wf);
                    editEngineeringDouble(v->waveform == WaveformType::Pulse ? "V Low" : (v->waveform == WaveformType::Sine ? "DC Offset" : "Voltage"), v->dcVoltage, "V");
                    if (v->waveform != WaveformType::DC)
                    {
                        editEngineeringDouble(v->waveform == WaveformType::Pulse ? "V High" : "Amplitude", v->amplitude, "V");
                        editEngineeringDouble("Frequency", v->frequency, "Hz");
                        if (v->waveform == WaveformType::Pulse)
                        {
                            float duty = static_cast<float>(v->dutyCycle);
                            if (ImGui::SliderFloat("Duty", &duty, 0.05f, 0.95f))
                                v->dutyCycle = duty;
                        }
                    }
                    break;
                }
                case ComponentType::CurrentSource:
                {
                    auto* is = static_cast<CurrentSource*>(singleComp);
                    int wf = static_cast<int>(is->waveform);
                    const char* wfItems[] = { "DC", "Sine", "Pulse" };
                    if (ImGui::Combo("Waveform", &wf, wfItems, 3))
                        is->waveform = static_cast<WaveformType>(wf);
                    editEngineeringDouble(is->waveform == WaveformType::Pulse ? "I Low" : (is->waveform == WaveformType::Sine ? "DC Offset" : "Current"), is->dcCurrent, "A");
                    if (is->waveform != WaveformType::DC)
                    {
                        editEngineeringDouble(is->waveform == WaveformType::Pulse ? "I High" : "Amplitude", is->amplitude, "A");
                        editEngineeringDouble("Frequency", is->frequency, "Hz");
                    }
                    break;
                }
                case ComponentType::Diode:
                {
                    auto* d = static_cast<Diode*>(singleComp);
                    ImGui::InputDouble("Is (A)", &d->saturationCurrent, 0.0, 0.0, "%.3e");
                    ImGui::InputDouble("Ideality n", &d->idealityFactor, 0.1, 0.5, "%.2f");
                    break;
                }
                case ComponentType::OpAmp:
                {
                    auto* oa = static_cast<OpAmp*>(singleComp);
                    ImGui::InputDouble("Open-loop Gain", &oa->openLoopGain, 0.0, 0.0, "%.1f");
                    ImGui::InputDouble("+Rail (V)", &oa->railPos, 1.0, 5.0, "%.2f");
                    ImGui::InputDouble("-Rail (V)", &oa->railNeg, 1.0, 5.0, "%.2f");
                    break;
                }
                case ComponentType::Ground:
                    ImGui::TextDisabled("Reference Node (0 V)");
                    break;
                }

                ImGui::Separator();
                ImGui::TextDisabled("Pins:");
                for (const auto& p : singleComp->getPins())
                {
                    ImGui::Text("  %s -> %s", p.name.c_str(),
                                p.nodeId == 0 ? "0 (GND)" : (p.nodeId > 0 ? getNodeDisplayName(p.nodeId).c_str() : "unconnected"));
                }
            }
        }
        else if (selectedWires.size() == 1)
        {
            int widx = selectedWires[0];
            if (widx >= 0 && widx < static_cast<int>(wires.size()))
            {
                Wire& w = wires[widx];
                ImGui::Text("Wire on Node %d (%s)", w.nodeId, getNodeDisplayName(w.nodeId).c_str());
                if (ImGui::Checkbox("Jump Over (No Mid-Wire Connect)", &w.noJunction))
                {
                    refreshNetlist();
                }
                if (w.nodeId > 0)
                {
                    char nbuf[64];
                    std::string curName = customNodeNames.count(w.nodeId) ? customNodeNames[w.nodeId] : "";
                    std::snprintf(nbuf, sizeof(nbuf), "%s", curName.c_str());
                    if (ImGui::InputText("Node Name", nbuf, sizeof(nbuf)))
                    {
                        std::string s = ExprEval::trim(nbuf);
                        if (s.empty()) customNodeNames.erase(w.nodeId);
                        else customNodeNames[w.nodeId] = s;
                        recomputeCustomTraces();
                    }
                }
                if (ImGui::Button("Delete Wire (Del)")) deleteSelected();
            }
        }
        else
        {
            ImGui::TextDisabled("Click or drag a box to select.");
            ImGui::TextDisabled("Shift+Click to multi-select.");
            ImGui::TextDisabled("Right-drag to pan, Scroll to zoom.");
        }
    }

    // --- Simulation Controls ---
    if (ImGui::CollapsingHeader("Simulation Settings", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::Checkbox("Run Transient Analysis", &simSettings.runTransient);
        if (simSettings.runTransient)
        {
            editEngineeringDouble("Stop Time", simSettings.stopTime, "s");
            editEngineeringDouble("Time Step", simSettings.timeStep, "s");
        }
        ImGui::TextDisabled("Press Enter after typing a value.");
        if (ImGui::Button("Run Simulation (F5)", ImVec2(-1, 28)))
            runSimulation();
    }

    // --- Nodes (with inline renaming) & DC Operating Point ---
    if (ImGui::CollapsingHeader("Nodes & DC Operating Point", ImGuiTreeNodeFlags_DefaultOpen))
    {
        if (simResult.success)
        {
            for (int n = 1; n <= simResult.numNodes; ++n)
            {
                ImGui::PushID(n);
                bool checked = visibleNodeTraces.count(n) > 0;
                std::string disp = getNodeDisplayName(n);
                std::string label = "V(" + disp + ") = " + formatEngineering(simResult.dcNodeVoltages[n], "V");
                if (ImGui::Checkbox(label.c_str(), &checked))
                {
                    if (checked) visibleNodeTraces.insert(n);
                    else visibleNodeTraces.erase(n);
                }
                ImGui::SameLine();
                ImGui::SetNextItemWidth(75.0f);
                char nbuf[32];
                std::string cur = customNodeNames.count(n) ? customNodeNames[n] : "";
                std::snprintf(nbuf, sizeof(nbuf), "%s", cur.c_str());
                if (ImGui::InputTextWithHint("##nm", "name", nbuf, sizeof(nbuf)))
                {
                    std::string s = ExprEval::trim(nbuf);
                    if (s.empty()) customNodeNames.erase(n);
                    else customNodeNames[n] = s;
                    recomputeCustomTraces();
                }
                ImGui::PopID();
            }
            ImGui::Separator();
            for (const auto& kv : simResult.dcComponentCurrents)
            {
                bool checked = visibleCurrentTraces.count(kv.first) > 0;
                std::string label = "I(" + kv.first + ") = " + formatEngineering(kv.second, "A");
                if (ImGui::Checkbox(label.c_str(), &checked))
                {
                    if (checked) visibleCurrentTraces.insert(kv.first);
                    else visibleCurrentTraces.erase(kv.first);
                }
            }
        }
        else
        {
            ImGui::TextDisabled("No valid simulation results.");
        }
    }

    ImGui::End();
}

void LTSweet::renderWaveformPanel()
{
    ImGuiIO& io = ImGui::GetIO();
    float panelH = 245.0f;
    float panelW = showInspectorPanel ? (io.DisplaySize.x - 310.0f) : io.DisplaySize.x;

    ImGui::SetNextWindowPos(ImVec2(0, io.DisplaySize.y - panelH), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(panelW, panelH), ImGuiCond_Always);

    ImGui::Begin("Waveform Viewer", &showWaveformPanel, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize);

    if (!simResult.success || simResult.time.size() < 2)
    {
        ImGui::TextDisabled("Run a transient simulation (F5) to view waveforms.");
        if (!simResult.statusMessage.empty())
            ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.4f, 1.0f), "%s", simResult.statusMessage.c_str());
        ImGui::End();
        return;
    }

    // --- Custom Expression Input Bar (e.g. V(N2)-V(N1), V(out)-V(in), Vn2-Vn1) ---
    ImGui::SetNextItemWidth(220.0f);
    bool addPressed = ImGui::InputTextWithHint("##expr", "e.g. V(N2)-V(N1) or Vout-Vin",
                                               newTraceExprBuf, sizeof(newTraceExprBuf),
                                               ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    if (ImGui::Button("+ Add Trace") || addPressed)
    {
        std::string expr = ExprEval::trim(newTraceExprBuf);
        if (!expr.empty())
        {
            CustomTrace ct;
            ct.expression = expr;
            ct.visible = true;
            if (ExprEval::evaluateTrace(expr, simResult, customNodeNames, ct.values, ct.error))
            {
                customTraces.push_back(std::move(ct));
                newTraceError.clear();
            }
            else
            {
                newTraceError = ct.error;
            }
        }
    }
    if (!newTraceError.empty())
    {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.4f, 1.0f), "%s", newTraceError.c_str());
    }

    // Legend / toggle strip
    int colorIdx = 0;
    for (int n : visibleNodeTraces)
    {
        ImU32 col = TRACE_COLORS[colorIdx++ % NUM_TRACE_COLORS];
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(col), "V(%s)", getNodeDisplayName(n).c_str());
        ImGui::SameLine();
    }
    for (const auto& name : visibleCurrentTraces)
    {
        ImU32 col = TRACE_COLORS[colorIdx++ % NUM_TRACE_COLORS];
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(col), "I(%s)", name.c_str());
        ImGui::SameLine();
    }
    int removeExprIdx = -1;
    for (size_t i = 0; i < customTraces.size(); ++i)
    {
        ImU32 col = TRACE_COLORS[colorIdx++ % NUM_TRACE_COLORS];
        ImGui::PushID(static_cast<int>(1000 + i));
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(col));
        ImGui::Checkbox(customTraces[i].expression.c_str(), &customTraces[i].visible);
        ImGui::PopStyleColor();
        ImGui::SameLine();
        if (ImGui::SmallButton("x")) removeExprIdx = static_cast<int>(i);
        ImGui::SameLine();
        ImGui::PopID();
    }
    if (removeExprIdx >= 0) customTraces.erase(customTraces.begin() + removeExprIdx);
    ImGui::NewLine();

    // Plot area
    ImVec2 canvasPos = ImGui::GetCursorScreenPos();
    ImVec2 canvasSize = ImGui::GetContentRegionAvail();
    if (canvasSize.x < 50.0f || canvasSize.y < 50.0f)
    {
        ImGui::End();
        return;
    }

    float padL = 62.0f, padR = 14.0f, padT = 8.0f, padB = 22.0f;
    ImVec2 p0(canvasPos.x + padL, canvasPos.y + padT);
    ImVec2 p1(canvasPos.x + canvasSize.x - padR, canvasPos.y + canvasSize.y - padB);
    float plotW = p1.x - p0.x;
    float plotH = p1.y - p0.y;

    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(canvasPos, ImVec2(canvasPos.x + canvasSize.x, canvasPos.y + canvasSize.y), IM_COL32(15, 17, 20, 255));
    dl->AddRect(p0, p1, IM_COL32(70, 75, 85, 255));

    // Compute Y range across all visible traces
    double yMin = 1e30, yMax = -1e30;
    auto expandRange = [&](const std::vector<double>& ys) {
        for (double y : ys)
        {
            if (std::isfinite(y))
            {
                if (y < yMin) yMin = y;
                if (y > yMax) yMax = y;
            }
        }
    };
    for (int n : visibleNodeTraces)
    {
        auto it = simResult.nodeWaveforms.find(n);
        if (it != simResult.nodeWaveforms.end()) expandRange(it->second);
    }
    for (const auto& name : visibleCurrentTraces)
    {
        auto it = simResult.currentWaveforms.find(name);
        if (it != simResult.currentWaveforms.end()) expandRange(it->second);
    }
    for (const auto& ct : customTraces)
    {
        if (ct.visible && !ct.values.empty()) expandRange(ct.values);
    }

    if (yMin > yMax) { yMin = -1.0; yMax = 1.0; }
    if (std::abs(yMax - yMin) < 1e-9) { yMin -= 1.0; yMax += 1.0; }
    double margin = (yMax - yMin) * 0.1;
    yMin -= margin;
    yMax += margin;

    double tMin = simResult.time.front();
    double tMax = simResult.time.back();
    if (tMax <= tMin) tMax = tMin + 1.0;

    // Grid lines & labels
    for (int i = 0; i <= 4; ++i)
    {
        float frac = i / 4.0f;
        float gy = p1.y - frac * plotH;
        dl->AddLine(ImVec2(p0.x, gy), ImVec2(p1.x, gy), IM_COL32(40, 44, 52, 255));
        double val = yMin + frac * (yMax - yMin);
        std::string txt = formatEngineering(val, "");
        dl->AddText(ImVec2(canvasPos.x + 4.0f, gy - 7.0f), IM_COL32(170, 175, 185, 255), txt.c_str());

        float gx = p0.x + frac * plotW;
        dl->AddLine(ImVec2(gx, p0.y), ImVec2(gx, p1.y), IM_COL32(40, 44, 52, 255));
        double tv = tMin + frac * (tMax - tMin);
        std::string ttxt = formatEngineering(tv, "s");
        dl->AddText(ImVec2(gx - 16.0f, p1.y + 4.0f), IM_COL32(170, 175, 185, 255), ttxt.c_str());
    }

    auto drawTrace = [&](const std::vector<double>& ys, ImU32 col) {
        size_t count = std::min(simResult.time.size(), ys.size());
        if (count < 2) return;
        for (size_t i = 1; i < count; ++i)
        {
            float x0 = p0.x + static_cast<float>((simResult.time[i - 1] - tMin) / (tMax - tMin)) * plotW;
            float y0 = p1.y - static_cast<float>((ys[i - 1] - yMin) / (yMax - yMin)) * plotH;
            float x1 = p0.x + static_cast<float>((simResult.time[i] - tMin) / (tMax - tMin)) * plotW;
            float y1 = p1.y - static_cast<float>((ys[i] - yMin) / (yMax - yMin)) * plotH;
            dl->AddLine(ImVec2(x0, y0), ImVec2(x1, y1), col, 2.0f);
        }
    };

    colorIdx = 0;
    for (int n : visibleNodeTraces)
    {
        auto it = simResult.nodeWaveforms.find(n);
        if (it != simResult.nodeWaveforms.end())
            drawTrace(it->second, TRACE_COLORS[colorIdx++ % NUM_TRACE_COLORS]);
    }
    for (const auto& name : visibleCurrentTraces)
    {
        auto it = simResult.currentWaveforms.find(name);
        if (it != simResult.currentWaveforms.end())
            drawTrace(it->second, TRACE_COLORS[colorIdx++ % NUM_TRACE_COLORS]);
    }
    for (const auto& ct : customTraces)
    {
        ImU32 col = TRACE_COLORS[colorIdx++ % NUM_TRACE_COLORS];
        if (ct.visible && !ct.values.empty())
            drawTrace(ct.values, col);
    }

    // Hover crosshair + readout tooltip
    ImVec2 mp = ImGui::GetMousePos();
    if (mp.x >= p0.x && mp.x <= p1.x && mp.y >= p0.y && mp.y <= p1.y && plotW > 0.0f)
    {
        float frac = (mp.x - p0.x) / plotW;
        size_t idx = std::min(simResult.time.size() - 1,
                              static_cast<size_t>(std::round(frac * (simResult.time.size() - 1))));
        dl->AddLine(ImVec2(mp.x, p0.y), ImVec2(mp.x, p1.y), IM_COL32(200, 200, 200, 120));

        ImGui::BeginTooltip();
        ImGui::Text("t = %s", formatEngineering(simResult.time[idx], "s").c_str());
        for (int n : visibleNodeTraces)
        {
            auto it = simResult.nodeWaveforms.find(n);
            if (it != simResult.nodeWaveforms.end() && idx < it->second.size())
                ImGui::Text("V(%s) = %s", getNodeDisplayName(n).c_str(), formatEngineering(it->second[idx], "V").c_str());
        }
        for (const auto& name : visibleCurrentTraces)
        {
            auto it = simResult.currentWaveforms.find(name);
            if (it != simResult.currentWaveforms.end() && idx < it->second.size())
                ImGui::Text("I(%s) = %s", name.c_str(), formatEngineering(it->second[idx], "A").c_str());
        }
        for (const auto& ct : customTraces)
        {
            if (ct.visible && idx < ct.values.size())
                ImGui::Text("%s = %s", ct.expression.c_str(), formatEngineering(ct.values[idx], "").c_str());
        }
        ImGui::EndTooltip();
    }

    ImGui::End();
}

void LTSweet::cleanup()
{
    components.clear();
    wires.clear();

    if (ImGui::GetCurrentContext() != nullptr)
    {
        ImGui_ImplSDLRenderer3_Shutdown();
        ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext();
    }

    if (renderer != nullptr)
    {
        SDL_DestroyRenderer(renderer);
        renderer = nullptr;
    }

    if (window != nullptr)
    {
        SDL_DestroyWindow(window);
        window = nullptr;
    }

    SDL_Quit();
}
