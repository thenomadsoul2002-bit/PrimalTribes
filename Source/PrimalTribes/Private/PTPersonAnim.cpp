#include "PTPersonAnim.h"
#include "HAL/IConsoleManager.h"
static float GPTKidSoft = 1.f; static FAutoConsoleVariableRef CVKidSoft(TEXT("pt.kid.soft"), GPTKidSoft, TEXT("child body: muscle helper joints flattened (0 off, 1 full)"));
#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "BonePose.h"
#include "TwoBoneIK.h"
#include "Animation/AnimCurveTypes.h"
#include "Animation/AttributesRuntime.h"

static float GPTCarryF = 15.f, GPTCarryE = 140.f, GPTCarryS = 15.f; static FAutoConsoleVariableRef GPTCarryFV(TEXT("pt.carry.f"), GPTCarryF, TEXT("carry pose: right upper arm forward")), GPTCarryEV(TEXT("pt.carry.e"), GPTCarryE, TEXT("carry pose: right elbow")), GPTCarrySV(TEXT("pt.carry.s"), GPTCarryS, TEXT("carry pose: right upper arm out to the side"));
static int32 GPTAnimDbg = -1; static FAutoConsoleVariableRef CVAnimDbg(TEXT("pt.anim.dbg"), GPTAnimDbg, TEXT("log the animation state of the person with this agent id"));
static int32 GPTFootPlant = 1; static FAutoConsoleVariableRef CVFootPlant(TEXT("pt.foot.plant"), GPTFootPlant, TEXT("keep the feet on the ground under action poses (0 = hand-set pelvis drops only)"));
static float GPTStabF = -20.f, GPTStabE = 80.f; static FAutoConsoleVariableRef CVStabF(TEXT("pt.stab.f"), GPTStabF, TEXT("spear stab: right upper arm forward at rest")), CVStabE(TEXT("pt.stab.e"), GPTStabE, TEXT("spear stab: right elbow at rest"));
static int32 GPTLieAll = 0; static FAutoConsoleVariableRef CVLieAll(TEXT("pt.lie.all"), GPTLieAll, TEXT("test: force this action on every person (13 sleep, 40 dead pose)"));
static float GPTPregBelly = 0.6f; static FAutoConsoleVariableRef CVPregBelly(TEXT("pt.preg.belly"), GPTPregBelly, TEXT("demo: extra belly girth at full term"));
static float GPTStumpLen = 0.42f; static FAutoConsoleVariableRef CVStumpLen(TEXT("pt.stump.len"), GPTStumpLen, TEXT("demo: forearm stump length factor"));
static float GPTChestPhys = 1.0f; static FAutoConsoleVariableRef CVChestPhys(TEXT("pt.chest.phys"), GPTChestPhys, TEXT("Dec 19: subtle natural clothed chest spring-damper motion on adult women only (0 off, 1 normal)"));
void FPTPersonAnimProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
	if (UPTPersonAnim* AM = Cast<UPTPersonAnim>(InAnimInstance)) { AM->MirActT = ActT; AM->MirActW = ActW; AM->KeepAlive.Reset(); for (UAnimSequence* K : { AM->Seq.Get(), AM->OneShot.Get(), LastSeq, FadeSeq, OneShot, Seq }) if (K) AM->KeepAlive.AddUnique(K); }
	if (const UPTPersonAnim* A = Cast<UPTPersonAnim>(InAnimInstance))
	{
		Seq = A->Seq.Get(); Rate = A->Rate; StrideS = A->StrideS;const int32 WantAct = GPTLieAll ? GPTLieAll : A->Action; if (WantAct != Act) { if (ActW > 0.05f) { PrevAct = Act; PrevW = ActW; } Act = WantAct; ActW = 0.f; } ActRate = A->ActRate; Var = A->Var; bNoLoop = A->bNoLoop; bDieProc = A->bDieProc; IKMode = A->IKMode; IKGrip = A->IKGrip; if (A->OneSerial != OneSerial) { OneSerial = A->OneSerial; OneShot = A->OneShot.Get(); OneT = 0.f; } HeadS = A->HeadS; SpineS = A->SpineS; ArmS = A->ArmS; LegS = A->LegS; Girth = A->Girth; ShoulderW = A->ShoulderW; FootS = A->FootS; HandS = A->HandS; HipW = A->HipW; BellyS = A->BellyS; LimbSlim = A->LimbSlim; NeckS = A->NeckS; TorsoW = A->TorsoW; NeckW = A->NeckW; Preg = A->Preg; Stump = A->Stump; Soft = A->Soft; bChestPhys = A->bChestPhys; MoveSpeed = A->MoveSpeed; CarryKind = A->CarryKind;
		if (A->StartSerial != StartSerial) { StartSerial = A->StartSerial; LastSeq = Seq; Time = A->StartAt; } // start offset for this clip (LastSeq = Seq so Update does not reset it to 0)
	}
}

void FPTPersonAnimProxy::Update(float DeltaSeconds)
{
	FAnimInstanceProxy::Update(DeltaSeconds);
	if (Seq != LastSeq)
	{
		// crossfade from the clip that was playing; between two locomotion cycles keep the foot phase (walk <-> run lands on the same step)
		const bool bHadPrev = LastSeq != nullptr && Seq != nullptr && !bNoLoop;
		float NewTime = 0.f;
		if (bHadPrev)
		{
			const float PL = FMath::Max(0.01f, LastSeq->GetPlayLength()), NL = FMath::Max(0.01f, Seq->GetPlayLength());
			const FString PN = LastSeq->GetName(), NN = Seq->GetName();
			auto IsLoco = [](const FString& N) { return N.Contains(TEXT("Walk")) || N.Contains(TEXT("Run")) || N.Contains(TEXT("Jog")); };
			if (IsLoco(PN) && IsLoco(NN)) NewTime = FMath::Frac(Time / PL) * NL;
			FadeSeq = LastSeq; FadeTime = Time; FadeRate = Rate; FadeW = 1.f;
			FadeDur = (IsLoco(PN) && IsLoco(NN)) ? 0.34f : 0.30f;
		}
		else { FadeSeq = nullptr; FadeW = 0.f; }
		LastSeq = Seq; Time = NewTime;
	}
	StrideCur = FMath::FInterpTo(StrideCur, StrideS, DeltaSeconds, 6.f);
	if (FadeSeq)
	{
		FadeW -= DeltaSeconds / FadeDur;
		if (FadeW <= 0.f) { FadeSeq = nullptr; FadeW = 0.f; }
		else { const float FL = FMath::Max(0.01f, FadeSeq->GetPlayLength()); FadeTime = FMath::Fmod(FadeTime + DeltaSeconds * FadeRate, FL); if (FadeTime < 0.f) FadeTime += FL; }
	}
	if (!bNoLoop) DeadT = 0.f;
	if (OneShot) { OneT += DeltaSeconds; if (OneT > OneShot->GetPlayLength()) OneShot = nullptr; }
	ActT += DeltaSeconds * ActRate; if (GPTAnimDbg >= 0 && (int32)Var == GPTAnimDbg) { static double LastDbg = 0.0; const double Nw = FPlatformTime::Seconds(); if (Nw - LastDbg > 0.5) { LastDbg = Nw; UE_LOG(LogTemp, Log, TEXT("[PTAnimDbg] var %u act %d w %.2f actT %.2f rate %.2f dt %.3f seq %s t %.2f"), Var, Act, ActW, ActT, ActRate, DeltaSeconds, Seq ? *Seq->GetName() : TEXT("-"), Time); } } ActW = FMath::Min(1.f, ActW + DeltaSeconds / 0.42f); PrevW = FMath::Max(0.f, PrevW - DeltaSeconds / 0.42f);
	if (Seq)
	{
		const float Len = FMath::Max(0.01f, Seq->GetPlayLength());
		if (bNoLoop && bDieProc) DeadT += DeltaSeconds; // the base pose holds where it was; the collapse is procedural
		else if (bNoLoop) { Time = FMath::Min(Time + DeltaSeconds * Rate, Len - 0.02f); if (Time >= Len - 0.05f) DeadT += DeltaSeconds; }
		else if (Act == 13 && ActW >= 1.f) {} // asleep: lie still (the idle sway under the lying pose read as twitching)
		else { Time = FMath::Fmod(Time + DeltaSeconds * Rate, Len); if (Time < 0.f) Time += Len; }
	}
	// Dec 19: natural clothed chest spring-damper (strictly adult women only: bChestPhys && Soft <= 0)
	if (bChestPhys && Soft <= 0.f && GPTChestPhys > 0.f)
	{
		const float Dt = FMath::Clamp(DeltaSeconds, 0.001f, 0.05f);
		const float SpdNorm = FMath::Clamp(MoveSpeed / 260.f, 0.f, 1.5f);
		const float Acc = FMath::Clamp((MoveSpeed - PrevMoveSpeed) / Dt, -400.f, 400.f);
		PrevMoveSpeed = MoveSpeed;
		float DriveZ = 0.f, DriveX = 0.f;
		if (SpdNorm > 0.08f)
		{
			const float Freq = FMath::Lerp(1.8f, 3.0f, FMath::Clamp(SpdNorm, 0.f, 1.f));
			DriveZ += -85.f * SpdNorm * FMath::Sin(Time * Freq * 2.f * PI);
			DriveX += 32.f * SpdNorm * FMath::Sin(Time * Freq * PI);
		}
		if (Act == 16 || Act == 38 || Act == 36) // Dance, StampDance, Clap
		{
			const float Ph = (Var % 97u) * 0.173f;
			DriveZ += -120.f * ActW * FMath::Sin((ActT + Ph) * 2.0f * 2.f * PI);
			DriveX += 55.f * ActW * FMath::Sin((ActT + Ph) * 1.0f * 2.f * PI);
		}
		DriveZ += -0.06f * Acc;
		const float Omega = 16.5f, Zeta = 0.44f;
		ChestVZ += (DriveZ - Omega * Omega * ChestZ - 2.f * Zeta * Omega * ChestVZ) * Dt;
		ChestZ = FMath::Clamp(ChestZ + ChestVZ * Dt, -0.62f, 0.62f);
		ChestVX += (DriveX - (Omega * 0.85f) * (Omega * 0.85f) * ChestX - 2.f * (Zeta + 0.06f) * (Omega * 0.85f) * ChestVX) * Dt;
		ChestX = FMath::Clamp(ChestX + ChestVX * Dt, -0.30f, 0.30f);
	}
	else { ChestZ = ChestVZ = ChestX = ChestVX = 0.f; PrevMoveSpeed = MoveSpeed; }
}

static FQuat PTCSRot(const FBoneContainer& BC, const FCompactPose& P, FCompactPoseBoneIndex B);
static FCompactPoseBoneIndex PTBone(const FBoneContainer& BC, const FPoseContext& Output, const TCHAR* Name)
{
	// mesh bone -> compact (LOD-required) bone; bones not required at this LOD are skipped
	const int32 MI = BC.GetReferenceSkeleton().FindBoneIndex(FName(Name));
	if (MI == INDEX_NONE) return FCompactPoseBoneIndex(INDEX_NONE);
	const FCompactPoseBoneIndex CI = BC.MakeCompactPoseIndex(FMeshPoseBoneIndex(MI));
	if (CI.GetInt() < 0 || CI.GetInt() >= Output.Pose.GetNumBones()) return FCompactPoseBoneIndex(INDEX_NONE);
	return CI;
}

static float GPTStrideKnee = 0.25f; static FAutoConsoleVariableRef CVStrideKnee(TEXT("pt.stride.knee"), GPTStrideKnee, TEXT("short steps: how much knee bend is kept (0 = follows the stride, 1 = full bend, -1 = old)"));
static float GPTStrideUpright = 0.7f; static FAutoConsoleVariableRef CVStrideUp(TEXT("pt.stride.upright"), GPTStrideUpright, TEXT("short steps: straighten the power-walk lean (0 off, 1 full)"));
static int32 GPTLieDbg = 0; static FAutoConsoleVariableRef CVLieDbg(TEXT("pt.lie.dbg"), GPTLieDbg, TEXT("debug lying poses: pelvis axis 1 X 2 Y 3 Z (0 off)"));
static float GPTLieDeg = 90.f; static FAutoConsoleVariableRef CVLieDeg(TEXT("pt.lie.deg"), GPTLieDeg, TEXT("debug lying poses: pelvis angle"));
static float GPTSitHip = 134.f, GPTSitKnee = 152.f, GPTSitFoot = 18.f, GPTSitButt = 14.f; static FAutoConsoleVariableRef CVSitHip(TEXT("pt.sit.hip"), GPTSitHip, TEXT("17 Dec: sitting hip flex")), CVSitKnee(TEXT("pt.sit.knee"), GPTSitKnee, TEXT("17 Dec: sitting knee bend")), CVSitFoot(TEXT("pt.sit.foot"), GPTSitFoot, TEXT("17 Dec: sitting foot")), CVSitButt(TEXT("pt.sit.butt"), GPTSitButt, TEXT("17 Dec: pelvis joint height above the ground when sitting"));
static int32 GPTGroundPose = 1, GPTGroundLog = 0; static float GPTGroundClear = 1.f; static FAutoConsoleVariableRef CVGroundPose(TEXT("pt.pose.ground"), GPTGroundPose, TEXT("17 Dec: 1 = sitting/kneeling/lying poses are set down on the ground by measuring the lowest joint")), CVGroundLog(TEXT("pt.pose.ground.log"), GPTGroundLog, TEXT("17 Dec: log how far floor poses were off the ground")), CVGroundClear(TEXT("pt.pose.ground.clear"), GPTGroundClear, TEXT("17 Dec: scale of the joint-to-skin clearances"));
static float GPTLieDrop = 80.f; static FAutoConsoleVariableRef CVLieDrop(TEXT("pt.lie.drop"), GPTLieDrop, TEXT("debug lying poses: drop"));
static int32 GPTLieLimbs = 0; static FAutoConsoleVariableRef CVLieLimbs(TEXT("pt.lie.limbs"), GPTLieLimbs, TEXT("debug lying poses: keep the limb bends"));
static int32 GPTSeamSkip = 0; static FAutoConsoleVariableRef CVSeamSkip(TEXT("pt.seam.skip"), GPTSeamSkip, TEXT("S31 seam test: skip body mods 1 belly/torso/neck width, 2 neck length, 4 limb slim, 8 girth/shoulder, 16 spine/head scale, 32 legs"));

// The seat supports the body. Solve each leg to its own heel contact instead
// of correcting pelvis height from whichever ankle happens to be lowest.
static void PTSeatLegs(FPoseContext& Output, float Weight, uint32 Variant)
{
 if (Weight <= 0.f) return;
 auto& Pose = Output.Pose;
 const FBoneContainer& Bones = Pose.GetBoneContainer();
 auto Bone = [&](const TCHAR* Name){ return PTBone(Bones, Output, Name); };
 const auto Pel = Bone(TEXT("pelvis"));
 if (Pel.GetInt() == INDEX_NONE) return;
 auto CS = [&](FCompactPoseBoneIndex I, bool Ref = false)
 {
  FTransform T = FTransform::Identity;
  for (; I.GetInt() != INDEX_NONE; I = Bones.GetParentBoneIndex(I))
   T = T * (Ref ? Bones.GetRefPoseTransform(I) : Pose[I]);
  return T;
 };
 const auto PelParent = Bones.GetParentBoneIndex(Pel);
 const double Height = GPTSitButt * GPTGroundClear;
 Pose[Pel].AddToTranslation(CS(PelParent).InverseTransformVector(FVector(0,0,(Height-CS(Pel).GetTranslation().Z)*Weight)));
 for (int Side : {1,-1})
 {
  const auto H=Bone(Side>0?TEXT("thigh_l"):TEXT("thigh_r"));
  const auto K=Bone(Side>0?TEXT("calf_l"):TEXT("calf_r"));
  const auto F=Bone(Side>0?TEXT("foot_l"):TEXT("foot_r"));
  if (H.GetInt()<0 || K.GetInt()<0 || F.GetInt()<0) continue;
  const FVector Hip=CS(H).GetLocation(), Knee=CS(K).GetLocation(), Foot=CS(F).GetLocation();
  const double A=(Knee-Hip).Size(), B=(Foot-Knee).Size();
  if (A<1. || B<1.) continue;
  const double S=FMath::Sign(Hip.X-CS(Pel).GetLocation().X);
  const FVector Dir=FVector(S*.29,1.,0.).GetSafeNormal();
  const double Reach=(A+B)*(((Variant&1)==(Side>0))?.74:.82);
  FVector To=Dir*Reach;
  To.Z=FMath::Clamp(7.5*GPTGroundClear-Hip.Z,-.45*(A+B),.45*(A+B));
  const double Dist=To.Size();
  const double Along=(A*A-B*B+Dist*Dist)/(2.*Dist);
  const FVector Lift=FVector::VectorPlaneProject(FVector::UpVector,To/Dist).GetSafeNormal();
  const FVector Upper=To*(Along/Dist)+Lift*FMath::Sqrt(FMath::Max(0.,A*A-Along*Along));
  const FQuat Yaw=FQuat::FindBetweenNormals(FVector::RightVector,Dir);
  auto Aim = [&](FCompactPoseBoneIndex I,FCompactPoseBoneIndex End,FVector Direction)
  {
   const FTransform Rest=CS(I,true);
   const FVector Axis=Yaw.RotateVector(CS(End,true).GetLocation()-Rest.GetLocation());
   FQuat Q=FQuat::FindBetweenVectors(Axis,Direction)*Yaw*Rest.GetRotation();
   const FQuat Local=CS(Bones.GetParentBoneIndex(I)).GetRotation().Inverse()*Q;
   Pose[I].SetRotation(FQuat::Slerp(Pose[I].GetRotation(),Local,Weight).GetNormalized());
  };
  Aim(H,K,Upper);
  Aim(K,F,To-Upper);
  const FQuat ToeLift(FVector::ForwardVector,FMath::DegreesToRadians(17.));
  const FQuat FootQ=CS(Bones.GetParentBoneIndex(F)).GetRotation().Inverse()*Yaw*ToeLift*CS(F,true).GetRotation();
  Pose[F].SetRotation(FQuat::Slerp(Pose[F].GetRotation(),FootQ,Weight).GetNormalized());
 }
}

bool FPTPersonAnimProxy::Evaluate(FPoseContext& Output)
{
	if (Seq)
	{
		FAnimationPoseData PD(Output);
		Seq->GetAnimationPose(PD, FAnimExtractContext((double)Time, false));
		if (FadeSeq && FadeW > 0.f)
		{ // smooth (ease-out) blend from the previous clip's pose
			FCompactPose Tmp; Tmp.SetBoneContainer(&Output.Pose.GetBoneContainer()); Tmp.ResetToRefPose();
			FBlendedCurve Cv; Cv.InitFrom(Output.Pose.GetBoneContainer()); UE::Anim::FStackAttributeContainer At;
			FAnimationPoseData PD2(Tmp, Cv, At); FadeSeq->GetAnimationPose(PD2, FAnimExtractContext((double)FadeTime, false));
			const float Wt = FMath::SmoothStep(0.f, 1.f, FadeW);
			for (FCompactPoseBoneIndex B : Output.Pose.ForEachBoneIndex()) { Output.Pose[B].BlendWith(Tmp[B], Wt); Output.Pose[B].NormalizeRotation(); }
		}
		if (StrideCur < 0.99f && !bNoLoop)
		{ // shorter steps: pull the hip swing toward the standing pose; the knee keeps more of its bend so the swing foot still clears the ground
			const FBoneContainer& SBC = Output.Pose.GetBoneContainer();
			auto Shorten = [&](const TCHAR* Name, float K)
			{
				const FCompactPoseBoneIndex CI = PTBone(SBC, Output, Name); if (CI.GetInt() == INDEX_NONE) return;
				const FQuat RefQ = SBC.GetRefPoseTransform(CI).GetRotation();
				FTransform& T = Output.Pose[CI]; T.SetRotation(FQuat::Slerp(RefQ, T.GetRotation(), K).GetNormalized());
			};
			const float S = StrideCur, SK = GPTStrideKnee >= 0.f ? FMath::Lerp(S, 1.f, GPTStrideKnee) : 0.5f * (1.f + S);
			Shorten(TEXT("thigh_l"), S); Shorten(TEXT("thigh_r"), S);
			Shorten(TEXT("calf_l"), SK); Shorten(TEXT("calf_r"), SK);
			Shorten(TEXT("foot_l"), SK); Shorten(TEXT("foot_r"), SK);
			const float SA = FMath::Lerp(S, 1.f, 0.35f); Shorten(TEXT("upperarm_l"), SA); Shorten(TEXT("upperarm_r"), SA);
			if (GPTStrideUpright > 0.f) { const float U = FMath::Lerp(1.f, S, GPTStrideUpright); for (const TCHAR* Bn : { TEXT("spine_01"), TEXT("spine_02"), TEXT("spine_03"), TEXT("spine_04"), TEXT("spine_05"), TEXT("neck_01"), TEXT("head") }) Shorten(Bn, U); } // 16 Dec: the clip is a brisk power walk leaning into the stride; an easy camp stroll stands taller (the "walking uphill" look)
		}
	}
	else Output.ResetToRefPose();
	if (OneShot)
	{ // hit react: the clip blended in and out (0.12 s / 0.3 s) over the base pose
		FCompactPose Tmp; Tmp.SetBoneContainer(&Output.Pose.GetBoneContainer()); if (OneShot->IsValidAdditive()) Tmp.ResetToAdditiveIdentity(); else Tmp.ResetToRefPose();
		FBlendedCurve Cv; Cv.InitFrom(Output.Pose.GetBoneContainer()); UE::Anim::FStackAttributeContainer At;
		FAnimationPoseData PD2(Tmp, Cv, At); OneShot->GetAnimationPose(PD2, FAnimExtractContext((double)OneT, false));
		const float Len = OneShot->GetPlayLength(); const float Wt = FMath::Clamp(FMath::Min(OneT / 0.12f, (Len - OneT) / 0.3f), 0.f, 1.f) * 0.85f;
		if (OneShot->IsValidAdditive()) { for (FCompactPoseBoneIndex B : Output.Pose.ForEachBoneIndex()) { FTransform T = Tmp[B]; FTransform::BlendFromIdentityAndAccumulate(Output.Pose[B], T, ScalarRegister(Wt)); } }
		else for (FCompactPoseBoneIndex B : Output.Pose.ForEachBoneIndex()) { if (B.GetInt() == 0) continue; Output.Pose[B].BlendWith(Tmp[B], Wt); } // root stays put
	}
	if (bNoLoop && bDieProc)
	{ // 16 Dec: dying - knees give (0-0.45 s), down onto the knees, then the body topples under gravity and lies limp
		const float W1 = FMath::SmoothStep(0.f, 0.45f, DeadT), F = FMath::Clamp((DeadT - 0.4f) / 0.6f, 0.f, 1.f), W2 = F * F * (3.f - 2.f * F) * 0.35f + F * F * 0.65f;
		if (W1 * (1.f - W2) > 0.f) ApplyAction(Output, 41, W1 * (1.f - W2), DeadT);
		if (W2 > 0.f) ApplyAction(Output, 40, W2, DeadT);
	}
	else if (bNoLoop && DeadT > 0.f)
	{ // the fall is over: settle into a body lying on its side, at the actor's spot (root motion removed)
		FPoseContext Lie(this); Lie.ResetToRefPose(); ApplyAction(Lie, 13, 1.f, 0.f);
		const float Wt = FMath::SmoothStep(0.f, 0.7f, DeadT);
		for (FCompactPoseBoneIndex B : Output.Pose.ForEachBoneIndex()) Output.Pose[B].BlendWith(Lie.Pose[B], Wt);
	}
	if (!bNoLoop)
	{
		// 16 Dec: plant the feet - measure the lowest foot before and after the action pose and move the pelvis by the difference,
		// so crouching, kneeling and squatting people rest on the ground (the hand-set drops left many of them hovering)
		const FBoneContainer& FBC = Output.Pose.GetBoneContainer();
		const FCompactPoseBoneIndex FL = PTBone(FBC, Output, TEXT("foot_l")), FR2 = PTBone(FBC, Output, TEXT("foot_r")), FPel = PTBone(FBC, Output, TEXT("pelvis"));
		auto CSZ = [&](FCompactPoseBoneIndex B) { FTransform T = Output.Pose[B]; for (FCompactPoseBoneIndex P = FBC.GetParentBoneIndex(B); P.GetInt() != INDEX_NONE; P = FBC.GetParentBoneIndex(P)) T = T * Output.Pose[P]; return T.GetTranslation().Z; };
		const bool bPlant = GPTFootPlant && FL.GetInt() != INDEX_NONE && FR2.GetInt() != INDEX_NONE && FPel.GetInt() != INDEX_NONE;
		const float FootZ0 = bPlant ? FMath::Min(CSZ(FL), CSZ(FR2)) : 0.f;
		const float SmPrev = FMath::SmoothStep(0.f, 1.f, PrevW);
		const float SmAct  = FMath::SmoothStep(0.f, 1.f, ActW);
		if (PrevAct && SmPrev > 0.001f) ApplyAction(Output, PrevAct, SmPrev, ActT);
		if (Act && SmAct > 0.001f) ApplyAction(Output, Act, SmAct, ActT);
		// Dec 20 animation polish: organic locomotion weight-shift/spine counter-rotation + living idle breathing & head-look (hair untouched)
		{
			const FBoneContainer& LBC = Output.Pose.GetBoneContainer();
			const float Ph = (Var % 97u) * 0.173f;
			auto AddRotCS = [&](const TCHAR* Name, const FVector& Ax, float Deg)
			{
				if (FMath::Abs(Deg) < 0.05f) return;
				const FCompactPoseBoneIndex CI = PTBone(LBC, Output, Name); if (CI.GetInt() == INDEX_NONE) return;
				const FQuat Pq = PTCSRot(LBC, Output.Pose, LBC.GetParentBoneIndex(CI));
				const FQuat dQ(Ax, FMath::DegreesToRadians(Deg));
				Output.Pose[CI].SetRotation((Pq.Inverse() * dQ * Pq * Output.Pose[CI].GetRotation()).GetNormalized());
			};
			const bool bFloorAct = (Act == 10 || Act == 12 || Act == 13 || Act == 17 || Act >= 40);
			if (!bFloorAct && MoveSpeed > 22.f)
			{
				const float Spd01 = FMath::Clamp((MoveSpeed - 22.f) / 180.f, 0.f, 1.25f);
				const float GaitPh = Time * FMath::Max(0.6f, Rate) * 2.f * PI;
				const float StepS = FMath::Sin(GaitPh), BobS = FMath::Cos(GaitPh * 2.f);
				// Subtle pelvis bob & hip weight shift + counter-rotated shoulders so walk/run feels grounded, not stiff
				if (FPel.GetInt() != INDEX_NONE)
				{
					const FQuat Pq = PTCSRot(LBC, Output.Pose, LBC.GetParentBoneIndex(FPel));
					Output.Pose[FPel].AddToTranslation(Pq.Inverse().RotateVector(FVector(StepS * 1.1f * Spd01, 0.f, BobS * 1.6f * Spd01)));
				}
				AddRotCS(TEXT("pelvis"), FVector(0, 1, 0), StepS * 2.2f * Spd01);
				AddRotCS(TEXT("pelvis"), FVector(0, 0, 1), StepS * 3.0f * Spd01);
				AddRotCS(TEXT("spine_02"), FVector(0, 0, 1), -StepS * 3.4f * Spd01);
				AddRotCS(TEXT("spine_03"), FVector(0, 0, 1), -StepS * 2.6f * Spd01);
				AddRotCS(TEXT("head"), FVector(0, 0, 1), StepS * 1.8f * Spd01);
				// Milestone W: speed-responsive forward lean + weighted carry bracing + grounded arm swing
				const float FwdLean = FMath::Clamp((MoveSpeed - 120.f) / 220.f, 0.f, 1.f) * 6.5f;
				if (FwdLean > 0.2f) { AddRotCS(TEXT("spine_01"), FVector(1, 0, 0), FwdLean); AddRotCS(TEXT("head"), FVector(1, 0, 0), -FwdLean * 0.75f); }
				if (CarryKind > 0) { AddRotCS(TEXT("spine_02"), FVector(1, 0, 0), 4.5f); AddRotCS(TEXT("clavicle_r"), FVector(0, 1, 0), -4.f); }
				if (Act == 0) { AddRotCS(TEXT("lowerarm_l"), FVector(1, 0, 0), 8.f * Spd01); AddRotCS(TEXT("lowerarm_r"), FVector(1, 0, 0), 8.f * Spd01); }
			}
			else if (!bFloorAct && MoveSpeed <= 22.f && Act == 0)
			{
				// Living idle: gentle breathing, slow weight shift, natural head-look micro-drift
				const float Br = FMath::Sin((ActT + Ph) * 0.22f * 2.f * PI);
				const float Sw = FMath::Sin((ActT + Ph * 1.7f) * 0.10f * 2.f * PI);
				const float Lk = FMath::Sin((ActT + Ph * 2.3f) * 0.085f * 2.f * PI) * 0.7f + FMath::Sin((ActT + Ph * 0.9f) * 0.19f * 2.f * PI) * 0.3f;
				AddRotCS(TEXT("pelvis"), FVector(0, 1, 0), Sw * 1.4f);
				AddRotCS(TEXT("spine_02"), FVector(1, 0, 0), -Br * 1.3f);
				AddRotCS(TEXT("spine_03"), FVector(1, 0, 0), -Br * 1.1f);
				AddRotCS(TEXT("clavicle_l"), FVector(0, 0, 1), Br * 0.9f);
				AddRotCS(TEXT("clavicle_r"), FVector(0, 0, 1), -Br * 0.9f);
				AddRotCS(TEXT("neck_01"), FVector(0, 0, 1), Lk * 4.5f);
				AddRotCS(TEXT("head"), FVector(0, 0, 1), Lk * 7.5f);
				AddRotCS(TEXT("head"), FVector(1, 0, 0), Br * 1.5f);
			}
		}
		if (IKMode && ActW > 0.5f) HandIK(Output);
		auto NoPlant = [](int32 A2) { return A2 == 13 || A2 == 26 || A2 == 30 || A2 == 31 || A2 >= 40; };
		if (bPlant && ((Act && !NoPlant(Act)) || (PrevAct && PrevW > 0.f && !NoPlant(PrevAct))) && !(Act && NoPlant(Act)))
		{
			const float Dz = FMath::Min(CSZ(FL), CSZ(FR2)) - FootZ0;
			if (FMath::Abs(Dz) > 0.5f) { const FCompactPoseBoneIndex Par = FBC.GetParentBoneIndex(FPel); FQuat Pq = FQuat::Identity; for (FCompactPoseBoneIndex P = Par; P.GetInt() != INDEX_NONE; P = FBC.GetParentBoneIndex(P)) Pq = Output.Pose[P].GetRotation() * Pq; Output.Pose[FPel].AddToTranslation(Pq.Inverse().RotateVector(FVector(0.f, 0.f, -Dz))); }
		}
		if (GPTAnimDbg >= 0 && (int32)Var == GPTAnimDbg) { static double LastE = 0.0; const double Nw = FPlatformTime::Seconds(); if (Nw - LastE > 0.5) { LastE = Nw; const FCompactPoseBoneIndex UA = PTBone(Output.Pose.GetBoneContainer(), Output, TEXT("upperarm_r")); const FCompactPoseBoneIndex LA = PTBone(Output.Pose.GetBoneContainer(), Output, TEXT("lowerarm_r")); UE_LOG(LogTemp, Log, TEXT("[PTAnimDbg] eval act %d actT %.2f ik %d ua %s la %s"), Act, ActT, IKMode, UA.GetInt() >= 0 ? *Output.Pose[UA].GetRotation().Rotator().ToString() : TEXT("-"), LA.GetInt() >= 0 ? *Output.Pose[LA].GetRotation().Rotator().ToString() : TEXT("-")); } }
	}
	auto IsSeat = [](int32 Id){return Id==10 || Id==12 || Id==17;};
	auto SeatW = bNoLoop ? 0.f : FMath::SmoothStep(.5f,1.f,(IsSeat(Act)?ActW:0.f)+(IsSeat(PrevAct)?PrevW:0.f));
	if (SeatW<=0.f && FMath::IsNearlyEqual(HeadS, 1.f) && FMath::IsNearlyEqual(SpineS, 1.f) && FMath::IsNearlyEqual(ArmS, 1.f) && FMath::IsNearlyEqual(LegS, 1.f) && FMath::IsNearlyEqual(Girth, 1.f) && FMath::IsNearlyEqual(ShoulderW, 1.f) && FMath::IsNearlyEqual(FootS, 1.f) && FMath::IsNearlyEqual(HandS, 1.f) && FMath::IsNearlyEqual(HipW, 1.f) && FMath::IsNearlyEqual(BellyS, 1.f) && FMath::IsNearlyEqual(LimbSlim, 1.f) && FMath::IsNearlyEqual(NeckS, 1.f) && FMath::IsNearlyEqual(TorsoW, 1.f) && FMath::IsNearlyEqual(NeckW, 1.f) && Preg <= 0.f && Soft <= 0.f && Stump == 0 && !(bChestPhys && GPTChestPhys > 0.f)) return true;
	const FBoneContainer& BC = Output.Pose.GetBoneContainer();
	auto Mod = [&](const TCHAR* Name, float S, bool bTrans)
	{
		const FCompactPoseBoneIndex CI = PTBone(BC, Output, Name);
		if (CI.GetInt() == INDEX_NONE) return;
		FTransform& T = Output.Pose[CI];
		if (bTrans) T.SetTranslation(T.GetTranslation() * S); else T.SetScale3D(T.GetScale3D() * S);
	};
	// legs shorter: shrink thighs (calf/foot inherit) and lower the pelvis by the same factor so the feet stay on the ground
	if (!(GPTSeamSkip & 32)) { Mod(TEXT("pelvis"), LegS, true);
	Mod(TEXT("thigh_l"), LegS, false); Mod(TEXT("thigh_r"), LegS, false); }
	// torso: spine_01 scales everything above it; arms and head are corrected relative to that
	if (!(GPTSeamSkip & 16)) {	Mod(TEXT("spine_01"), SpineS, false);
	const float AR = ArmS / FMath::Max(0.05f, SpineS), HR = HeadS / FMath::Max(0.05f, SpineS);
	Mod(TEXT("upperarm_l"), AR, false); Mod(TEXT("upperarm_r"), AR, false);
	Mod(TEXT("head"), HR, false); }
	if (!FMath::IsNearlyEqual(FootS, 1.f)) { Mod(TEXT("foot_l"), FootS, false); Mod(TEXT("foot_r"), FootS, false); }
	// S28 child body (age-driven, see APTPerson::SetKidShape): pass is on the body skeleton, face/groom/clothes follow it
	{
		auto Across = [&](const TCHAR* Name, float G)
		{
			const FCompactPoseBoneIndex CI = PTBone(BC, Output, Name); if (CI.GetInt() == INDEX_NONE) return;
			FTransform& T = Output.Pose[CI]; const FVector S = T.GetScale3D(); T.SetScale3D(FVector(S.X, S.Y * G, S.Z * G));
		};
		if (!FMath::IsNearlyEqual(HandS, 1.f)) { Mod(TEXT("hand_l"), HandS, false); Mod(TEXT("hand_r"), HandS, false); }
		if (!FMath::IsNearlyEqual(HipW, 1.f)) { Mod(TEXT("thigh_l"), HipW, true); Mod(TEXT("thigh_r"), HipW, true); } // hip joints closer together: narrow pelvis
		if (!(GPTSeamSkip & 2) && !FMath::IsNearlyEqual(NeckS, 1.f)) { Mod(TEXT("neck_01"), NeckS, true); Mod(TEXT("neck_02"), NeckS, true); Mod(TEXT("head"), NeckS, true); }
		if (!(GPTSeamSkip & 4) && !FMath::IsNearlyEqual(LimbSlim, 1.f)) // slim limbs, no muscle bulk; calf/forearm carry the thinning, hands/feet restored
		{
			for (const TCHAR* B : { TEXT("thigh_l"), TEXT("thigh_r"), TEXT("upperarm_l"), TEXT("upperarm_r") }) Across(B, LimbSlim);
			for (const TCHAR* B : { TEXT("hand_l"), TEXT("hand_r"), TEXT("foot_l"), TEXT("foot_r") }) Across(B, 1.f / LimbSlim);
		}
		if (!(GPTSeamSkip & 1)) if (!FMath::IsNearlyEqual(BellyS, 1.f) || !FMath::IsNearlyEqual(TorsoW, 1.f) || !FMath::IsNearlyEqual(NeckW, 1.f)) // S29: belly on spine_01 only; whole torso a bit wider (TorsoW); thicker neck (NeckW); head keeps its own width
		{ Across(TEXT("spine_01"), BellyS * TorsoW); Across(TEXT("spine_02"), 1.f / BellyS); Across(TEXT("neck_01"), NeckW / TorsoW); Across(TEXT("head"), 1.f / NeckW); }
		if (Preg > 0.f) { const float PG = 1.f + GPTPregBelly * Preg, PG2 = 1.f + GPTPregBelly * 0.85f * Preg; Across(TEXT("spine_01"), PG); Across(TEXT("spine_02"), PG2 / PG); Across(TEXT("spine_03"), 1.f / PG2); } // demo: pregnancy belly grows with the term (garments follow the skin)
		if (Soft > 0.f && GPTKidSoft > 0.f) // child body: no adult muscle - pull the muscle helper joints (pecs, lats, deltoids, biceps/triceps, quads) toward their bones
		{
			const float K = FMath::Clamp(Soft * GPTKidSoft, 0.f, 1.f);
			auto Sh = [&](const TCHAR* N, float Amt) { const FCompactPoseBoneIndex CI = PTBone(BC, Output, N); if (CI.GetInt() == INDEX_NONE) return; FTransform& T = Output.Pose[CI]; T.SetScale3D(T.GetScale3D() * (1.f - Amt * K)); };
			for (const TCHAR* N : { TEXT("clavicle_pec_l"), TEXT("clavicle_pec_r"), TEXT("spine_04_latissimus_l"), TEXT("spine_04_latissimus_r") }) Sh(N, 0.35f);
			for (const TCHAR* N : { TEXT("upperarm_out_l"), TEXT("upperarm_out_r"), TEXT("upperarm_fwd_l"), TEXT("upperarm_fwd_r"), TEXT("upperarm_bck_l"), TEXT("upperarm_bck_r"), TEXT("clavicle_out_l"), TEXT("clavicle_out_r"), TEXT("clavicle_scap_l"), TEXT("clavicle_scap_r") }) Sh(N, 0.25f);
			for (const TCHAR* N : { TEXT("upperarm_bicep_l"), TEXT("upperarm_bicep_r"), TEXT("upperarm_tricep_l"), TEXT("upperarm_tricep_r"), TEXT("thigh_fwd_l"), TEXT("thigh_fwd_r"), TEXT("thigh_fwd_lwr_l"), TEXT("thigh_fwd_lwr_r") }) Sh(N, 0.3f);
		}
		if (Stump > 0) { Mod(TEXT("lowerarm_l"), GPTStumpLen, false); Mod(TEXT("hand_l"), 0.02f, false); } // demo: lost left forearm - a short healed stump
		if (bChestPhys && Soft <= 0.f && GPTChestPhys > 0.f && (FMath::Abs(ChestZ) > 0.005f || FMath::Abs(ChestX) > 0.005f))
		{
			const float CG = FMath::Clamp(GPTChestPhys, 0.f, 2.f);
			auto ApplyPec = [&](const TCHAR* Name, float Side)
			{
				const FCompactPoseBoneIndex CI = PTBone(BC, Output, Name); if (CI.GetInt() == INDEX_NONE) return;
				const FCompactPoseBoneIndex Par = BC.GetParentBoneIndex(CI);
				FQuat Pq = FQuat::Identity; for (FCompactPoseBoneIndex P = Par; P.GetInt() != INDEX_NONE; P = BC.GetParentBoneIndex(P)) Pq = Output.Pose[P].GetRotation() * Pq;
				const float DZ = ChestZ * CG * (1.f + 0.12f * Side * FMath::Sign(ChestX));
				const float DX = ChestX * CG;
				Output.Pose[CI].AddToTranslation(Pq.Inverse().RotateVector(FVector(DX, 0.f, DZ)));
				const FQuat RotCS = FQuat(FVector(1.f, 0.f, 0.f), FMath::DegreesToRadians(FMath::Clamp(DZ * 4.5f, -3.2f, 3.2f)));
				Output.Pose[CI].SetRotation((Pq.Inverse() * RotCS * Pq * Output.Pose[CI].GetRotation()).GetNormalized());
			};
			ApplyPec(TEXT("clavicle_pec_l"), 1.f);
			ApplyPec(TEXT("clavicle_pec_r"), -1.f);
		}
	}
	// stocky build (Neanderthal): thicker limbs and neck across the bone (length kept), wider shoulders
	if (!(GPTSeamSkip & 8) && (!FMath::IsNearlyEqual(Girth, 1.f) || !FMath::IsNearlyEqual(ShoulderW, 1.f)))
	{
		auto Thick = [&](const TCHAR* Name, float G)
		{
			const FCompactPoseBoneIndex CI = PTBone(BC, Output, Name);
			if (CI.GetInt() == INDEX_NONE) return;
			FTransform& T = Output.Pose[CI]; const FVector S = T.GetScale3D(); T.SetScale3D(FVector(S.X, S.Y * G, S.Z * G));
		};
		Thick(TEXT("thigh_l"), Girth); Thick(TEXT("thigh_r"), Girth); Thick(TEXT("upperarm_l"), Girth); Thick(TEXT("upperarm_r"), Girth);
		Thick(TEXT("neck_01"), 1.f + (Girth - 1.f) * 1.4f); Thick(TEXT("spine_03"), 1.f + (Girth - 1.f) * 0.6f);
		Mod(TEXT("clavicle_l"), ShoulderW, true); Mod(TEXT("clavicle_r"), ShoulderW, true); // (S31 checked: the face skeleton carries the clavicles too, so this is not the seam)
	}
	PTSeatLegs(Output,SeatW,Var);
	return true;
}

// ---------------------------------------------------------------------------------------------
// S8 procedural action layer. Each action is a set of component-space rotations about the bone's
// own joint (mesh space: +Y forward, +Z up, +X the character's left), applied parent-first on top
// of the base idle/walk clip and faded in/out over 0.35 s, so actions blend into each other.
// ---------------------------------------------------------------------------------------------
namespace PTAct
{
	enum : int32 { None, Chop, Knap, Scrape, Gather, Dig, Carry, Build, TendFire, Cook, Eat, Drink, Sit, Sleep, Talk, Hug, Dance, Drum, Pray, Heal, Butcher, SpearThrow, SpearStab, Fight, Hurt, HoldBaby, KidPlay, ElderWalk, PetDog, Greet, Swim, Tread, Stalk, Count };
}
static FQuat PTCSRot(const FBoneContainer& BC, const FCompactPose& P, FCompactPoseBoneIndex B)
{
	FQuat Q = FQuat::Identity;
	while (B.GetInt() != INDEX_NONE) { Q = P[B].GetRotation() * Q; B = BC.GetParentBoneIndex(B); }
	return Q;
}
void FPTPersonAnimProxy::ApplyAction(FPoseContext& Output, int32 A, float W, float T)
{
	const FBoneContainer& BC = Output.Pose.GetBoneContainer();
	const float Ph = (Var % 97) * 0.173f; // per-person phase offset so a crowd does not move in lockstep
	auto S = [&](float Hz) { return FMath::Sin((T + Ph) * Hz * 2.f * PI); };
	auto Pos = [&](float Hz) { return 0.5f + 0.5f * S(Hz); };
	float Drop = 0.f, Lift = 0.f; FQuat PelvisRot = FQuat::Identity; int32 GMode = 0; // 17 Dec: ground contact 1 sit on the buttocks, 2 kneel/squat on knees and feet, 3 lying
	struct FR { const TCHAR* B; FVector Ax; float Deg; };
	TArray<FR, TInlineAllocator<24>> R;
	auto Rot = [&](const TCHAR* B, float X, float Y = 0.f, float Z = 0.f) { if (X != 0.f) R.Add({ B, FVector(1, 0, 0), X }); if (Y != 0.f) R.Add({ B, FVector(0, 1, 0), Y }); if (Z != 0.f) R.Add({ B, FVector(0, 0, 1), Z }); };
	// 19 Dec: anatomically hinged arms & legs: elbows hinge about the upperarm's yawed/abducted axis (fixes crossed-X arms and twisted elbows on all actions) + clavicle lift on overhead raises + knee hinge aligned with thigh splay
	auto ArmL = [&](float Fwd, float Elb, float Side = 0.f, float In = 0.f)
	{
		const float Cl = FMath::Min(20.f, FMath::Max(0.f, (Fwd - 55.f) * 0.22f) + FMath::Max(0.f, (Side - 35.f) * 0.18f));
		if (Cl > 0.5f) Rot(TEXT("clavicle_l"), 0.f, -Cl, 0.f);
		Rot(TEXT("upperarm_l"), Fwd, -Side, In);
		if (Elb != 0.f) { const FVector Ax = (FQuat(FVector(0, 0, 1), FMath::DegreesToRadians(In)) * FQuat(FVector(0, 1, 0), FMath::DegreesToRadians(-Side * 0.5f))).RotateVector(FVector(1, 0, 0)); R.Add({ TEXT("lowerarm_l"), Ax, Elb }); }
	};
	auto ArmR = [&](float Fwd, float Elb, float Side = 0.f, float In = 0.f)
	{
		const float Cl = FMath::Min(20.f, FMath::Max(0.f, (Fwd - 55.f) * 0.22f) + FMath::Max(0.f, (Side - 35.f) * 0.18f));
		if (Cl > 0.5f) Rot(TEXT("clavicle_r"), 0.f, Cl, 0.f);
		Rot(TEXT("upperarm_r"), Fwd, Side, -In);
		if (Elb != 0.f) { const FVector Ax = (FQuat(FVector(0, 0, 1), FMath::DegreesToRadians(-In)) * FQuat(FVector(0, 1, 0), FMath::DegreesToRadians(Side * 0.5f))).RotateVector(FVector(1, 0, 0)); R.Add({ TEXT("lowerarm_r"), Ax, Elb }); }
	};
	auto Bow = [&](float D, float Twist = 0.f) { Rot(TEXT("spine_01"), -D * 0.35f, 0.f, Twist * 0.4f); Rot(TEXT("spine_03"), -D * 0.4f, 0.f, Twist * 0.6f); Rot(TEXT("neck_01"), -D * 0.1f); };
	auto Head = [&](float Down, float Turn = 0.f) { Rot(TEXT("head"), -Down, 0.f, Turn); };
	auto LegsSplay = [&](float Hip, float Knee, float Foot, float Splay)
	{
		Rot(TEXT("thigh_l"), Hip, 0.f, Splay); Rot(TEXT("thigh_r"), Hip, 0.f, -Splay);
		const FVector AxL = FQuat(FVector(0, 0, 1), FMath::DegreesToRadians(Splay)).RotateVector(FVector(1, 0, 0));
		const FVector AxR = FQuat(FVector(0, 0, 1), FMath::DegreesToRadians(-Splay)).RotateVector(FVector(1, 0, 0));
		if (Knee != 0.f) { R.Add({ TEXT("calf_l"), AxL, -Knee }); R.Add({ TEXT("calf_r"), AxR, -Knee }); }
		if (Foot != 0.f) { R.Add({ TEXT("foot_l"), AxL, Foot }); R.Add({ TEXT("foot_r"), AxR, Foot }); }
	};
	auto Legs = [&](float Hip, float Knee, float Foot = 0.f) { LegsSplay(Hip, Knee, Foot, 0.f); };
	auto Kneel = [&]() { Drop = 52.f; GMode = 2; LegsSplay(74.f, 118.f, 32.f, 8.f); };
	auto Squat = [&]() { Drop = 46.f; GMode = 2; LegsSplay(88.f, 112.f, 22.f, 12.f); };
	auto SitG = [&]() { Drop = 72.f; GMode = 1; LegsSplay(GPTSitHip, GPTSitKnee, GPTSitFoot, -16.f); };
	switch (A)
	{
	case PTAct::Chop: { const float C = FMath::Fmod((T + Ph) * 0.78f, 1.f); const float Up = C < 0.58f ? FMath::SmoothStep(0.f, 0.58f, C) : 1.f - FMath::SmoothStep(0.58f, 0.70f, C); Drop = 8.f - 3.f * Up; LegsSplay(16.f - 4.f * Up, 22.f - 5.f * Up, 0.f, 7.f); Rot(TEXT("pelvis"), 0.f, 3.f * (Up - 0.5f), 10.f * Up - 5.f); Bow(32.f - 26.f * Up, 30.f * Up - 10.f); ArmR(42.f + 110.f * Up, 18.f + 64.f * Up, 24.f * Up, 20.f); ArmL(40.f + 100.f * Up, 16.f + 54.f * Up, 0.f, 28.f); Head(16.f - 12.f * Up, 8.f * Up - 4.f); break; }
	case PTAct::Knap: { Kneel(); Bow(32.f); Head(22.f); ArmL(48.f, 70.f, 0.f, 25.f); const float K = FMath::Max(0.f, S(2.6f)); ArmR(42.f + 22.f * K, 80.f - 35.f * K, 0.f, 30.f); break; }
	case PTAct::Scrape: { Kneel(); Bow(48.f + 6.f * S(0.9f)); Head(20.f); const float P = S(0.9f); ArmL(62.f + 22.f * P, 28.f - 18.f * P, 0.f, 15.f); ArmR(62.f + 22.f * P, 28.f - 18.f * P, 0.f, 15.f); break; }
	case PTAct::Gather: { const float Sw = S(0.55f); Drop = 16.f + 2.f * Sw; LegsSplay(24.f, 30.f, 0.f, 8.f); Rot(TEXT("pelvis"), 0.f, 3.f * Sw, 5.f * Sw); Bow(56.f + 8.f * Sw, 10.f * Sw); Head(16.f + 3.f * Sw, 10.f * Sw); ArmR(72.f + 20.f * Sw, 18.f + 10.f * Pos(0.55f), 4.f, 10.f); ArmL(70.f - 20.f * Sw, 24.f - 8.f * Sw, 4.f, 10.f); break; }
	case PTAct::Dig: { const float C = FMath::Fmod((T + Ph) * 0.8f, 1.f); const float Up = C < 0.55f ? FMath::SmoothStep(0.f, 0.55f, C) : 1.f - FMath::SmoothStep(0.55f, 0.66f, C); Drop = 14.f + 3.f * (1.f - Up); LegsSplay(22.f, 30.f, 0.f, 8.f); Bow(42.f - 14.f * Up, 8.f * Up - 4.f); Head(18.f - 4.f * Up); ArmR(18.f + 18.f * Up, 26.f + 20.f * Up, 8.f, 18.f); ArmL(16.f + 16.f * Up, 22.f + 18.f * Up, 0.f, 24.f); break; }
	case PTAct::Carry: { const float Sw = S(0.85f); if (CarryKind == 5) { Bow(3.f, 2.f * Sw); Head(0.f, -2.f * Sw); ArmR(24.f, 92.f, 10.f, 14.f); ArmL(10.f + 6.f * Sw, 28.f, 6.f, 6.f); } else { Bow(-3.f, 2.f * Sw); Head(-3.f, -2.f * Sw); ArmR(GPTCarryF, GPTCarryE, GPTCarryS, 10.f); } break; }
	case PTAct::Build: { const float C = FMath::Fmod((T + Ph) * 1.1f, 1.f); const float Up = C < 0.60f ? FMath::SmoothStep(0.f, 0.60f, C) : 1.f - FMath::SmoothStep(0.60f, 0.72f, C); Drop = 11.f - 2.f * Up; LegsSplay(16.f, 22.f, 0.f, 8.f); Rot(TEXT("pelvis"), 0.f, 2.f * (Up - 0.5f), 6.f * Up - 3.f); Bow(28.f - 8.f * Up, 14.f * Up - 6.f); ArmL(50.f, 36.f, 4.f, 22.f); ArmR(38.f + 62.f * Up, 22.f + 64.f * Up, 32.f * Up, 15.f - 10.f * Up); Head(20.f - 5.f * Up, 6.f * Up - 3.f); break; }
	case PTAct::TendFire: { const float Sw = S(0.48f); Squat(); Bow(28.f + 5.f * Sw, 8.f * Sw); Head(18.f + 3.f * Sw, 6.f * Sw); ArmR(58.f + 18.f * Sw, 20.f + 12.f * Pos(0.48f), 4.f, 10.f); ArmL(32.f + 6.f * Sw, 82.f, 4.f, 24.f); break; }
	case PTAct::Cook: { Squat(); Bow(24.f); Head(20.f); const float P = S(0.7f); ArmL(55.f, 45.f + 10.f * P, 0.f, 25.f); ArmR(55.f, 45.f - 10.f * P, 0.f, 25.f); break; }
	case PTAct::Eat: { SitG(); const float C = FMath::Fmod((T + Ph) * 0.3f, 1.f); const float E = C < 0.3f ? FMath::SmoothStep(0.f, 0.3f, C) : 1.f - FMath::SmoothStep(0.45f, 0.65f, C); const float Chew = (1.f - E) * FMath::Max(0.f, S(1.8f)); Bow(14.f - 6.f * E); ArmR(30.f + 35.f * E, 50.f + 85.f * E, 0.f, 25.f * E); ArmL(30.f + 8.f * E, 82.f, 0.f, 22.f); Head(12.f - 14.f * E + 4.f * Chew, (1.f - E) * 22.f * S(0.11f)); break; } // 16 Dec: bite, then chew with small nods while looking around, the other hand holding the rest on the lap
	case PTAct::Drink: { Kneel(); Bow(55.f); Head(25.f); const float E = Pos(0.3f); ArmL(70.f + 25.f * E, 55.f + 30.f * E, 0.f, 35.f); ArmR(70.f + 25.f * E, 55.f + 30.f * E, 0.f, 35.f); break; }
	case PTAct::Sit: { SitG(); Bow(10.f + 3.f * S(0.2f)); ArmL(24.f, 48.f, 8.f, 12.f); ArmR(24.f, 48.f, 8.f, 12.f); Head(5.f, 12.f * S(0.07f)); break; }
	case PTAct::Sleep: // 16 Dec: three ways to sleep (per person): curled on the left side, on the right side, on the back with a knee up; slow breathing, otherwise still
	{
		const float Br = S(0.23f); const int32 V = (int32)(Var % 3u);
		Rot(TEXT("spine_03"), -1.6f * Br); Rot(TEXT("clavicle_l"), 0.f, 0.f, 0.8f * Br); Rot(TEXT("clavicle_r"), 0.f, 0.f, -0.8f * Br);
		if (V < 2)
		{
			const float Sd = V == 0 ? 1.f : -1.f; Drop = 76.f; PelvisRot = FQuat(FVector(0, 1, 0), FMath::DegreesToRadians(-84.f * Sd)); // component space: X across, Y forward, Z up - a roll about Y lays them on a side (logged and checked)
			Legs(52.f, 82.f, 10.f); Rot(V == 0 ? TEXT("thigh_r") : TEXT("thigh_l"), 14.f); Rot(V == 0 ? TEXT("calf_r") : TEXT("calf_l"), -12.f); Bow(22.f);
			if (V == 0) { ArmR(105.f, 125.f, 0.f, 20.f); ArmL(28.f, 45.f, 0.f, 35.f); } else { ArmL(105.f, 125.f, 0.f, 20.f); ArmR(28.f, 45.f, 0.f, 35.f); } // the lower arm pillows the head, the upper one rests over the body (the roll lifts the left side for V0)
			Head(18.f, 8.f * Sd);
		}
		else
		{
			Drop = 84.f; PelvisRot = FQuat(FVector(1, 0, 0), FMath::DegreesToRadians(87.f)); // pitch back about X: face up
			Rot(TEXT("thigh_r"), 34.f, 0.f, -6.f); Rot(TEXT("calf_r"), -68.f); Rot(TEXT("thigh_l"), 4.f, 0.f, 8.f); Rot(TEXT("foot_l"), 30.f);
			ArmL(12.f, 100.f, 0.f, 85.f); ArmR(4.f, 15.f, 14.f); Bow(-3.f); // one hand on the belly, the other arm along the side Head(-6.f, (Var & 8u) ? 32.f : -32.f);
		}
		break;
	}
	case 40: // 16 Dec: dead, limp: face down with an arm flung up and the head turned aside, or on the back, arms loose and the head lolled to one side
	{
		if ((Var % 2u) == 0)
		{
			Drop = 86.f; PelvisRot = FQuat(FVector(1, 0, 0), FMath::DegreesToRadians(-87.f)); // face down
			Bow(-6.f); Rot(TEXT("neck_01"), 12.f); Head(-28.f, (Var & 4u) ? 75.f : -75.f);
			ArmL(150.f, 25.f, 30.f, 10.f); ArmR(12.f, 15.f, 18.f, -20.f);
			Rot(TEXT("thigh_l"), 12.f, 0.f, 22.f); Rot(TEXT("calf_l"), -38.f); Rot(TEXT("thigh_r"), -2.f, 0.f, -6.f); Rot(TEXT("foot_l"), -45.f); Rot(TEXT("foot_r"), -50.f);
		}
		else
		{
			Drop = 85.f; PelvisRot = FQuat(FVector(1, 0, 0), FMath::DegreesToRadians(87.f)); // face up
			Bow(-4.f); Head(-12.f, (Var & 4u) ? 50.f : -50.f);
			ArmL(6.f, 28.f, 55.f, 15.f); ArmR(4.f, 30.f, 40.f, 10.f); // arms fall out flat on the ground
			Rot(TEXT("thigh_l"), 6.f, 0.f, 14.f); Rot(TEXT("thigh_r"), 14.f, 0.f, -12.f); Rot(TEXT("calf_r"), -28.f); Rot(TEXT("foot_l"), 35.f); Rot(TEXT("foot_r"), 30.f);
		}
		break;
	}
	case 41: // dying: the legs give way, down onto the knees, head and arms hanging
	{
		const bool bBack = (Var % 2u) == 1; Drop = 50.f; Legs(78.f, 118.f, 35.f);
		Bow(bBack ? 8.f : 34.f); Head(bBack ? -10.f : 28.f); ArmL(14.f, 28.f, 12.f); ArmR(20.f, 32.f, 10.f);
		break;
	}
	case PTAct::Talk: { const float G = S(0.55f), G2 = S(0.9f); ArmR(32.f + 20.f * G, 70.f + 25.f * G2, 8.f, 20.f * G2); ArmL(18.f + 14.f * FMath::Max(0.f, G2), 40.f + 20.f * G, 5.f); Head(4.f * S(0.8f), 10.f * G); Bow(3.f * G, 6.f * G); break; }
	case PTAct::Hug: { ArmL(78.f, 55.f, 0.f, 42.f); ArmR(78.f, 55.f, 0.f, 42.f); Bow(8.f); Head(6.f, 25.f); break; }
	case PTAct::Dance: { const float B = S(1.0f), B2 = S(0.5f); Drop = 6.f + 8.f * FMath::Abs(B); Bow(8.f * B, 22.f * B2); ArmL(28.f + 32.f * B2, 52.f, 28.f + 22.f * B, 10.f); ArmR(28.f - 32.f * B2, 52.f, 28.f - 22.f * B, 10.f); Rot(TEXT("thigh_l"), 35.f * FMath::Max(0.f, B)); Rot(TEXT("calf_l"), -60.f * FMath::Max(0.f, B)); Rot(TEXT("thigh_r"), 35.f * FMath::Max(0.f, -B)); Rot(TEXT("calf_r"), -60.f * FMath::Max(0.f, -B)); Head(-8.f * B2, 15.f * B2); break; }
	case PTAct::Drum: { SitG(); Bow(18.f); Head(10.f); const float L = FMath::Max(0.f, S(2.2f)), Rr = FMath::Max(0.f, -S(2.2f)); ArmL(45.f + 25.f * L, 60.f - 20.f * L, 0.f, 15.f); ArmR(45.f + 25.f * Rr, 60.f - 20.f * Rr, 0.f, 15.f); break; }
	case PTAct::Pray: { Kneel(); const float P = Pos(0.18f); Bow(-12.f + 30.f * (1.f - P)); Head(-18.f * P); ArmL(120.f + 30.f * P, 15.f, 20.f); ArmR(120.f + 30.f * P, 15.f, 20.f); break; }
	case PTAct::Heal: { Kneel(); Bow(38.f); Head(25.f); const float P = S(0.5f); ArmL(70.f + 8.f * P, 30.f, 0.f, 15.f); ArmR(70.f - 8.f * P, 30.f, 0.f, 15.f); break; }
	case PTAct::Butcher: { Kneel(); Bow(42.f); Head(25.f); const float P = S(1.6f); ArmR(60.f + 25.f * P, 45.f - 25.f * P, 0.f, 15.f); ArmL(58.f, 30.f, 0.f, 10.f); break; }
	case PTAct::SpearThrow: { const float C = FMath::Fmod(T + Ph, 2.2f) / 2.2f; const float Wind = FMath::SmoothStep(0.f, 0.55f, C), Rel = FMath::SmoothStep(0.55f, 0.7f, C); Bow(-10.f * Wind + 25.f * Rel, 30.f * Wind - 40.f * Rel); ArmR(110.f + 40.f * Wind - 60.f * Rel, 60.f * Wind * (1.f - Rel), 45.f * (1.f - Rel)); ArmL(70.f * (1.f - Rel) + 30.f, 20.f, 20.f); break; }
	case PTAct::SpearStab: { const float C = FMath::Fmod(T + Ph, 1.4f) / 1.4f; const float Th = C < 0.18f ? FMath::SmoothStep(0.f, 0.18f, C) : 1.f - FMath::SmoothStep(0.25f, 0.85f, C); Drop = 10.f; Legs(16.f, 22.f); Bow(8.f + 16.f * Th, -12.f * Th); Head(-4.f); ArmR(GPTStabF + 45.f * Th, GPTStabE - 70.f * Th, -12.f, 0.f); break; } // 16 Dec: a hip-level thrust - the spear lies along the forearm (rear end under the armpit), the left hand grips it further forward (IK), and drives it out fast
	case PTAct::Fight: { const float C = FMath::Fmod(T + Ph, 1.0f); const bool bL = FMath::Fmod(T + Ph, 2.f) < 1.f; const float Pn = C < 0.25f ? C / 0.25f : FMath::Max(0.f, 1.f - (C - 0.25f) / 0.4f); Drop = 12.f; Legs(15.f, 25.f); Bow(12.f, bL ? 15.f * Pn : -15.f * Pn); ArmL(60.f + (bL ? 30.f * Pn : 0.f), 115.f - (bL ? 100.f * Pn : 0.f), 0.f, 25.f); ArmR(60.f + (!bL ? 30.f * Pn : 0.f), 115.f - (!bL ? 100.f * Pn : 0.f), 0.f, 25.f); Head(10.f); break; }
	case PTAct::Hurt: { Drop = 8.f; Bow(28.f + 4.f * S(0.3f)); Head(15.f); ArmL(45.f, 95.f, 0.f, 40.f); ArmR(20.f, 30.f); break; }
	case PTAct::HoldBaby: { const float Rk = S(0.30f); ArmL(16.f, 82.f, 10.f, 36.f); ArmR(12.f, 76.f, 10.f, 34.f); Bow(5.f + 2.f * Rk, 4.f * Rk); Head(16.f, 5.f * Rk); break; }
	case PTAct::KidPlay: { const float J = FMath::Abs(S(0.9f)); Lift = 22.f * J; Legs(25.f * (1.f - J), 40.f * (1.f - J)); ArmL(40.f + 80.f * J, 20.f, 40.f * J); ArmR(40.f + 80.f * J, 20.f, 40.f * J); Head(-10.f * J); break; }
	case PTAct::Stalk: { Legs(24.f, 38.f); Bow(30.f); Head(-22.f); ArmR(GPTStabF, GPTStabE, -12.f, 0.f); ArmL(42.f, 55.f, 0.f, 22.f); break; } // 16 Dec: a hunter creeping up on prey - bent low, knees soft, eyes on the animal, spear held ready
	case PTAct::ElderWalk: { Bow(26.f); Rot(TEXT("neck_01"), 10.f); Head(-8.f); ArmR(35.f, 35.f); Drop = 5.f; Legs(6.f, 10.f); break; }
	case PTAct::PetDog: { Squat(); Bow(35.f); Head(25.f); const float P = S(0.6f); ArmR(62.f + 6.f * P, 25.f + 10.f * P, 0.f, 10.f * P); ArmL(20.f, 40.f); break; }
	// 16 Dec: ritual movements (Gideon: "real ritual animations")
	case 33: { Kneel(); const float Rk = S(0.22f); Bow(46.f + 10.f * Rk); Head(30.f + 6.f * Rk); ArmL(105.f, 128.f, 6.f, 30.f); ArmR(105.f, 128.f, 6.f, 30.f); break; } // mourning: kneeling, rocking slowly, face in the hands
	case 34: { const float Sw = S(0.25f), Pu = Pos(0.5f); Bow(-14.f - 6.f * Pu, 10.f * Sw); Head(-30.f - 8.f * Pu, 10.f * Sw); ArmL(150.f + 15.f * Pu, 18.f, 38.f + 8.f * Sw); ArmR(150.f + 15.f * Pu, 18.f, 38.f - 8.f * Sw); Rot(TEXT("pelvis"), 0.f, 0.f, 4.f * Sw); break; } // calling on the spirits: arms raised to the sky, swaying, chanting
	case 35: { const float D = FMath::Max(0.f, S(0.8f)); Bow(12.f); Head(10.f); ArmR(88.f + 14.f * D, 70.f - 30.f * D, 8.f, 12.f); ArmL(55.f, 95.f, 0.f, 35.f); break; } // marking with ochre: one hand holds the paint bowl, the other dabs at the youth's face
	case 36: { const float C = FMath::Fmod((T + Ph) * 1.6f, 1.f); const float Cl = C < 0.18f ? 1.f - C / 0.18f : 0.f; Drop = 3.f * Pos(1.6f); ArmL(62.f, 78.f - 18.f * Cl, 10.f + 20.f * (1.f - Cl), 32.f * Cl); ArmR(62.f, 78.f - 18.f * Cl, 10.f + 20.f * (1.f - Cl), 32.f * Cl); Head(-6.f, 10.f * S(0.3f)); Bow(2.f * S(1.6f)); break; } // clapping the rhythm, bouncing on the knees
	case 42: { Bow(-2.f); Head(3.f, 38.f * S(0.05f)); ArmR(16.f, 64.f, 10.f, 6.f); ArmL(3.f, 10.f, 7.f); Legs(0.f, 3.f); break; } // 16 Dec: standing guard - spear grounded upright in the right hand, the head slowly sweeping over the captives
	case 37: { Kneel(); Bow(22.f); Head(28.f); ArmL(22.f, 42.f, 0.f, 18.f); ArmR(22.f, 42.f, 0.f, 18.f); break; } // kneeling before the shaman, head bowed (youth at coming of age, hunters at the blessing)
	case 38: { const float C = FMath::Fmod((T + Ph) * 0.9f, 1.f); const float St = FMath::Sin(C * 2.f * PI); const float Up = FMath::Max(0.f, St), Dn = FMath::Max(0.f, -St); Drop = 8.f + 6.f * Dn; Bow(18.f + 10.f * Dn, 20.f * St); Head(-10.f * Up, 18.f * St); Rot(TEXT("thigh_l"), 55.f * Up); Rot(TEXT("calf_l"), -75.f * Up); Rot(TEXT("thigh_r"), 55.f * Dn); Rot(TEXT("calf_r"), -75.f * Dn); ArmL(40.f + 70.f * Up, 60.f, 35.f, 0.f); ArmR(40.f + 70.f * Dn, 60.f, 35.f, 0.f); break; } // stamp dance round the fire: knees high in turn, body low, arms swinging up
	case PTAct::Greet: { const float P = S(1.3f); ArmR(150.f, 40.f, 25.f, 25.f * P); Head(-5.f, 6.f * P); break; }
	case PTAct::Swim: // breaststroke, body flat in the water, head up looking ahead (the actor is lowered to the surface by the subsystem)
	{
		const float C = FMath::Frac((T + Ph) * 0.75f);                 // one stroke every 1.33 s
		const float Pull = FMath::SmoothStep(0.f, 0.45f, C) * (1.f - FMath::SmoothStep(0.55f, 0.95f, C)); // arms sweep out and back, then glide forward
		const float Kick = FMath::SmoothStep(0.35f, 0.6f, C) * (1.f - FMath::SmoothStep(0.6f, 0.85f, C)); // legs draw up and kick as the arms recover
		PelvisRot = FQuat(FVector(1, 0, 0), FMath::DegreesToRadians(-72.f));
		Bow(-22.f); Rot(TEXT("neck_01"), 18.f); Head(-38.f);
		ArmL(165.f - 70.f * Pull, 15.f + 75.f * Pull, 10.f + 60.f * Pull, 10.f * Pull); ArmR(165.f - 70.f * Pull, 15.f + 75.f * Pull, 10.f + 60.f * Pull, 10.f * Pull);
		Rot(TEXT("thigh_l"), 10.f + 55.f * Kick, 0.f, 22.f * Kick); Rot(TEXT("thigh_r"), 10.f + 55.f * Kick, 0.f, -22.f * Kick); Rot(TEXT("calf_l"), -15.f - 85.f * Kick); Rot(TEXT("calf_r"), -15.f - 85.f * Kick);
		Rot(TEXT("foot_l"), -35.f + 40.f * Kick); Rot(TEXT("foot_r"), -35.f + 40.f * Kick);
		break;
	}
	case PTAct::Tread: // treading water upright: sculling hands, slow bicycling legs
	{
		const float P = S(0.8f), Q = S(0.4f);
		Bow(6.f); Head(-4.f, 20.f * Q);
		ArmL(35.f + 10.f * P, 35.f, 55.f, 35.f * P); ArmR(35.f - 10.f * P, 35.f, 55.f, -35.f * P);
		Rot(TEXT("thigh_l"), 35.f + 25.f * P); Rot(TEXT("thigh_r"), 35.f - 25.f * P); Rot(TEXT("calf_l"), -55.f - 30.f * P); Rot(TEXT("calf_r"), -55.f + 30.f * P);
		break;
	}
	default: return;
	}
	if (GPTLieDbg > 0 && (A == PTAct::Sleep || A == 40)) { PelvisRot = FQuat(GPTLieDbg == 1 ? FVector(1, 0, 0) : GPTLieDbg == 2 ? FVector(0, 1, 0) : FVector(0, 0, 1), FMath::DegreesToRadians(GPTLieDeg)); if (!GPTLieLimbs) R.Reset(); Drop = GPTLieDrop; }
	{
	}
	auto Apply = [&](FCompactPoseBoneIndex B, const FQuat& D)
	{
		const FCompactPoseBoneIndex Par = BC.GetParentBoneIndex(B);
		const FQuat Pq = Par.GetInt() != INDEX_NONE ? PTCSRot(BC, Output.Pose, Par) : FQuat::Identity;
		FTransform& L = Output.Pose[B];
		L.SetRotation((Pq.Inverse() * D * Pq * L.GetRotation()).GetNormalized());
	};
	const FCompactPoseBoneIndex Pel = PTBone(BC, Output, TEXT("pelvis"));
	if (Pel.GetInt() != INDEX_NONE)
	{
		FTransform& L = Output.Pose[Pel];
		const FCompactPoseBoneIndex Par = BC.GetParentBoneIndex(Pel);
		const FQuat Pq = Par.GetInt() != INDEX_NONE ? PTCSRot(BC, Output.Pose, Par) : FQuat::Identity;
		L.AddToTranslation(Pq.Inverse().RotateVector(FVector(0.f, 0.f, (Lift - Drop) * W)));
		const FQuat CS0 = PTCSRot(BC, Output.Pose, Pel);
		if (!PelvisRot.Equals(FQuat::Identity)) Apply(Pel, FQuat::Slerp(FQuat::Identity, PelvisRot, W));
		if (GPTLieDbg && (A == PTAct::Sleep || A == 40)) { static double LT = 0; const double Now = FPlatformTime::Seconds(); if (Now - LT > 1.0) { LT = Now; const FQuat CS1 = PTCSRot(BC, Output.Pose, Pel); UE_LOG(LogTemp, Log, TEXT("[PTLie] var %u W %.2f rot %s | pelvis CS up before %s after %s fwd before %s after %s | parent %s"), Var, W, *PelvisRot.Euler().ToCompactString(), *CS0.GetAxisZ().ToCompactString(), *CS1.GetAxisZ().ToCompactString(), *CS0.GetAxisY().ToCompactString(), *CS1.GetAxisY().ToCompactString(), *BC.GetReferenceSkeleton().GetBoneName(BC.MakeMeshPoseIndex(BC.GetParentBoneIndex(Pel)).GetInt()).ToString()); } }
	}
	// parent-first: the array is in authoring order; sort by compact index (parents always precede children)
	TArray<TPair<int32, FQuat>, TInlineAllocator<24>> D;
	for (const FR& X : R)
	{
		const FCompactPoseBoneIndex B = PTBone(BC, Output, X.B); if (B.GetInt() == INDEX_NONE) continue;
		FQuat Q(X.Ax, FMath::DegreesToRadians(X.Deg * W));
		if (A == PTAct::Sleep || A == 40 || A == 41) { const FQuat PW = FQuat::Slerp(FQuat::Identity, PelvisRot, W); Q = PW * Q * PW.Inverse(); } // 16 Dec: lying poses bend the limbs in the body's own frame (in world axes the legs and arms stuck up in the air)
		bool bFound = false; for (auto& P : D) if (P.Key == B.GetInt()) { P.Value = Q * P.Value; bFound = true; break; }
		if (!bFound) D.Add(TPair<int32, FQuat>(B.GetInt(), Q));
	}
	D.Sort([](const TPair<int32, FQuat>& X, const TPair<int32, FQuat>& Y) { return X.Key < Y.Key; });
	for (const auto& P : D) Apply(FCompactPoseBoneIndex(P.Key), P.Value);
	// 17 Dec: ground the floor poses (sitting, kneeling, squatting, lying). The fixed Drop above fitted one body size: tall people sat in the air,
	// small ones sank into the ground. Measure the lowest hip / knee / ankle / toe (and back and head when lying) and set the body down on it.
	if (GMode == 0 && Drop >= 40.f) GMode = 3;
	if (GMode && GPTGroundPose && Pel.GetInt() != INDEX_NONE)
	{
		static const TCHAR* GB[] = { TEXT("pelvis"), TEXT("thigh_l"), TEXT("thigh_r"), TEXT("calf_l"), TEXT("calf_r"), TEXT("foot_l"), TEXT("foot_r"), TEXT("ball_l"), TEXT("ball_r"), TEXT("spine_03"), TEXT("head") };
		const float GC[] = { GPTSitButt, GPTSitButt - 3.f, GPTSitButt - 3.f, 6.f, 6.f, 7.f, 7.f, 3.f, 3.f, 13.f, 11.f }; // how far each joint sits above the skin that touches the ground
		FCSPose<FCompactPose> CS; CS.InitPose(Output.Pose); float MinZ = 1e9f, FootZ = 1e9f; int32 MinB = -1;
		for (int32 k = 0; k < UE_ARRAY_COUNT(GB); ++k) { const FCompactPoseBoneIndex B = PTBone(BC, Output, GB[k]); if (B.GetInt() == INDEX_NONE) continue; if (k >= 5 && k <= 8) FootZ = FMath::Min(FootZ, CS.GetComponentSpaceTransform(B).GetLocation().Z - GC[k]);
			if ((GMode == 1 && k > 2 && k < 9) || (GMode == 2 && k < 3)) continue; /* sitting rests on the buttocks (pelvis, hips, low back), kneeling on knees and feet */ const float Z = CS.GetComponentSpaceTransform(B).GetLocation().Z - GC[k] * GPTGroundClear; if (Z < MinZ) { MinZ = Z; MinB = k; } }
		if (MinZ < 1e8f)
		{
			const FCompactPoseBoneIndex Par = BC.GetParentBoneIndex(Pel); const FQuat Pq = Par.GetInt() != INDEX_NONE ? PTCSRot(BC, Output.Pose, Par) : FQuat::Identity;
			Output.Pose[Pel].AddToTranslation(Pq.Inverse().RotateVector(FVector(0.f, 0.f, -MinZ * W)));
			if (GPTGroundLog) { static double LT = 0; const double Now = FPlatformTime::Seconds(); if (Now - LT > 2.0) { LT = Now; UE_LOG(LogTemp, Log, TEXT("[PTGround] act %d mode %d W %.2f lowest %s was %+.1f cm off the ground - set down; feet then at %+.1f"), A, GMode, W, MinB >= 0 ? GB[MinB] : TEXT("?"), MinZ, FootZ - MinZ); } }
		}
	}
}

// S9: two-handed tools (axe, digging stick, spear): the left hand is solved (two-bone IK) onto the tool shaft held by the right hand.
// The shaft runs along the right hand's local Z axis (the same axis the prop is attached on in APTPerson::UpdateProps).
void FPTPersonAnimProxy::HandIK(FPoseContext& Output)
{
	const FBoneContainer& BC = Output.Pose.GetBoneContainer();
	const FCompactPoseBoneIndex UA = PTBone(BC, Output, TEXT("upperarm_l")), LA = PTBone(BC, Output, TEXT("lowerarm_l")), HL = PTBone(BC, Output, TEXT("hand_l")), HR = PTBone(BC, Output, TEXT("hand_r"));
	if (UA.GetInt() == INDEX_NONE || LA.GetInt() == INDEX_NONE || HL.GetInt() == INDEX_NONE || HR.GetInt() == INDEX_NONE) return;
	FCSPose<FCompactPose> CS; CS.InitPose(Output.Pose);
	const FTransform R = CS.GetComponentSpaceTransform(HR);
	FTransform A = CS.GetComponentSpaceTransform(UA), B = CS.GetComponentSpaceTransform(LA), C = CS.GetComponentSpaceTransform(HL);
	const FVector Eff = R.TransformPosition(IKMode == 2 ? FVector(IKGrip, 0.f, 0.f) : FVector(0.f, 0.f, IKGrip)); // mode 2: the tool lies along the hand X axis (spear held for a thrust)
	const FVector Pole = B.GetLocation() + FVector(35.f, -10.f, -25.f);
	const FQuat HandRot = C.GetRotation();
	AnimationCore::SolveTwoBoneIK(A, B, C, Pole, Eff, false, 1.0, 1.0);
	C.SetRotation(HandRot);
	if (GPTAnimDbg == -2) { static double LI = 0; const double Nw = FPlatformTime::Seconds(); if (Nw - LI > 1.0) { LI = Nw; UE_LOG(LogTemp, Log, TEXT("[PTIK] act %d mode %d grip %.1f handR %s eff %s shoulderL %s handL after %s"), Act, IKMode, IKGrip, *R.GetLocation().ToCompactString(), *Eff.ToCompactString(), *A.GetLocation().ToCompactString(), *C.GetLocation().ToCompactString()); } }
	TArray<FBoneTransform> BT; BT.Add(FBoneTransform(UA, A)); BT.Add(FBoneTransform(LA, B)); BT.Add(FBoneTransform(HL, C));
	CS.SafeSetCSBoneTransforms(BT);
	FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(MoveTemp(CS), Output.Pose);
}
