#pragma once
/*
 * Keys of the game. They are set in Settings > Project Input and stored in Engine/Config/Input.json.
 *   Action   a name with keys, for Input.BindAction("Jump", IE_Pressed, this, &Player::Jump)
 *   Axis     a name with keys and factors, for Input.BindAxis("MoveForward", this, &Player::MoveForward)
 *   Function a key that calls a BppFunction directly, without code for the key
 */
#include "Gameplay/Api.hpp"
#include "Core/Events/Events.hpp"
#include "Core/Json.hpp"
#include "Core/Value.hpp"
#include <string>
#include <utility>
#include <vector>

struct FProjectInput {
    struct FAction { std::string Name; std::vector<std::string> Keys; };
    /** Keys are names as in "W", or "MouseX", "MouseY" and "MouseWheel". */
    struct FAxis { std::string Name; std::vector<std::pair<std::string, float>> Keys; };
    struct FKeyFunction {
        std::string Key;
        bool Released = false;
        std::string ClassName, Function;
        std::vector<BppValue> Arguments;
    };
    std::vector<FAction> Actions;
    std::vector<FAxis> Axes;
    std::vector<FKeyFunction> Functions;
    /** Changes with every edit, so a running game uses new keys at once. */
    uint64_t Revision = 1;

    BPP_GAMEPLAY static FProjectInput& Get();
    /** @brief Keys for walking, looking, jumping and shooting. */
    BPP_GAMEPLAY void SetDefaults();
    /** @brief A missing file gives the defaults, a damaged one changes nothing. */
    BPP_GAMEPLAY bool Load(const std::string& Path = File);
    BPP_GAMEPLAY bool Save(const std::string& Path = File) const;
    BPP_GAMEPLAY FJson ToJson() const;
    BPP_GAMEPLAY bool FromJson(const FJson& Data);
    /** @brief Give all actions and axes to FInputSettings. */
    BPP_GAMEPLAY void Apply() const;
    BPP_GAMEPLAY FAction* FindAction(const std::string& Name);
    BPP_GAMEPLAY FAxis* FindAxis(const std::string& Name);
    static constexpr const char* File = "Engine/Config/Input.json";
};
/** @brief Key for bindings from a name such as "Ctrl+Shift+S", "Space" or "LeftMouse". Invalid for unknown names. */
BPP_GAMEPLAY FInputChord ParseInputChord(const std::string& Name);
