#pragma once
/* Particle effects such as fire, smoke, sparks and explosions. */
#include "Gameplay/World.hpp"
#include "Core/ReflectionMarkers.hpp"

/** @brief Look and movement of the particles of one effect. The functions at the end return finished effects. */
struct BPP_GAMEPLAY FParticleSettings {
    float Rate = 30;                    ///< New particles per second.
    int Burst = 0;                      ///< Particles that appear at once at the start.
    float Duration = 0;                 ///< Seconds until no new ones appear. 0 never ends. An effect with only a burst ends by itself.
    int MaxParticles = 2000;
    float LifeTimeMin = 1, LifeTimeMax = 2;
    FVector Velocity{0, 1, 0};          ///< Along the axes of the effect, in units per second.
    float Spread = .3f;                 ///< Random speed in every direction.
    float SpawnRadius = .1f;            ///< They appear inside of this ball.
    FVector Acceleration;               ///< In the world, for example {0, -9.81, 0} for heavy sparks.
    float Drag = 0;                     ///< Part of the speed that is lost per second.
    float StartSize = .2f, EndSize = .4f;
    FLinearColor StartColor{1, 1, 1, 1}, EndColor{1, 1, 1, 0};
    float Brightness = 1;               ///< Above 1 it glows.
    float Glow = 0;                     ///< 1 adds light like fire, 0 covers like smoke.
    float Spin = 0;                     ///< Largest random turn in degrees per second.
    float Hardness = 0;                 ///< 1 are round dots with a sharp edge.
    std::string Texture;                ///< File in Engine/assets/texture. Empty is a soft dot.
    static FParticleSettings Fire();
    static FParticleSettings Smoke();
    static FParticleSettings Sparks();
    static FParticleSettings Explosion();
    static FParticleSettings Snow();
};

/**
 * @brief Effect that can be added to any object in Details, without code.
 * Subclasses can change Settings in BeginPlay before they call AParticleEmitter::BeginPlay.
 */
BppClass(Category="Effects")
class BPP_GAMEPLAY AParticleEmitter : public AActor {
public:
    /** 0 fire, 1 smoke, 2 sparks, 3 explosion, 4 snow. */
    BppProperty(Min=0, Max=4, Category="Effect")
    int Effect = 0;
    /** Size of the whole effect. */
    BppProperty(Min=0.01, Max=100, Category="Effect")
    float Scale = 1;
    /** Factor for the number of particles. */
    BppProperty(Min=0, Max=20, Category="Effect")
    float Amount = 1;
    /** Begin together with the game. */
    BppProperty(Category="Effect")
    bool bAutoActivate = true;
    /** The object itself is not visible. */
    BppProperty(Category="Effect")
    bool bHideObject = true;

    BppFunction(Category="Effect")
    void Activate();
    /** @brief No new particles appear. The present ones live on. */
    BppFunction(Category="Effect")
    void Deactivate();
    FParticleSettings Settings;
protected:
    void BeginPlay() override;
    void EndPlay() override;
    void OnReloaded() override;
    void OnAcquired() override;
    void OnReleased() override;
private:
    uint32_t handle = 0;
};
