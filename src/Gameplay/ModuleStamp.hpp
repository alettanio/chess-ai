#pragma once
/*
 * Scripts and the engine share classes, so both must be built from the same headers. The stamp changes when one of
 * these classes gets another size. It can be read from a DLL without running any of its code.
 */
#include "Gameplay/Game.hpp"
#include "SceneEditor/SceneEditor.hpp"
#include <cstdint>

namespace BppDetail {
constexpr uint64_t MakeModuleStamp() {
    uint64_t hash = 14695981039346656037ull;
    for (const uint64_t size : {uint64_t(sizeof(BppClass)), uint64_t(sizeof(BppProperty)), uint64_t(sizeof(BppFunction)), uint64_t(sizeof(BppScript)), uint64_t(sizeof(AActor)), uint64_t(sizeof(APawn)), uint64_t(sizeof(ACharacter)),
                                uint64_t(sizeof(UWorld)), uint64_t(sizeof(UActorComponent)), uint64_t(sizeof(USceneComponent)), uint64_t(sizeof(UAnimationComponent)), uint64_t(sizeof(UCharacterMovementComponent)), uint64_t(sizeof(FHitResult)),
                                uint64_t(sizeof(BPP::SceneEditor::Scene)), uint64_t(sizeof(BPP::SceneEditor::Component)), uint64_t(sizeof(Object)), uint64_t(sizeof(BPP::UserWidget)), uint64_t(sizeof(BPP::Button)), uint64_t(sizeof(BPP::ListView))})
        hash = (hash ^ size) * 1099511628211ull;
    return hash;
}
}
