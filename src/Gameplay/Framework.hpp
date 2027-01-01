#pragma once
/*
 * Who plays, by which rules, and what is remembered (Unreal game framework).
 *
 *     BppClass()
 *     class AMyMode : public AGameMode {
 *     public:
 *         AMyMode() { DefaultPawnClass = "Hero"; PlayerControllerClass = "AMyController"; }
 *     protected:
 *         void BeginPlay() override { AGameMode::BeginPlay(); Print("The match begins"); }
 *     };
 *
 * One class deriving from AGameMode in the scripts is enough: it starts together with the game. Without one nothing here is
 * created, except the game instance and subsystems.
 *
 *   AGameMode                 rules: spawns the pawn of the player at an object with the tag PlayerStart
 *   APlayerController         keys of the player. It stays when the pawn dies
 *   AAIController             moves a pawn without a player
 *   AGameState, APlayerState  numbers of the match and of one player
 *   UGameInstance             lives from Play to Stop, also while levels change
 *   UWorldSubsystem           one of each class for every level, made by itself. UGameInstanceSubsystem: one for the whole game
 */
#include "Gameplay/Character.hpp"
#include "Core/ReflectionMarkers.hpp"

/** @brief Part of a level that is no object in the scene. */
BppClass(Abstract, Category="Framework")
class BPP_GAMEPLAY AInfo : public UObject {
public:
    UWorld* GetWorld() const { return ::GetWorld(); }
    bool bCanEverTick = true;
protected:
    virtual void BeginPlay() {}
    virtual void Tick(float DeltaTime) { (void)DeltaTime; }
    virtual void EndPlay() {}
    /** @brief Connect keys to functions. Called before BeginPlay and again after new code was loaded. */
    virtual void SetupInput(FInputComponent& Input) { (void)Input; }
private:
    friend class UWorld;
    std::unique_ptr<FInputComponent> InputComponent;
};

/** @brief Numbers of one player. */
BppClass(Category="Framework")
class BPP_GAMEPLAY APlayerState : public AInfo {
public:
    BppProperty(Category="Player")
    std::string PlayerName = "Player";
    BppProperty(Category="Player")
    int Score = 0;
    BppFunction(Category="Player")
    void AddScore(int Points) { Score += Points; }
};
BppEnum()
enum class EMatchState { WaitingToStart, InProgress, Ended };
/** @brief Numbers of the whole match. */
BppClass(Category="Framework")
class BPP_GAMEPLAY AGameState : public AInfo {
public:
    BppProperty(Category="Match")
    EMatchState MatchState = EMatchState::WaitingToStart;
    /** Seconds since the match began. */
    BppProperty(Category="Match")
    float MatchTime = 0;
protected:
    void Tick(float DeltaTime) override { if (MatchState == EMatchState::InProgress) MatchTime += DeltaTime; }
};

/** @brief Controls a pawn. The pawn may die and be replaced, the controller stays. */
BppClass(Abstract, Category="Framework")
class BPP_GAMEPLAY AController : public AInfo {
public:
    /** @brief Take control. The last controller of the pawn loses it. */
    void Possess(APawn* Pawn);
    void UnPossess();
    /** @brief Null after the pawn was destroyed. */
    APawn* GetPawn() const { return pawn.Get(); }
    template<class T> T* GetPawn() const { return dynamic_cast<T*>(pawn.Get()); }
    FRotator GetControlRotation() const { const auto* own = GetPawn(); return own ? own->GetControlRotation() : last; }
    void SetControlRotation(const FRotator& Rotation) { last = Rotation; if (auto* own = GetPawn()) own->SetControlRotation(Rotation); }
protected:
    virtual void OnPossess(APawn* Pawn) { (void)Pawn; }
    virtual void OnUnPossess() {}
private:
    TWeakObjectPtr<APawn> pawn;
    FRotator last;
};
BppClass(Category="Framework")
class BPP_GAMEPLAY APlayerController : public AController {
public:
    APlayerState* PlayerState = nullptr;
    void SetShowMouseCursor(bool bShow) { if (GetWorld()) GetWorld()->SetMouseLocked(!bShow); }
    /** @brief First thing with physics under the mouse. */
    bool GetHitResultUnderCursor(FHitResult& Hit, float MaxDistance = 1000) const;
};

BppEnum()
enum class EPathResult { Reached, Blocked, Aborted };
/** @brief Moves a pawn without a player. It uses the navigation mesh of the level, or walks straight where there is none. See AI.hpp for senses and behavior trees. */
BppClass(Category="Framework")
class BPP_GAMEPLAY AAIController : public AController {
public:
    /** @brief Walk to a place. OnMoveCompleted tells how it ended. */
    void MoveToLocation(const FVector& Goal, float AcceptanceRadius = .5f);
    /** @brief Follow an actor until StopMovement, or until it is reached when bStop is true. */
    void MoveToActor(AActor* Goal, float AcceptanceRadius = 1.5f, bool bStop = false);
    void StopMovement();
    bool IsMoving() const;
    /** @brief The component that moves the pawn. It is added when it is needed. */
    class UNavigationComponent* GetNavigation() const;
    /** @brief Keep looking at something. Null looks along the way. */
    void SetFocus(AActor* Actor) { focus = Actor; }
    /** @brief Nothing with physics stands between the pawn and the other actor. */
    bool LineOfSightTo(const AActor* Other, float MaxDistance = 1000) const;
    TMulticastDelegate<AAIController*, EPathResult> OnMoveCompleted;
    /** Seconds without getting closer until the way counts as blocked. */
    float BlockedTime = 1.5f;
protected:
    void Tick(float DeltaTime) override;
private:
    TWeakObjectPtr<AActor> focus;
    TWeakObjectPtr<APawn> walker;           ///< Pawn whose movement is reported.
    bool moving = false;
    void Finish(EPathResult result);
    void Listen();
};

/** @brief Rules of the game. */
BppClass(Abstract, Category="Framework")
class BPP_GAMEPLAY AGameMode : public BppScript {
public:
    /** Classes by name. An empty pawn class spawns nothing. */
    BppProperty(Category="Classes")
    std::string DefaultPawnClass;
    BppProperty(Category="Classes")
    std::string PlayerControllerClass = "APlayerController";
    BppProperty(Category="Classes")
    std::string PlayerStateClass = "APlayerState";
    BppProperty(Category="Classes")
    std::string GameStateClass = "AGameState";
    /** The match begins together with the level. Otherwise call StartMatch. */
    BppProperty(Category="Match")
    bool bStartMatchAtOnce = true;

    UWorld* GetWorld() const { return ::GetWorld(); }
    AGameState* GetGameState() const { return state; }
    APlayerController* GetPlayerController() const { return player; }
    BppFunction(Category="Match")
    void StartMatch();
    BppFunction(Category="Match")
    void EndMatch();
    /** @brief Give the player a new pawn at a start. The old one is destroyed. */
    BppFunction(Category="Match")
    void RestartPlayer();
protected:
    /** @brief Controller, states and the pawn exist already. */
    virtual void BeginPlay() {}
    virtual void Tick(float DeltaTime) { (void)DeltaTime; }
    virtual void EndPlay() {}
    /** @brief A random object with the tag PlayerStart. Without one the pawn appears one unit above the origin. */
    virtual FTransform ChoosePlayerStart();
    virtual void OnMatchStarted() {}
    virtual void OnMatchEnded() {}
private:
    friend class UWorld;
    AGameState* state = nullptr;
    APlayerController* player = nullptr;
    void OnStart() final;
    void OnUpdate(float Seconds) final { Tick(Seconds); }
    void OnStop() final { EndPlay(); }
};

/** @brief Remembers things while levels change. The first class in the scripts that derives from it is used. */
BppClass(Category="Framework")
class BPP_GAMEPLAY UGameInstance : public UObject {
public:
    UWorld* GetWorld() const { return ::GetWorld(); }
protected:
    /** @brief Once when the game starts. */
    virtual void Init() {}
    /** @brief Every time a level has begun. */
    virtual void OnLevelStarted() {}
    virtual void Shutdown() {}
private:
    friend class UWorld;
};
BppClass(Abstract, Category="Framework")
class BPP_GAMEPLAY USubsystem : public UObject {
public:
    UWorld* GetWorld() const { return ::GetWorld(); }
protected:
    /** @brief Before any actor begins. */
    virtual void Initialize() {}
    virtual void Deinitialize() {}
    /** @brief Every frame, before the actors. */
    virtual void Tick(float DeltaTime) { (void)DeltaTime; }
private:
    friend class UWorld;
};
BppClass(Abstract, Category="Framework")
class BPP_GAMEPLAY UWorldSubsystem : public USubsystem {};
BppClass(Abstract, Category="Framework")
class BPP_GAMEPLAY UGameInstanceSubsystem : public USubsystem {};
