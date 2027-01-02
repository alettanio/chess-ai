#pragma once
#include "Core/Json.hpp"
#include <functional>
#include <string>
#include <vector>

/** @brief One row of the settings window. It reads and writes the running editor, so a change is visible at once. */
struct FSetting {
    enum class EType { Toggle, Number, Choice };
    std::string Name;                       ///< Key in the settings file, for example "Camera.Sensitivity".
    std::string Category, Section, Label, Description;
    EType Type = EType::Toggle;
    double Min = 0, Max = 1, Step = 1;
    int Digits = 0;
    std::vector<std::string> Options;       ///< Names of a choice. The value is the index.
    std::function<double()> Get;
    std::function<void(double)> Set;
    bool Saved = true;                      ///< False when something else stores the value.
    bool Game = false;                      ///< Belongs to the game. Its project keeps the value, see Runtime/GameSettings.hpp.
    bool Hidden = false;                    ///< Changed in another place than the settings window, but stored like all others.
    double Default = 0;                     ///< Value of the program before the settings file was read.

    bool IsDefault() const { const double difference = Get() - Default; return difference < 1e-4 && difference > -1e-4; }
    /** @brief Limit the value before it reaches the editor. */
    void Apply(double value) const;
};

class FEditorSettings {
public:
    void Add(FSetting setting);
    FSetting* Find(const std::string& name);
    const std::vector<FSetting>& All() const { return items; }
    std::vector<std::string> Categories() const;
    /** @brief Settings of a category, or of every category when the text of a search is given. */
    std::vector<const FSetting*> Search(const std::string& category, const std::string& text) const;
    void ResetCategory(const std::string& category);

    bool Load(const std::string& path);
    /** @brief Write values that differ from their defaults. */
    bool Save(const std::string& path) const;
    /** @brief Write all values that belong to the game. */
    bool SaveGame(const std::string& path) const;
private:
    std::vector<FSetting> items;
};
