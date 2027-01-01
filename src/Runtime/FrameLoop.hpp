#pragma once
#include "Runtime/GameSession.hpp"
#include "Runtime/GameSettings.hpp"
#include <chrono>

/** @brief What differs between the editor (StudioUI) and the finished game (GameHost). RunFrames calls it once or more per frame. */
class FFrameHost {
public:
    FFrameHost(BppEngine& e, BPP::SceneEditor::Scene& s) : engine(e), scene(s), game(s, e) {}
    virtual ~FFrameHost() = default;
    FFrameHost(const FFrameHost&) = delete;
    FFrameHost& operator=(const FFrameHost&) = delete;

    BppEngine& engine;
    BPP::SceneEditor::Scene& scene;
    /** The running game with its scripts. */
    FGameSession game;
    FGameLook look;
    /** The interface has to be drawn again. */
    bool dirty = true;
    uint32_t fps = 0;

    /** @brief The window has another size. */
    virtual void Resize() = 0;
    /** @brief Forward keys, animations and tooltips of widgets. Returns true when the interface must be drawn again. */
    virtual bool TickWidgets(float seconds) = 0;
    /** @brief Update the pages before the interface is drawn. */
    virtual void Refresh() {}
    /** @brief True while keys and the mouse belong to the running game. */
    virtual bool GameHasKeys() const = 0;
    /** @brief Files of pages have changed. */
    virtual void ReloadInterface() = 0;
    /** @brief Lines above the scene. The game draws the shapes of its scripts. */
    virtual void UpdateOverlay();
    /** @brief Shapes of tools, for example handles. Asked for in every frame, but only changes are sent to the card. */
    virtual void ToolShapes(std::vector<OverlayShape>& shapes) {}
    virtual void FramePresented();
    /** @brief Ambient light, exposure, strength of the selection color, soft highlights. */
    virtual glm::vec4 Shading() const { return {look.Ambient, look.Exposure, 0, look.bSoftHighlights ? 1.f : 0.f}; }
    /** 0 is lit, 1 without light, 2 shows normals. */
    virtual int ViewMode() const { return 0; }
    /** @brief The window is about to close. False keeps it open, for example to ask about changes. */
    virtual bool MayClose() { return true; }
    /** @brief Called after each frame of the automatic test. False ends it. */
    virtual bool TestFrame(int number) { return number < 110; }
protected:
    uint64_t shapeRevision = 0;
    /** What the physics debugger shows, see EPhysicsView. 0 is off. */
    uint32_t physicsView = 0;
    std::vector<OverlayShape> tools, shownTools;
private:
    std::chrono::steady_clock::time_point fpsStart = std::chrono::steady_clock::now(), presented = std::chrono::steady_clock::now();
    uint32_t frameCount = 0;
};

/** @brief Run the program until its window closes. */
void RunFrames(BppEngine& engine, BPP::HudDraw& hud, BPP::SceneEditor::Scene& scene, FFrameHost& host, bool smokeTest);
/** @brief Give the objects of a new scene the texture of the engine. It is made again when the picture huj.png beside the program changes. */
void LoadDefaultTexture(BppEngine& engine, BPP::SceneEditor::Scene& scene);
/** @brief Arguments of this program in UTF-8, without its name. */
std::vector<std::string> ProgramArguments();
/** @brief All paths of the engine are relative to the folder of the program. */
void EnterProgramFolder();
