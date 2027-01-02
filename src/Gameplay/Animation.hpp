#pragma once
/*
 * Characters with bones in a game.
 *
 *     BppClass()
 *     class AKnight : public ACharacter {
 *     public:
 *         AKnight() {
 *             Body = CreateDefaultSubobject<UAnimationComponent>("Body");
 *             Body->Model = "Knight";                        // appears inside of the capsule
 *             Body->Graph = "Knight movement";
 *             Body->RelativeLocation = {0, -1, 0};
 *         }
 *         void BeginPlay() override {
 *             ACharacter::BeginPlay();
 *             Body->OnNotify.Add([this](const std::string& Name, bool bBegin) { if (Name == "Step") PlayStepSound(); });
 *         }
 *         void Tick(float DeltaTime) override {
 *             ACharacter::Tick(DeltaTime);
 *             Body->SetNumber("Speed", GetVelocity().Size());
 *             if (Input.WasPressed(EKeys::F)) Body->PlayMontage("Attack");
 *         }
 *         UAnimationComponent* Body;
 *     };
 */
#include "Animation/AnimationAssets.hpp"
#include "Gameplay/Components.hpp"
#include "Core/ReflectionMarkers.hpp"

/** @brief Controls the bones of an actor. Without a Model it moves the object of the actor itself. */
BppClass(Category="Components")
class BPP_GAMEPLAY UAnimationComponent : public USceneComponent {
public:
    /** A model with bones that appears at the place of the component. Empty uses the object of the actor. */
    BppProperty(Category="Animation")
    TAssetRef<EAssetType::Model> Model;
    /** Animation graph. Empty plays the clip. */
    BppProperty(Category="Animation")
    TAssetRef<EAssetType::AnimationGraph> Graph;
    BppProperty(Category="Animation")
    TAssetRef<EAssetType::Animation> Clip;
    /** Clips with movement of the root move the actor. */
    BppProperty(Category="Animation")
    bool bRootMotion = true;
    BppProperty(Min=0, Max=10, Category="Animation")
    float Speed = 1;

    // ---- Events ----
    /** Name of the event, and whether it begins or ends. Events without a length only begin. */
    TMulticastDelegate<const std::string&, bool> OnNotify;
    TMulticastDelegate<const std::string&> OnMontageEnded;

    // ---- One clip ----
    /** @brief Play a clip instead of the graph. False if there is none. */
    BppFunction(Category="Animation")
    bool PlayAnimation(std::string Name, bool bLoop = true, float PlaySpeed = 1, float Blend = .2f);
    /** @brief Go back to the graph. */
    BppFunction(Category="Animation")
    void StopAnimation();
    BppFunction(Category="Animation")
    bool HasAnimationEnded() const;

    // ---- Variables of the graph ----
    BppFunction(Category="Animation")
    void SetNumber(std::string Name, float Value);
    BppFunction(Category="Animation")
    void SetToggle(std::string Name, bool Value);
    /** @brief On until a transition has used it. */
    BppFunction(Category="Animation")
    void SetTrigger(std::string Name);
    /** @brief A place of the world for Look At and IK nodes. */
    void SetPlace(const std::string& Name, const FVector& World);
    void ClearPlace(const std::string& Name);
    BppFunction(Category="Animation")
    float GetNumber(std::string Name) const;
    /** @brief Name of the present state of a state machine. */
    BppFunction(Category="Animation")
    std::string GetState(std::string Machine) const;

    // ---- Montages ----
    BppFunction(Category="Animation")
    bool PlayMontage(std::string Name, float Rate = 1, std::string Section = "");
    /** @brief Play a clip once over everything else, without a montage in the graph. */
    bool PlayMontageClip(const std::string& ClipName, const std::string& Slot = "Body", float BlendIn = .15f, float BlendOut = .2f, float Rate = 1);
    BppFunction(Category="Animation")
    void StopMontage(std::string Name = "", float Blend = -1);
    BppFunction(Category="Animation")
    bool JumpToSection(std::string Montage, std::string Section);
    BppFunction(Category="Animation")
    bool IsMontagePlaying(std::string Name = "") const;

    // ---- Bones and morph targets ----
    /** @brief Turn a bone in addition to the animation. */
    void SetBoneRotation(const std::string& Bone, const FRotator& Rotation, float Amount = 1);
    void ClearBone(const std::string& Bone);
    /** @brief Place of a bone in the world. The place of the actor if there is no such bone. */
    FTransform GetBoneTransform(const std::string& Bone) const;
    FVector GetBoneLocation(const std::string& Bone) const { return GetBoneTransform(Bone).Location; }
    /** @brief An actor follows a bone from now on, for example a sword. It keeps its present place unless bSnap is true. */
    bool AttachActor(AActor* Actor, const std::string& Bone, bool bSnap = true);
    void DetachActor(AActor* Actor);
    BppFunction(Category="Animation")
    void SetMorphTarget(std::string Name, float Value);
    BppFunction(Category="Animation")
    float GetMorphTarget(std::string Name) const;
    /** @brief Movement of the root in this frame, in the world. */
    FVector GetRootMotion() const { return moved; }

    // ---- Ragdoll ----
    /** @brief The bones fall like connected bodies from now on. The animation stops. */
    BppFunction(Category="Animation")
    bool StartRagdoll(float Mass = 70);
    /** @brief The animation moves the bones again. */
    BppFunction(Category="Animation")
    bool StopRagdoll();
    BppFunction(Category="Animation")
    bool IsRagdoll() const;
    /** @brief Push the body part that is nearest to a point. */
    void PushRagdoll(const FVector& Point, const FVector& Impulse);

    /** @brief Index of the object with the bones in the scene, or -1. */
    int GetObject() const;
    FAnimationPlayer* GetPlayer() const;
protected:
    void OnRegister() override;
    void OnUnregister() override;
    void UpdateScene() override;
    void AfterAnimation() override;
private:
    std::vector<uint32_t> made;                 ///< Objects of the model.
    std::vector<std::string> montages;          ///< Those that played in the last frame.
    std::string shownGraph, shownClip, own;
    float shownSpeed = 1;
    FVector moved;
    void Apply();
};
