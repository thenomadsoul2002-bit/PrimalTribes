#pragma once
#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "PTPersonAnim.generated.h"

class UAnimSequence;

/** Native villager anim: loops one sequence and applies per-bone proportion scaling (child bodies: big head, short limbs). */
struct FPTPersonAnimProxy : public FAnimInstanceProxy
{
	FPTPersonAnimProxy() {}
	FPTPersonAnimProxy(UAnimInstance* I) : FAnimInstanceProxy(I) {}
	UAnimSequence* Seq = nullptr; UAnimSequence* LastSeq = nullptr;
	float Time = 0.f, Rate = 1.f;
	/** crossfade from the previous base clip (idle <-> walk <-> run) instead of popping to frame 0 */
	UAnimSequence* FadeSeq = nullptr; float FadeTime = 0.f, FadeRate = 1.f, FadeW = 0.f, FadeDur = 0.25f;
	/** leg swing amplitude on locomotion clips (1 = as authored): a calm walk takes shorter steps than the brisk walk clip */
	float StrideS = 1.f, StrideCur = 1.f;
	int32 Act = 0, PrevAct = 0; float ActW = 0.f, PrevW = 0.f, ActT = 0.f, ActRate = 1.f; uint32 Var = 0;
	void ApplyAction(FPoseContext& Output, int32 A, float W, float T);
	bool bNoLoop = false; bool bDieProc = false; float DeadT = 0.f; UAnimSequence* OneShot = nullptr; int32 OneSerial = 0; float OneT = 0.f; int32 IKMode = 0; float IKGrip = 0.f;
	int32 StartSerial = 0; // last UPTPersonAnim::StartAt request applied
	void HandIK(FPoseContext& Output);
	float HeadS = 1.f, SpineS = 1.f, ArmS = 1.f, LegS = 1.f, Girth = 1.f, ShoulderW = 1.f, FootS = 1.f;
	float HandS = 1.f, HipW = 1.f, BellyS = 1.f, LimbSlim = 1.f, NeckS = 1.f, TorsoW = 1.f, NeckW = 1.f; float Preg = 0.f; float Soft = 0.f; /* child: flatten muscle helper joints 0..1 */ int32 Stump = 0;
	bool bChestPhys = false; float MoveSpeed = 0.f; int32 CarryKind = 0; float ChestZ = 0.f, ChestVZ = 0.f, ChestX = 0.f, ChestVX = 0.f, PrevMoveSpeed = 0.f; /* demo: pregnancy belly 0..1, lost forearm */ // S28 child body: smaller hands, narrow pelvis, round belly, slim limbs, short neck
	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual void Update(float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;
};

UCLASS(Transient, NotBlueprintable)
class PRIMALTRIBES_API UPTPersonAnim : public UAnimInstance
{
	GENERATED_BODY()
public:
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> Seq;
	float Rate = 1.f; float StrideS = 1.f;
	/** S8 procedural action layer (see PTPersonAnim.cpp: 0 none, 1 chop .. 29 greet), blended over the base clip. */
	int32 Action = 0; float ActRate = 1.f; uint32 Var = 0;
	/** step 7: the action clock the anim thread used last frame (game-thread copy) and its blend weight, so sounds land on the strike */
	float MirActT = 0.f, MirActW = 0.f;
	/** hold the last frame (death), a one-shot clip blended over everything (hit react), left hand IK onto a two-handed tool */
	/** 16 Dec: procedural death - the body crumples and topples (no fall clip), DeadT runs from the moment of death */
	bool bDieProc = false;
	bool bNoLoop = false; UPROPERTY(Transient) TObjectPtr<UAnimSequence> OneShot; int32 OneSerial = 0; int32 IKMode = 0; float IKGrip = 0.f;
	float HeadS = 1.f, SpineS = 1.f, ArmS = 1.f, LegS = 1.f, Girth = 1.f, ShoulderW = 1.f, FootS = 1.f;
	float HandS = 1.f, HipW = 1.f, BellyS = 1.f, LimbSlim = 1.f, NeckS = 1.f, TorsoW = 1.f, NeckW = 1.f; float Preg = 0.f; float Soft = 0.f; /* child: flatten muscle helper joints 0..1 */ int32 Stump = 0; /* demo: pregnancy belly 0..1, lost forearm */ // S28 child body: smaller hands, narrow pelvis, round belly, slim limbs, short neck
	/** Dec 19: subtle natural clothed chest spring-damper physics (strictly adult women only: bFemale && !bChild) */
	bool bChestPhys = false; float MoveSpeed = 0.f; int32 CarryKind = 0;
	/** S32: the clips the anim thread still points at (last clip, crossfade, one-shot): held here so GC cannot free them under it (crash in Update) */
	UPROPERTY(Transient) TArray<TObjectPtr<UAnimSequence>> KeepAlive;
	void Play(UAnimSequence* S) { Seq = S; }
	/** Start the current clip at this time (seconds, wraps on looping clips): staggers idles so a crowd is not in lockstep.
	 *  Replaces Body->SetPosition, which does nothing in Animation Blueprint mode and only logged a warning. */
	float StartAt = 0.f; int32 StartSerial = 0;
	void SetStartTime(float T) { StartAt = T; ++StartSerial; }
protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override { return new FPTPersonAnimProxy(this); }
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* P) override { delete P; }
};
