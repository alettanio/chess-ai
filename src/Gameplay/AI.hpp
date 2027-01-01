#pragma once
/*
 * Characters without a player: ways around walls, senses, plans and groups.
 *
 *     BppClass()
 *     class AGuard : public ACharacter {
 *     public:
 *         AGuard() {
 *             bPlayerControlled = false;
 *             Navigation = CreateDefaultSubobject<UNavigationComponent>("Navigation");
 *             Senses = CreateDefaultSubobject<UPerceptionComponent>("Senses");        // sees actors with the tag Player
 *             Mind = CreateDefaultSubobject<UBehaviorComponent>("Mind");
 *             Mind->Tree = "Guard";                                                   // made in the behavior tree editor
 *             Mind->Group = "Gate";
 *         }
 *         BppFunction()
 *         bool Shoot() { ... return true; }                                           // the task Call Function runs it
 *         UNavigationComponent* Navigation; UPerceptionComponent* Senses; UBehaviorComponent* Mind;
 *     };
 *
 * The ground is found by itself: every Static collider counts. Details > Object > Navigation changes the role of an object.
 */
#include "AI/BehaviorTree.hpp"
#include "AI/Crowd.hpp"
#include "AI/Steering.hpp"
#include "Core/Systems/TaskGraph.hpp"
#include "Gameplay/Components.hpp"
#include "Gameplay/Framework.hpp"
#include "Core/ReflectionMarkers.hpp"

class UNavigationComponent;
class UPerceptionComponent;
class UBehaviorComponent;

/** @brief Sound, or anything else that others may notice. */
struct FNoise { FVector Location; float Range = 10; std::string Tag; TWeakObjectPtr<AActor> Source; float Time = 0; };
/** @brief Question for UAISystem::FindPlaces. */
struct FPlaceQuery {
    enum class EPlaces : uint8_t { Grid, Ring, Tagged };
    enum class ESight : uint8_t { Any, MustSee, MustHide };
    enum class EBest : uint8_t { NearestToMe, FarthestFromThat, NearestToThat, Random };
    FVector Around;                         ///< Middle of the search.
    FVector Me;                             ///< Where the way begins.
    EPlaces Places = EPlaces::Grid;
    float Radius = 10, Spacing = 2;
    std::string Tag;                        ///< For Tagged.
    FVector That;                           ///< Point that distances and sight refer to.
    const AActor* Ignore[2]{nullptr, nullptr};
    float Nearest = 0, Farthest = 0;        ///< Allowed distances to That. A Farthest of 0 does not matter.
    ESight Sight = ESight::Any;
    EBest Best = EBest::NearestToMe;
    bool bReachable = true;
    /** Own judgement: below 0 refuses a place, otherwise it is multiplied with the score. */
    std::function<float(const FVector&)> Judge;
};
struct FFoundPlace { FVector Location; float Score = 0; };

/** @brief Actors that act together. The group exists as long as somebody is in it. */
class BPP_GAMEPLAY FAIGroup {
public:
    std::string Name;
    /** Values that every member can read, and that the task Tell Group writes. */
    std::shared_ptr<FBlackboard> Board = std::make_shared<FBlackboard>();
    std::vector<AActor*> GetMembers() const;
    size_t Num() const;
    /** @brief The member that joined first. */
    AActor* GetLeader() const;
    /** @brief Only so many members may do something at the same time, for example attack. Give it back with Return. */
    bool Take(const std::string& Token, const AActor* Member, int Most = 1);
    void Return(const std::string& Token, const AActor* Member);
    /** @brief Place of a member behind the leader: a wedge with the given distance. */
    FVector FormationPlace(const AActor* Member, float Spacing = 2) const;
private:
    friend class UAISystem;
    std::vector<TWeakObjectPtr<AActor>> members;
    std::map<std::string, std::vector<TWeakObjectPtr<AActor>>> tokens;
};

/** @brief Navigation, noises and groups of a level. It exists by itself: GetWorld()->GetSubsystem<UAISystem>(). */
BppClass(Category="AI")
class BPP_GAMEPLAY UAISystem : public UWorldSubsystem {
public:
    /** @brief The system of the running game, or null. */
    static UAISystem* Get();

    // ---- Navigation ----
    /** @brief The mesh is built in the background as soon as somebody asks. False until it is there. */
    BppFunction(Category="AI")
    bool IsNavigationReady();
    /** @brief The present mesh. It never changes, a newer one takes its place. */
    std::shared_ptr<const FNavMesh> GetMesh();
    /** @brief Shortest way. Searching takes a moment in large levels, so use FindPathLater for many. */
    FNavPath FindPath(const FVector& From, const FVector& To, const FNavFilter* Filter = nullptr);
    TTask<FNavPath> FindPathLater(const FVector& From, const FVector& To, const FNavFilter* Filter = nullptr);
    /** @brief Nearest place on the mesh. False when there is none within reach. */
    bool ProjectPoint(const FVector& Point, FVector& Result, const FVector& Reach = FVector(1, 2, 1));
    bool RandomReachablePoint(const FVector& Middle, float Radius, FVector& Result);
    bool CanReach(const FVector& From, const FVector& To);
    /** @brief Costs of the areas from the project settings. */
    static FNavFilter UsualCosts();

    // ---- Places ----
    /** @brief Places that fit a question, the best one first. */
    std::vector<FFoundPlace> FindPlaces(const FPlaceQuery& Query, size_t Most = 1);

    // ---- Events ----
    /** @brief Everybody with a hearing range that reaches this place notices it. */
    void MakeNoise(const FVector& Location, float Range, const std::string& Tag = "Noise", AActor* Source = nullptr);
    const std::vector<FNoise>& GetNoises() const { return noises; }

    // ---- Groups ----
    FAIGroup* GetGroup(const std::string& Name);
    FAIGroup* Join(const std::string& Name, AActor* Member);
    void Leave(const std::string& Name, const AActor* Member);

    FCrowd& GetCrowd() { return crowd; }
    /** @brief Lines for the editor: paths and senses, see EPhysicsView. */
    /** @brief All places were moved by this much, see UWorldPartition. */
    void ShiftOrigin(const FVector& Shift);
    void DebugShapes(uint32_t Flags, std::vector<OverlayShape>& Shapes) const;
protected:
    void Tick(float DeltaTime) override;
private:
    friend class UNavigationComponent;
    friend class UPerceptionComponent;
    bool wanted = false;
    FCrowd crowd;
    std::vector<UNavigationComponent*> walkers;
    std::vector<FNoise> noises;
    std::map<std::string, std::unique_ptr<FAIGroup>> groups;
};

/** @brief Moves its actor along the navigation mesh and around others. Without a mesh it walks straight. */
BppClass(Category="AI")
class BPP_GAMEPLAY UNavigationComponent : public UActorComponent {
public:
    /** Units per second. 0 takes the speed of the character, or 4 for other actors. */
    BppProperty(Min=0, Max=100, Category="Navigation")
    float Speed = 0;
    BppProperty(Min=.05, Max=10, Category="Navigation")
    float Radius = .4f;
    /** Walk around other actors with this component. */
    BppProperty(Category="Navigation")
    bool bAvoidOthers = true;
    /** 1 expects that the others step aside, 0 always steps aside itself. */
    BppProperty(Min=0, Max=1, Category="Navigation")
    float Priority = .5f;
    /** Turn to the way while walking, in degrees per second. Characters turn by themselves. */
    BppProperty(Min=0, Max=3600, Category="Navigation")
    float TurnSpeed = 540;
    /** Seconds without getting nearer until the way counts as blocked. */
    BppProperty(Min=.1, Max=60, Category="Navigation")
    float BlockedTime = 1.5f;
    /** Going as near as possible also counts as reached. */
    BppProperty(Category="Navigation")
    bool bAllowPartialPath = false;
    BppProperty(Category="Navigation")
    bool bDrawPath = false;

    TMulticastDelegate<EPathResult> OnMoveFinished;
    /** A link begins: its name, its start and its end. Return true to move the actor yourself and call FinishLink. */
    std::function<bool(const std::string&, const FVector&, const FVector&)> OnLink;

    /** @brief Walk to a place. Acceptance is how near is near enough. */
    void MoveTo(const FVector& Goal, float Acceptance = .5f);
    /** @brief Walk to an actor. With bFollow it goes on until StopMovement. */
    void MoveToActor(AActor* Goal, float Acceptance = 1.5f, bool bFollow = false);
    BppFunction(Category="Navigation")
    void StopMovement();
    BppFunction(Category="Navigation")
    bool IsMoving() const { return moving; }
    /** @brief Units that are left, 0 when it stands. */
    BppFunction(Category="Navigation")
    float GetRemainingDistance() const;
    /** @brief Make a kind of ground more expensive for this actor only. 0 forbids it. */
    BppFunction(Category="Navigation")
    void SetAreaCost(std::string Area, float Cost);
    void FinishLink();
    bool IsOnLink() const { return link != 0; }
    const FNavPath& GetPath() const { return path; }
    FVector GetVelocity() const { return velocity; }
protected:
    void OnRegister() override;
    void OnUnregister() override;
    void TickComponent(float DeltaTime) override;
private:
    friend class UAISystem;
    int agent = -1;
    FVector goal, velocity, asked, linkFrom, linkTo;
    TWeakObjectPtr<AActor> target;
    TTask<FNavPath> search;
    FNavPath path;
    FNavFilter filter;
    bool moving = false, follows = false, targeted = false, searching = false, straight = false, ownLink = false, ownFilter = false;
    friend class UAISystem;
    float acceptance = .5f, nearest = 0, waited = 0, since = 0, linkTime = 0;
    uint32_t link = 0;
    FVector Feet() const;
    float MaxSpeed() const;
    void Ask();
    void Finish(EPathResult result);
    void Before(FCrowd& crowd, const FNavMesh& mesh, float seconds);
};

/** @brief Something that was seen, heard or felt. */
struct FPerceived {
    TWeakObjectPtr<AActor> Actor;           ///< Null for a noise without a source.
    FVector LastLocation, LastVelocity;
    bool bVisible = false;
    float Age = 0;                          ///< Seconds since it was last noticed.
    std::string Sense;                      ///< "Sight", "Hearing" or "Damage".
};
/** @brief Sees and hears. It remembers where a target was last seen. */
BppClass(Category="AI")
class BPP_GAMEPLAY UPerceptionComponent : public UActorComponent {
public:
    /** Actors with one of these tags are noticed. */
    BppProperty(Category="Sight")
    std::vector<std::string> Targets = {"Player"};
    BppProperty(Min=0, Max=1000, Category="Sight")
    float SightRange = 20;
    /** A target that was seen stays visible up to this distance. */
    BppProperty(Min=0, Max=1000, Category="Sight")
    float LoseRange = 25;
    /** Whole angle of view in degrees. */
    BppProperty(Min=1, Max=360, Category="Sight")
    float SightAngle = 110;
    BppProperty(Min=-5, Max=10, Category="Sight")
    float EyeHeight = .6f;
    /** Noises are heard when their range and this one meet. 0 is deaf. */
    BppProperty(Min=0, Max=1000, Category="Hearing")
    float HearingRange = 15;
    /** Seconds after which something that is gone is forgotten. */
    BppProperty(Min=0, Max=600, Category="Memory")
    float MemorySeconds = 8;
    /** Seconds between two looks. Different characters look in different frames. */
    BppProperty(Min=0, Max=10, Category="Sight")
    float Interval = .15f;
    BppProperty(Category="Sight")
    bool bDrawSenses = false;

    TMulticastDelegate<AActor*> OnSeen;
    TMulticastDelegate<AActor*> OnLost;
    TMulticastDelegate<const FNoise&> OnHeard;

    /** @brief The nearest visible target, or the one that was noticed last. */
    AActor* GetTarget() const;
    const std::vector<FPerceived>& GetPerceived() const { return perceived; }
    const FPerceived* Find(const AActor* Actor) const;
    bool CanSee(const AActor* Actor) const;
    /** @brief The actor was hurt by somebody, whom it notices now. */
    void ReportDamage(AActor* By);
    BppFunction(Category="AI")
    void ForgetAll() { perceived.clear(); }
protected:
    void BeginPlay() override;
    void TickComponent(float DeltaTime) override;
private:
    friend class UAISystem;
    std::vector<FPerceived> perceived;
    float wait = 0, heard = 0;
    bool InSight(const AActor* actor, float range, float angle) const;
    FPerceived& Notice(AActor* actor, const FVector& place, const char* sense);
    void Write();
};

/** What a task of a game gets: the actor and everything about the node. bStart is true in the first step. */
struct FBehaviorTaskCall { AActor& Actor; UBehaviorComponent& Mind; FBehaviorContext& Context; bool bStart; };
/**
 * @brief A task written in C++ that appears in the editor.
 *
 *     static FBehaviorTask Reload("Reload", "Fills the weapon", {{"Seconds", FBehaviorField::EKind::Number, FJson(2.0)}}, [](FBehaviorTaskCall& Call) {
 *         return Call.Context.time >= Call.Context.Number("Seconds") ? EBehaviorResult::Succeeded : EBehaviorResult::Running;
 *     });
 */
class BPP_GAMEPLAY FBehaviorTask {
public:
    using FFunction = std::function<EBehaviorResult(FBehaviorTaskCall&)>;
    FBehaviorTask(const std::string& Name, const std::string& Help, std::vector<FBehaviorField> Fields, FFunction Function);
    static const FFunction* Find(const std::string& Name);
};

/** @brief Behavior trees as assets. */
class BPP_GAMEPLAY FBehaviorAssets {
public:
    /** @brief Null when there is no such tree. Loaded trees are shared until an asset changes. */
    static std::shared_ptr<const FBehaviorTree> Load(const std::string& Name);
    static bool Save(const std::string& Name, const FBehaviorTree& Tree);
    /** @brief The editor shows a tree that is not saved yet. Null returns to the file. */
    static void Preview(const std::string& Name, std::shared_ptr<const FBehaviorTree> Tree);
    /** @brief Grows when any tree has changed. */
    static uint64_t Revision();
};

/** @brief Follows a behavior tree. Tasks use the navigation and perception components of the same actor. */
BppClass(Category="AI")
class BPP_GAMEPLAY UBehaviorComponent : public UActorComponent, private IBehaviorHost {
public:
    BppProperty(Category="Behavior")
    TAssetRef<EAssetType::BehaviorTree> Tree;
    /** Members of a group share a blackboard. Empty is no group. */
    BppProperty(Category="Behavior")
    std::string Group;
    /** Seconds between two steps. 0 thinks in every frame. */
    BppProperty(Min=0, Max=5, Category="Behavior")
    float Interval = .05f;

    /** @brief Begin another tree. An empty name only stops. */
    BppFunction(Category="AI")
    void RunTree(std::string Name);
    BppFunction(Category="AI")
    void StopTree();
    BppFunction(Category="AI")
    void SetNumber(std::string Key, float Value) { board.Set(Key, FBoardValue(Value)); }
    BppFunction(Category="AI")
    void SetToggle(std::string Key, bool Value) { board.Set(Key, FBoardValue(Value)); }
    BppFunction(Category="AI")
    void SetText(std::string Key, std::string Value) { board.Set(Key, FBoardValue(Value)); }
    void SetPlace(const std::string& Key, const FVector& Value) { board.Set(Key, FBoardValue(glm::vec3(Value))); }
    void SetActor(const std::string& Key, AActor* Value);
    AActor* GetActor(const std::string& Key) const;
    /** @brief Place of a value: its own, or that of the actor it names. */
    bool GetPlace(const std::string& Key, FVector& Result) const;
    FBlackboard& GetBlackboard() { return board; }
    const FBlackboard& GetBlackboard() const { return board; }
    const FBehaviorRunner& GetRunner() const { return runner; }
    FAIGroup* GetGroup() const;
protected:
    void BeginPlay() override;
    void EndPlay() override;
    void TickComponent(float DeltaTime) override;
private:
    FBehaviorRunner runner;
    FBlackboard board;
    float passed = 0;
    uint64_t revision = 0;
    std::string running;
    EBehaviorResult StartTask(FBehaviorContext& context) override;
    EBehaviorResult TickTask(FBehaviorContext& context) override;
    void StopTask(FBehaviorContext& context) override;
    void RunService(FBehaviorContext& context) override;
    bool Check(FBehaviorContext& context) override;
    std::shared_ptr<const FBehaviorTree> LoadTree(const std::string& name) override { return FBehaviorAssets::Load(name); }
    float Random() override { return FMath::FRand(); }
    UNavigationComponent* Walker();
    bool CallFunction(const std::string& name, const std::string& value, bool& result);
    bool FindPlace(FBehaviorContext& context);
};
