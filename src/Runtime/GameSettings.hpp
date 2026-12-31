#pragma once
/*
 * Settings that change how a game looks and moves. The editor shows them in its settings window.
 * The project keeps them in Config/Game.json, so the finished game looks the same as in the editor.
 */
#include "Engine/Engine.hpp"
#include "Runtime/Settings.hpp"
#include "SceneEditor/SceneEditor.hpp"

struct FGameLook {
    float Ambient = .18f, Exposure = 1;
    bool bSoftHighlights = false;
    int Background = 0;
    /** Frames per second. 0 is no limit. */
    int FrameLimit = 0;
};

/** @brief Short ways to add rows to the settings. Every row belongs to the category and section of the last Begin. */
class FSettingBuilder {
public:
    using EType = FSetting::EType;
    explicit FSettingBuilder(FEditorSettings& target) : settings(target) {}
    void Begin(const char* c, const char* s) { category = c; section = s; }
    FSetting& Add(const char* name, const char* label, const char* description, EType type, std::function<double()> get, std::function<void(double)> set);
    void Toggle(const char* name, const char* label, const char* description, bool& value, std::function<void()> after = {});
    void NumberOf(const char* name, const char* label, const char* description, double low, double high, double step, int digits, std::function<double()> get, std::function<void(double)> set);
    void Number(const char* name, const char* label, const char* description, float& value, double low, double high, double step, int digits);
    void Integer(const char* name, const char* label, const char* description, int& value, double low, double high, double step, std::function<void()> after = {});
    void Choice(const char* name, const char* label, const char* description, std::vector<std::string> options, std::function<double()> get, std::function<void(double)> set);
    /** @brief Row for a console variable. Variables have a file of their own. */
    void Variable(const char* name, const char* label, const char* description, EType type, double low, double high, double step, int digits);
    /** Rows that are added now belong to the game. */
    bool Game = false;
private:
    FEditorSettings& settings;
    std::string category, section;
};
/** @brief The rows that the editor and the finished game share. Call each one after Begin. */
void MapGameCamera(FSettingBuilder& add, BPP::SceneEditor::Scene& scene);
void MapGameImage(FSettingBuilder& add, BppEngine& engine, FGameLook& look);
void MapGamePhysics(FSettingBuilder& add, BPP::SceneEditor::Scene& scene);
void MapGameFrameRate(FSettingBuilder& add, BppEngine& engine, FGameLook& look);
