#pragma once
#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "PTFaceAnim.generated.h"

// Facial emotion states driven by live villager mood, morale, health, fear, combat, and rituals.
enum class EPTFaceEmotion : uint8
{
	Neutral = 0,
	Happy,
	Angry,
	Fear,
	Sad,
	Pain,
	Awe,
	Count
};

// S17 + Dec 19: Runs on ALL people (adults and children) with Face->AddTickPrerequisiteComponent(Body).
// Copies the body's same-frame bone-space pose onto shared bones (eliminating neck seam / 1-frame lag),
// applies child facial proportions when Kid > 0, and drives live facial emotions, talking, and blinking
// on the MetaHuman FACIAL_* rig.
struct FPTFaceAnimProxy : public FAnimInstanceProxy
{
	FPTFaceAnimProxy() {}
	FPTFaceAnimProxy(UAnimInstance* I) : FAnimInstanceProxy(I) {}
	TArray<FTransform> BodyLocal;   // body bone-space pose, copied on the game thread
	TArray<int32> FaceToBody;       // face mesh bone index -> body bone index (or -1)
	TArray<FQuat> RefParentCS;      // cached reference-pose component-space rotation of each bone's parent
	float Kid = 0.f;                // 0 adult .. 1 newborn
	float EmW[(int32)EPTFaceEmotion::Count] = { 1.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f };
	float TalkW = 0.f;
	float FaceTime = 0.f;
	uint32 FaceSeed = 0u;
	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;
};

UCLASS(Transient, NotBlueprintable)
class UPTFaceAnim : public UAnimInstance
{
	GENERATED_BODY()
public:
	float Kid = 0.f;
	EPTFaceEmotion Emotion = EPTFaceEmotion::Neutral;
	float EmotionStrength = 0.f;
	float TalkStrength = 0.f;
	uint32 FaceSeed = 0u;
	TWeakObjectPtr<USkeletalMeshComponent> Source;
	TArray<int32> Map;
	TArray<FQuat> RefParentCS;
	TWeakObjectPtr<USkeletalMesh> MapFace, MapBody;
protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override { return new FPTFaceAnimProxy(this); }
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* P) override { delete P; }
};

