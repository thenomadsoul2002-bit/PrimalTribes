#include "PTFaceAnim.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "HAL/IConsoleManager.h"

static float GPTFaceJaw = 0.25f, GPTFaceNose = 0.2f, GPTFaceEye = 0.15f, GPTFaceCheek = 0.18f, GPTFaceBrow = 1.0f;
static FAutoConsoleVariableRef CVF1(TEXT("pt.face.jaw"), GPTFaceJaw, TEXT("child face: jaw shrink at newborn"));
static FAutoConsoleVariableRef CVF2(TEXT("pt.face.nose"), GPTFaceNose, TEXT("child face: nose shrink at newborn"));
static FAutoConsoleVariableRef CVF3(TEXT("pt.face.eye"), GPTFaceEye, TEXT("child face: eye growth at newborn"));
static FAutoConsoleVariableRef CVF4(TEXT("pt.face.cheek"), GPTFaceCheek, TEXT("child face: cheek fullness at newborn"));
static FAutoConsoleVariableRef CVF5(TEXT("pt.face.brow"), GPTFaceBrow, TEXT("child face: brow-ridge flattening at newborn"));

static float GPTFaceEmoGain = 1.0f;
static float GPTFaceTalkGain = 1.0f;
static int32 GPTFaceForceEmo = -1;     // -1 = live AI; 0..6 = Neutral, Happy, Angry, Fear, Sad, Pain, Awe
static float GPTFaceForceTalk = -1.f;  // <0 = live AI; 0..1 = force talking strength
static FAutoConsoleVariableRef CVFEmo(TEXT("pt.face.emo"), GPTFaceEmoGain, TEXT("facial emotion gain (0 off, 1 normal)"));
static FAutoConsoleVariableRef CVFTalk(TEXT("pt.face.talk"), GPTFaceTalkGain, TEXT("facial talking animation gain (0 off, 1 normal)"));
static FAutoConsoleVariableRef CVFForceEmo(TEXT("pt.face.force"), GPTFaceForceEmo, TEXT("test: force emotion on all people (-1 live, 0 neutral, 1 happy, 2 angry, 3 fear, 4 sad, 5 pain, 6 awe)"));
static FAutoConsoleVariableRef CVFForceTalk(TEXT("pt.face.forcetalk"), GPTFaceForceTalk, TEXT("test: force talking on all people (-1 live, 0..1 strength)"));

void FPTFaceAnimProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
	UPTFaceAnim* A = Cast<UPTFaceAnim>(InAnimInstance); if (!A) return;
	Kid = A->Kid;
	FaceSeed = A->FaceSeed;
	const float Dt = FMath::Clamp(DeltaSeconds, 0.f, 0.1f);
	FaceTime += Dt;

	// Smoothly blend emotion weights toward the active target emotion
	const int32 TargetEmo = (GPTFaceForceEmo >= 0 && GPTFaceForceEmo < (int32)EPTFaceEmotion::Count)
		? GPTFaceForceEmo
		: (int32)A->Emotion;
	const float TargetStr = (GPTFaceForceEmo >= 0) ? 1.f : FMath::Clamp(A->EmotionStrength, 0.f, 1.f);
	const float Alpha = 1.f - FMath::Exp(-5.5f * Dt);
	for (int32 e = 0; e < (int32)EPTFaceEmotion::Count; ++e)
	{
		const float Goal = (e == TargetEmo) ? TargetStr : (e == 0 ? (1.f - TargetStr) : 0.f);
		EmW[e] = FMath::Lerp(EmW[e], Goal, Alpha);
	}
	const float GoalTalk = (GPTFaceForceTalk >= 0.f) ? FMath::Clamp(GPTFaceForceTalk, 0.f, 1.f) : FMath::Clamp(A->TalkStrength, 0.f, 1.f);
	TalkW = FMath::Lerp(TalkW, GoalTalk, 1.f - FMath::Exp(-11.f * Dt));

	USkeletalMeshComponent* Face = A->GetSkelMeshComponent(); USkeletalMeshComponent* Body = A->Source.Get();
	if (!Face || !Body || !Face->GetSkeletalMeshAsset() || !Body->GetSkeletalMeshAsset()) { BodyLocal.Reset(); return; }
	if (A->MapFace.Get() != Face->GetSkeletalMeshAsset() || A->MapBody.Get() != Body->GetSkeletalMeshAsset())
	{
		A->MapFace = Face->GetSkeletalMeshAsset(); A->MapBody = Body->GetSkeletalMeshAsset();
		const int32 N = Face->GetNumBones();
		A->Map.SetNumUninitialized(N);
		for (int32 i = 0; i < N; ++i) A->Map[i] = Body->GetBoneIndex(Face->GetBoneName(i));
	}
	FaceToBody = A->Map;
	BodyLocal = Body->GetBoneSpaceTransforms();
}

bool FPTFaceAnimProxy::Evaluate(FPoseContext& Output)
{
	Output.Pose.ResetToRefPose();
	const FBoneContainer& BC = Output.Pose.GetBoneContainer();
	const FReferenceSkeleton& RS = BC.GetReferenceSkeleton();
	for (FCompactPoseBoneIndex CI : Output.Pose.ForEachBoneIndex())
	{
		const int32 MI = BC.MakeMeshPoseIndex(CI).GetInt();
		const int32 BI = FaceToBody.IsValidIndex(MI) ? FaceToBody[MI] : INDEX_NONE;
		if (BodyLocal.IsValidIndex(BI)) Output.Pose[CI] = BodyLocal[BI];
	}

	// 1. Child / baby facial proportions (bone-space shaping)
	if (Kid > 0.001f)
	{
		const float K = FMath::Clamp(Kid, 0.f, 1.f);
		const float BabyExtra = FMath::Clamp((K - 0.65f) / 0.35f, 0.f, 1.f);
		auto Sc = [&](const TCHAR* Name, float S)
		{
			const int32 MI = RS.FindBoneIndex(FName(Name)); if (MI == INDEX_NONE) return;
			const FCompactPoseBoneIndex CI = BC.MakeCompactPoseIndex(FMeshPoseBoneIndex(MI));
			if (CI.GetInt() == INDEX_NONE) return;
			Output.Pose[CI].SetScale3D(Output.Pose[CI].GetScale3D() * S);
		};
		auto Pull = [&](const TCHAR* Name, float F)
		{
			const int32 MI = RS.FindBoneIndex(FName(Name)); if (MI == INDEX_NONE) return;
			const FCompactPoseBoneIndex CI = BC.MakeCompactPoseIndex(FMeshPoseBoneIndex(MI));
			if (CI.GetInt() == INDEX_NONE) return;
			Output.Pose[CI].SetTranslation(Output.Pose[CI].GetTranslation() * F);
		};
		Sc(TEXT("FACIAL_C_Jaw"), 1.f - (GPTFaceJaw + 0.06f * BabyExtra) * K); Pull(TEXT("FACIAL_C_Jaw"), 1.f - 0.08f * K);
		Sc(TEXT("FACIAL_C_LowerLipRotation"), 1.f - 0.1f * K);
		for (const TCHAR* N : { TEXT("FACIAL_C_Nose"), TEXT("FACIAL_C_NoseBridge"), TEXT("FACIAL_C_NoseUpper") }) Sc(N, 1.f - (GPTFaceNose + 0.05f * BabyExtra) * K);
		for (const TCHAR* N : { TEXT("FACIAL_C_NoseTip"), TEXT("FACIAL_C_NoseLower"), TEXT("FACIAL_L_Nostril"), TEXT("FACIAL_R_Nostril") }) Pull(N, 1.f - GPTFaceNose * 0.6f * K);
		for (const TCHAR* N : { TEXT("FACIAL_L_Eye"), TEXT("FACIAL_R_Eye"), TEXT("FACIAL_L_EyeParallel"), TEXT("FACIAL_R_EyeParallel") }) Sc(N, 1.f + (GPTFaceEye + 0.06f * BabyExtra) * K);
		for (const TCHAR* N : { TEXT("FACIAL_L_CheekOuter"), TEXT("FACIAL_R_CheekOuter"), TEXT("FACIAL_L_CheekInner"), TEXT("FACIAL_R_CheekInner"), TEXT("FACIAL_L_CheekLower"), TEXT("FACIAL_R_CheekLower") })
		{ Sc(N, 1.f + (GPTFaceCheek + 0.10f * BabyExtra) * K); Pull(N, 1.f + (GPTFaceCheek + 0.06f * BabyExtra) * 0.4f * K); }
		for (const TCHAR* N : { TEXT("FACIAL_L_ForeheadIn"), TEXT("FACIAL_R_ForeheadIn"), TEXT("FACIAL_L_ForeheadMid"), TEXT("FACIAL_R_ForeheadMid"), TEXT("FACIAL_L_ForeheadOut"), TEXT("FACIAL_R_ForeheadOut"), TEXT("FACIAL_C_ForeheadSkin") }) Pull(N, 1.f - 0.04f * GPTFaceBrow * K);
	}

	// 2. Drive MetaHuman RigLogic (ABP_Face_PostProcess) via standard CTRL_expressions_* animation curves!
	// RigLogic solves all 875 facial bones, teeth, tongue, eyelids, lips, jaw, and animated wrinkle maps natively.
	auto SetC = [&](const TCHAR* Name, float Val)
	{
		const float V = FMath::Clamp(Val, 0.f, 1.f);
		if (V > 0.002f) Output.Curve.Set(FName(Name), V);
	};
	auto SetLR = [&](const TCHAR* LName, const TCHAR* RName, float Val)
	{
		const float V = FMath::Clamp(Val, 0.f, 1.f);
		if (V > 0.002f) { Output.Curve.Set(FName(LName), V); Output.Curve.Set(FName(RName), V); }
	};

	const float EG = FMath::Max(0.f, GPTFaceEmoGain) * FMath::Lerp(1.f, 0.85f, Kid);
	const float wHap = EmW[(int32)EPTFaceEmotion::Happy] * EG;
	const float wAng = EmW[(int32)EPTFaceEmotion::Angry] * EG;
	const float wFer = EmW[(int32)EPTFaceEmotion::Fear]  * EG;
	const float wSad = EmW[(int32)EPTFaceEmotion::Sad]   * EG;
	const float wPai = EmW[(int32)EPTFaceEmotion::Pain]  * EG;
	const float wAwe = EmW[(int32)EPTFaceEmotion::Awe]   * EG;

	// Natural periodic blinking (desynchronized per person via FaceSeed)
	const float BlinkPeriod = 3.4f + (float)(FaceSeed % 23u) * 0.11f;
	const float BlinkPhase = FMath::Fmod(FaceTime + (float)(FaceSeed % 97u) * 0.07f, BlinkPeriod);
	float BlinkW = 0.f;
	if (BlinkPhase < 0.16f)
	{
		const float u = BlinkPhase / 0.16f;
		BlinkW = u < 0.45f ? (u / 0.45f) : (1.f - (u - 0.45f) / 0.55f);
	}

	// Talking cadence: natural syllable rhythm with conversational breath pauses & vowel shaping
	float TalkOpen = 0.f, TalkFunnel = 0.f, TalkWide = 0.f, TalkBrow = 0.f;
	const float TG = TalkW * FMath::Max(0.f, GPTFaceTalkGain);
	if (TG > 0.01f)
	{
		const float Ph = (float)(FaceSeed % 61u) * 0.37f;
		const float t = FaceTime + Ph;
		const float PhraseGate = FMath::SmoothStep(-0.40f, 0.12f, FMath::Sin(t * 1.45f) + 0.35f * FMath::Sin(t * 0.55f));
		const float Syl = 0.50f + 0.32f * FMath::Sin(t * 11.5f) + 0.18f * FMath::Sin(t * 7.2f + 1.1f);
		const float Mouth = FMath::Clamp(Syl * PhraseGate, 0.f, 1.f) * TG;
		TalkOpen = 0.52f * Mouth;
		const float Shape = FMath::Sin(t * 5.8f + 0.4f);
		TalkFunnel = FMath::Max(0.f,  Shape) * 0.45f * Mouth;
		TalkWide   = FMath::Max(0.f, -Shape) * 0.35f * Mouth;
		TalkBrow   = FMath::Max(0.f, FMath::Sin(t * 3.1f)) * 0.22f * PhraseGate * TG;
	}

	// Eyebrows
	SetLR(TEXT("CTRL_expressions_browDownL"), TEXT("CTRL_expressions_browDownR"),
		0.88f * wAng + 0.55f * wPai + 0.22f * wSad);
	SetLR(TEXT("CTRL_expressions_browRaiseInL"), TEXT("CTRL_expressions_browRaiseInR"),
		0.25f * wHap + 0.85f * wFer + 0.72f * wSad + 0.65f * wAwe + TalkBrow);
	SetLR(TEXT("CTRL_expressions_browRaiseOuterL"), TEXT("CTRL_expressions_browRaiseOuterR"),
		0.28f * wHap + 0.65f * wFer + 0.55f * wAwe + TalkBrow * 0.6f);

	// Eyes & Cheeks
	SetLR(TEXT("CTRL_expressions_eyeBlinkL"), TEXT("CTRL_expressions_eyeBlinkR"),
		FMath::Max(BlinkW, 0.55f * wPai + 0.22f * wSad));
	SetLR(TEXT("CTRL_expressions_eyeWidenL"), TEXT("CTRL_expressions_eyeWidenR"),
		0.78f * wFer + 0.42f * wAwe);
	SetLR(TEXT("CTRL_expressions_eyeSquintInnerL"), TEXT("CTRL_expressions_eyeSquintInnerR"),
		0.45f * wHap + 0.60f * wAng + 0.78f * wPai);
	SetLR(TEXT("CTRL_expressions_eyeCheekRaiseL"), TEXT("CTRL_expressions_eyeCheekRaiseR"),
		0.72f * wHap + 0.55f * wPai);
	SetLR(TEXT("CTRL_expressions_noseWrinkleL"), TEXT("CTRL_expressions_noseWrinkleR"),
		0.65f * wAng + 0.72f * wPai);

	// Mouth & Lips
	SetLR(TEXT("CTRL_expressions_mouthCornerPullL"), TEXT("CTRL_expressions_mouthCornerPullR"),
		0.82f * wHap + 0.12f * wAwe + TalkWide * 0.4f);
	SetLR(TEXT("CTRL_expressions_mouthDimpleL"), TEXT("CTRL_expressions_mouthDimpleR"),
		0.45f * wHap);
	SetLR(TEXT("CTRL_expressions_mouthCornerDepressL"), TEXT("CTRL_expressions_mouthCornerDepressR"),
		0.78f * wSad + 0.52f * wAng + 0.35f * wFer + 0.30f * wPai);
	SetLR(TEXT("CTRL_expressions_mouthStretchL"), TEXT("CTRL_expressions_mouthStretchR"),
		0.55f * wFer + 0.62f * wPai + TalkWide);
	SetLR(TEXT("CTRL_expressions_mouthUpperLipRaiseL"), TEXT("CTRL_expressions_mouthUpperLipRaiseR"),
		0.18f * wHap + 0.55f * wAng + 0.62f * wPai + TalkOpen * 0.28f);
	SetLR(TEXT("CTRL_expressions_mouthLowerLipDepressL"), TEXT("CTRL_expressions_mouthLowerLipDepressR"),
		0.16f * wHap + 0.35f * wFer + 0.45f * wPai + TalkOpen * 0.40f);
	SetLR(TEXT("CTRL_expressions_mouthFunnelUL"), TEXT("CTRL_expressions_mouthFunnelUR"),
		TalkFunnel + 0.15f * wAwe);
	SetLR(TEXT("CTRL_expressions_mouthFunnelDL"), TEXT("CTRL_expressions_mouthFunnelDR"),
		TalkFunnel + 0.15f * wAwe);
	SetC(TEXT("CTRL_expressions_mouthPressU"), 0.35f * wAng * (1.f - TalkW));
	SetC(TEXT("CTRL_expressions_mouthPressD"), 0.35f * wAng * (1.f - TalkW));

	// Jaw open (emotions + live talking)
	const float JawOpen = 0.14f * wHap + 0.15f * wAng + 0.48f * wFer + 0.36f * wPai + 0.22f * wAwe + TalkOpen;
	SetC(TEXT("CTRL_expressions_jawOpen"), JawOpen);

	return true;
}