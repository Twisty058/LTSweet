#ifndef LTSWEET_H
#define LTSWEET_H

#include <SDL3/SDL.h>
#include <vector>
#include <memory>
#include <string>
#include <set>
#include <map>
#include <mutex>
#include "grid.h"
#include "camera.h"
#include "component.h"
#include "resistor.h"
#include "capacitor.h"
#include "extra_components.h"
#include "wire.h"
#include "simulator.h"

enum class ToolMode
{
    Select,
    Wire,
    PlaceComponent
};

struct CustomTrace
{
    std::string expression;
    std::vector<double> values;
    bool visible = true;
    std::string error;
};

struct ClipboardComp
{
    ComponentType type;
    std::string name;
    float x;
    float y;
    Rotation rotation;
    std::string params;
};

struct SchematicSnapshot
{
    std::vector<ClipboardComp> comps;
    std::vector<Wire> wires;
    std::map<int, std::string> nodeNames;
};

class LTSweet
{
public:
    LTSweet();
    ~LTSweet();

    bool init();
    void run();

private:
    void processEvents();
    void update();
    void render();
    void cleanup();

    // ImGui panels
    void renderUI();
    void renderMenuBar();
    void renderToolbar();
    void renderInspectorPanel();
    void renderWaveformPanel();

    // Actions
    void startPlacing(ComponentType type);
    void cancelActiveTool();
    void clearSelection();
    void selectComponent(Component* c, bool additive);
    void selectWire(int wireIdx, bool additive);
    void syncWireSelectionFlags();
    Component* primarySelectedComponent() const;
    void rotateSelected();
    void deleteSelected();
    void pushUndoSnapshot();
    void undo();
    void copySelected();
    void pasteClipboard();
    void runSimulation();
    void refreshNetlist();
    void recomputeCustomTraces();
    std::string getNodeDisplayName(int nodeId) const;
    std::string generateComponentName(ComponentType type);

    // Native file dialogs
    void openSaveFileDialog();
    void openLoadFileDialog();
    static void SDLCALL onSaveFileChosen(void* userdata, const char* const* filelist, int filter);
    static void SDLCALL onOpenFileChosen(void* userdata, const char* const* filelist, int filter);

    // Built-in example circuits
    void loadExampleRC();
    void loadExampleRLC();
    void loadExampleDiodeRectifier();
    void loadExampleOpAmp();
    void clearSchematic();

    void centerCameraOnCircuit();

    bool running;

    SDL_Window* window;
    SDL_Renderer* renderer;

    Grid grid;
    Camera camera;

    // Editor mode
    ToolMode toolMode = ToolMode::Select;
    ComponentType placingType = ComponentType::Resistor;
    Rotation placingRotation = Rotation::DEG_0;
    float mouseWorldX = 0.0f;
    float mouseWorldY = 0.0f;
    float mouseSnappedX = 0.0f;
    float mouseSnappedY = 0.0f;

    // Component & multi-selection handling
    std::vector<std::unique_ptr<Component>> components;
    std::vector<Component*> selectedComponents;
    std::vector<int> selectedWires;

    // Multi-drag state
    bool isDraggingSelection = false;
    float dragAnchorWorldX = 0.0f;
    float dragAnchorWorldY = 0.0f;
    std::vector<std::pair<Component*, Point2D>> dragStartCompPos;
    std::vector<std::pair<int, std::pair<Point2D, Point2D>>> dragStartWirePos;

    // Marquee box selection state
    bool isBoxSelecting = false;
    float boxStartScreenX = 0.0f;
    float boxStartScreenY = 0.0f;
    float boxEndScreenX = 0.0f;
    float boxEndScreenY = 0.0f;

    // Wire handling
    std::vector<Wire> wires;
    bool isWireStartSet = false;
    Wire currentWire;

    // Netlist, Node Names & Simulation
    std::map<int, std::string> customNodeNames;
    SimulationSettings simSettings;
    SimulationResult simResult;
    bool hasGround = false;
    std::vector<JunctionDot> junctions;
    std::set<int> visibleNodeTraces;
    std::set<std::string> visibleCurrentTraces;
    std::vector<CustomTrace> customTraces;
    char newTraceExprBuf[128] = "V(N2)-V(N1)";
    std::string newTraceError;

    bool showWaveformPanel = true;
    bool showInspectorPanel = true;
    bool showNodeLabels = true;

    // Undo & Copy/Paste state
    std::vector<SchematicSnapshot> undoStack;
    std::vector<ClipboardComp> clipboardComps;
    std::vector<Wire> clipboardWires;
    int pasteCount = 0;

    // Native file dialog callback queue (thread-safe)
    std::mutex dialogMutex;
    bool hasPendingSave = false;
    bool hasPendingLoad = false;
    std::string pendingFilePath;
    std::string fileStatusMessage;
};

#endif // LTSWEET_H
