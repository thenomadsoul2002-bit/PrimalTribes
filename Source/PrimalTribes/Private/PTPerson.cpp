#include "PTPerson.h"
#include "Materials/MaterialInstance.h"
#include "PTFaceAnim.h"
#include "PTPersonAnim.h"
#include "Animation/Skeleton.h"
#include "HAL/IConsoleManager.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimSequence.h"
#include "Engine/SkeletalMesh.h"
#include "GroomComponent.h"
#include "NiagaraComponent.h"
#include "GroomAsset.h"
#include "GroomBindingAsset.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Rendering/SkeletalMeshLODRenderData.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/Texture.h"
#include "Misc/PackageName.h"
#include "EngineUtils.h"
// S31b (Gideon: "MAKE THE SEAMS AND SKINS BLEND IN"): the body skin instance is driven from the face skin instance of the same person - one tone, one micro-detail setup.
// The MetaHuman face and body share the parent M_skin_unified_baked; they differed in micro-detail (tiling 44 vs 70, mask A vs D, mask texture), which read as a lighter band at the collar.
static int32 GPTSeamBodyLOD = 1; static FAutoConsoleVariableRef CVSeamBodyLOD(TEXT("pt.seam.bodylod"), GPTSeamBodyLOD, TEXT("forced LOD for person bodies (1 = LOD0, matches the face at the collar; 0 = auto)"));
static int32 GPTSkinMatch = 2; /* skin tones: girls on a borrowed male body wear their own skin */ static FAutoConsoleVariableRef CVSkinMatch(TEXT("pt.skin.match"), GPTSkinMatch, TEXT("S31b: body skin material follows the face skin material (1), 2 = also the person's own body textures when the body mesh is borrowed"));
static FLinearColor GPTSkinBodyMul(1.f, 1.f, 1.f); static float GPTSkinBodyVal = 1.f; static FAutoConsoleVariableRef CVSkinBodyVal(TEXT("pt.skin.bodyval"), GPTSkinBodyVal, TEXT("S31b: extra body basecolor value factor (tone trim)"));
static int32 GPTBodyFaceParent = 0; static FAutoConsoleVariableRef CVBodyFaceParent(TEXT("pt.skin.bodyparent"), GPTBodyFaceParent, TEXT("S31e: body skin instance built on the face skin material (same static switches) with the body textures"));
static int32 GPTCollarBlend = 1; static FAutoConsoleVariableRef CVCollarBlend(TEXT("pt.skin.collar"), GPTCollarBlend, TEXT("S31c: use the collar-blended face BaseColor where baked"));
static float GPTSkinMulR = 1.0f, GPTSkinMulG = 1.0f, GPTSkinMulB = 1.0f; // 19 Dec (Gideon: head and body colors not the same): Neanderthal kid chest measured cooler/paler than the cheek (B/R 0.68 vs 0.49); was 1.38,1.52,1.62 // seam r5: Neanderthal-faced (Neanderthal, Denisovan) body tone measured at the collar in game (dseam_d8, auto exposure on); was 0.93,0.91,0.90 // S31b: measured at the collar line (Denisovan/Neanderthal, sun): the MetaHuman body bake is ~7-11 % lighter and pinker than the face bake
static FAutoConsoleVariableRef CVSkMR(TEXT("pt.skin.mulr"), GPTSkinMulR, TEXT("S31b body basecolor multiply R")); static FAutoConsoleVariableRef CVSkMG(TEXT("pt.skin.mulg"), GPTSkinMulG, TEXT("S31b G")); static FAutoConsoleVariableRef CVSkMB(TEXT("pt.skin.mulb"), GPTSkinMulB, TEXT("S31b B"));
static float GPTSapMulR = 1.0f, GPTSapMulG = 1.0f, GPTSapMulB = 1.0f; // seam r3: Sapiens-faced people (Sapiens, Floresiensis) - the body bake is ~10-20 % darker/browner than their face at the collar (dseam_d4 / dseam_r3)
static FAutoConsoleVariableRef CVSapMR(TEXT("pt.skin.sap.mulr"), GPTSapMulR, TEXT("seam r3: body basecolor multiply R for Sapiens faces")); static FAutoConsoleVariableRef CVSapMG(TEXT("pt.skin.sap.mulg"), GPTSapMulG, TEXT("G")); static FAutoConsoleVariableRef CVSapMB(TEXT("pt.skin.sap.mulb"), GPTSapMulB, TEXT("B"));
static float GPTKidSapMul = 1.0f; static FAutoConsoleVariableRef CVKidSapMul(TEXT("pt.skin.kidsap"), GPTKidSapMul, TEXT("S32 seam: extra body basecolor multiply for the Sapiens child body"));
static bool PTIsSapFace(UMaterialInterface* M) { for (int32 i = 0; M && i < 6; ++i) { if (M->GetPathName().Contains(TEXT("MH_Sapiens"))) return true; UMaterialInstance* MI = Cast<UMaterialInstance>(M); M = MI ? MI->Parent.Get() : nullptr; } return false; }
static void PTBodyTone(USkeletalMeshComponent* Body, UMaterialInterface* FM) { FLinearColor C(1.f, 1.f, 1.f, 1.f); if (FM) FM->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Basecolor Global Multiply Post-Bake")), C); UMaterialInterface* BM = Body->GetNumMaterials() ? Body->GetMaterial(0) : nullptr; const bool bSap = BM ? PTIsSapFace(BM) : PTIsSapFace(FM); /* S32 seam: the body bake decides (Denisovan kids wear a Sapiens face on a Neanderthal-type body: the face-based pick left the body ~30 % too dark below the collar) */ const float KK = (Body->GetSkeletalMeshAsset() && Body->GetSkeletalMeshAsset()->GetName().StartsWith(TEXT("SKM_Kid_Sapiens"))) ? GPTKidSapMul : 1.f; /* S32 seam: the Sapiens child body bakes ~25 % darker than the face at the collar */ Body->SetVectorParameterValueOnMaterials(TEXT("Basecolor Global Multiply Post-Bake"), FVector(C.R * (bSap ? GPTSapMulR : GPTSkinMulR) * KK, C.G * (bSap ? GPTSapMulG : GPTSkinMulG) * KK, C.B * (bSap ? GPTSapMulB : GPTSkinMulB) * KK)); }
static bool PTIsFaceSkinSlot(USkeletalMeshComponent* Face, int32 i, const TArray<FName>& SN)
{
	if (SN.IsValidIndex(i) && SN[i].ToString().Contains(TEXT("head"), ESearchCase::IgnoreCase)) return true;
	if (UMaterialInterface* M = Face ? Face->GetMaterial(i) : nullptr)
		for (UMaterialInterface* X = M; X; )
		{
			const FString Nm = X->GetName();
			if (Nm.Contains(TEXT("Face_Skin"), ESearchCase::IgnoreCase) || Nm.Contains(TEXT("Head_Baked"), ESearchCase::IgnoreCase)) return true;
			UMaterialInstance* MI = Cast<UMaterialInstance>(X); X = MI ? MI->Parent.Get() : nullptr;
		}
	return false;
}
static UMaterialInterface* PTFaceSkinMat(USkeletalMeshComponent* Face)
{
	if (!Face) return nullptr; const TArray<FName> N = Face->GetMaterialSlotNames();
	for (int32 i = 0; i < Face->GetNumMaterials(); ++i) if (PTIsFaceSkinSlot(Face, i, N)) return Face->GetMaterial(i);
	return nullptr;
}
static int32 GPTSeamNoAO = 1; static FAutoConsoleVariableRef CVSeamNoAO(TEXT("pt.seam.noao"), GPTSeamNoAO, TEXT("seam: Material AO off on face and body skin, body bent normal = body normal"));
static bool PTMatchBodySkin(USkeletalMeshComponent* Body, USkeletalMeshComponent* Face, USkeletalMesh* OwnBody, const FString& FaceDirOverride = FString())
{
	bool bFaceOv = false;
	if (!Body) return false; Body->EmptyOverrideMaterials();
	if (!GPTSkinMatch) return false;
	UMaterialInterface* FM = PTFaceSkinMat(Face); if (!FM) return false;
	if (GPTCollarBlend && Face->GetSkeletalMeshAsset()) // S31c: face BaseColor with the collar band blended into the body bake (keira\s31c\s31c_collarbake.py), when one exists for this face
	{
		const FString Dir = FaceDirOverride.IsEmpty() ? FPackageName::GetLongPackagePath(Face->GetSkeletalMeshAsset()->GetPathName()) : FaceDirOverride; // .../Face
		if (UTexture* BT = LoadObject<UTexture>(nullptr, *(Dir + TEXT("/Baked/s31d_T_Head_LOD1_BC_blend.s31d_T_Head_LOD1_BC_blend")), nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			const TArray<FName> SN = Face->GetMaterialSlotNames();
			for (int32 i = 0; i < Face->GetNumMaterials(); ++i) if (PTIsFaceSkinSlot(Face, i, SN)) if (UMaterialInstanceDynamic* FD = Face->CreateDynamicMaterialInstance(i)) { FD->SetTextureParameterValue(TEXT("Basecolor Baked VT"), BT); for (const TCHAR* K : { TEXT("SRMF"), TEXT("N") }) if (UTexture* KT = LoadObject<UTexture>(nullptr, *FString::Printf(TEXT("%s/Baked/s31d_T_Head_LOD1_%s_blend.s31d_T_Head_LOD1_%s_blend"), *Dir, K, K), nullptr, LOAD_NoWarn | LOAD_Quiet)) FD->SetTextureParameterValue(FName(*FString::Printf(TEXT("%s Baked VT"), FCString::Strcmp(K, TEXT("N")) == 0 ? TEXT("Normal") : K)), KT); } // S31c: roughness/specular and a flattened normal at the collar too
			for (int32 i = 0; i < Face->GetNumMaterials(); ++i) if (PTIsFaceSkinSlot(Face, i, SN)) if (UTexture* ST = LoadObject<UTexture>(nullptr, *(Dir + TEXT("/Baked/s31e_T_Head_LOD1_Scatter_blend.s31e_T_Head_LOD1_Scatter_blend")), nullptr, LOAD_NoWarn | LOAD_Quiet)) if (UMaterialInstanceDynamic* FD = Face->CreateDynamicMaterialInstance(i)) FD->SetTextureParameterValue(TEXT("Scatter Baked VT"), ST); // S31e: scatter (SSS) blended at the collar too
			bFaceOv = true; // the caller marks bFaceAged so the next Apply drops these face instances
			FM = PTFaceSkinMat(Face);
		}
	}
	UMaterialInstanceDynamic* BM = nullptr;
	if (GPTBodyFaceParent) // S31e: the body MI had different static switches from the face MI (Micro Skin Details on, Bent Normal / Material AO / Animated Maps off) -> a shading step at the collar. Build the body instance on the FACE material and give it the body's own textures.
	{
		UMaterialInterface* OM0 = Body->GetMaterial(0);
		UMaterialInterface* FP = FM; if (UMaterialInstanceDynamic* FMD = Cast<UMaterialInstanceDynamic>(FM)) if (FMD->Parent) FP = FMD->Parent;
		if (OM0 && FP && (BM = UMaterialInstanceDynamic::Create(FP, Body)) != nullptr)
		{
			for (const TCHAR* N : { TEXT("Basecolor Baked VT"), TEXT("Normal Baked VT"), TEXT("SRMF Baked VT"), TEXT("Scatter Baked VT"), TEXT("Basecolor Animated Delta cm1"), TEXT("Basecolor Animated Delta cm2"), TEXT("Basecolor Animated Delta cm3"), TEXT("Normal Animated Delta wm1"), TEXT("Normal Animated Delta wm2"), TEXT("Normal Animated Delta wm3") })
			{ UTexture* T = nullptr; if (OM0->GetTextureParameterValue(FHashedMaterialParameterInfo(N), T) && T) BM->SetTextureParameterValue(N, T); }
			Body->SetMaterial(0, BM);
		}
	}
	if (!BM) BM = Body->CreateDynamicMaterialInstance(0); if (!BM) return bFaceOv;
	static const TCHAR* Sc[] = { TEXT("Micro Skin Tiling"), TEXT("Micro Skin Normal Strength"), TEXT("Micro Skin Roughess"), TEXT("Micro Skin Cavity Specular Multiply"), TEXT("Micro MaskA Strength"), TEXT("Micro MaskB Strength"), TEXT("Micro MaskC Strength"), TEXT("Micro MaskD Strength"),
		TEXT("Basecolor Global Hue Post-Bake"), TEXT("Basecolor Global Value Post-Bake"), TEXT("Basecolor Global Saturation Post-Bake"), TEXT("Scatter Distance Global Offset Post-Bake"), TEXT("Scatter Distance Global Multiply Post-Bake"), TEXT("Specular Global Offset Post-Bake"), TEXT("Specular Global Multiply Post-Bake"),
		TEXT("Roughness Global Offset Post-Bake"), TEXT("Roughness Global Multiply Post-Bake"), TEXT("Normal Global Strength Post-Bake"), TEXT("Fake SSS Strength"), TEXT("Fake Spec Attenuation"), TEXT("Spec Adjust"), TEXT("Roughness Adjust"), TEXT("BaseColorAdjust"), TEXT("Fake AO Saturation"), TEXT("Fake AO Strength"), TEXT("Material AO Power"), TEXT("Normal Flatten") };
	for (const TCHAR* N : Sc) { float V = 0.f; if (FM->GetScalarParameterValue(FHashedMaterialParameterInfo(N), V)) BM->SetScalarParameterValue(N, V); }
	static const TCHAR* Vc[] = { TEXT("Basecolor Global Multiply Post-Bake"), TEXT("Scatter Color Global Multiply (PT) Post-Bake"), TEXT("Basecolor Concavity Color Multiply"), TEXT("Basecolor Convexity Color Multiply") };
	for (const TCHAR* N : Vc) { FLinearColor C; if (FM->GetVectorParameterValue(FHashedMaterialParameterInfo(N), C)) BM->SetVectorParameterValue(N, C); }
	static const TCHAR* Tx[] = { TEXT("Micro Skin Details Normal"), TEXT("Micro Skin Details Cavity"), TEXT("Micro Skin Details Mask") };
	for (const TCHAR* N : Tx) { UTexture* T = nullptr; if (FM->GetTextureParameterValue(FHashedMaterialParameterInfo(N), T) && T) BM->SetTextureParameterValue(N, T); }
	if (OwnBody && GPTSkinMatch >= 2 && OwnBody->GetMaterials().Num()) if (UMaterialInterface* OM = OwnBody->GetMaterials()[0].MaterialInterface) // borrowed (flat) body: wear this person's own body skin textures (MetaHuman bodies share one UV layout)
		for (const TCHAR* N : { TEXT("Basecolor Baked VT"), TEXT("Scatter Baked VT") }) { UTexture* T = nullptr; if (OM->GetTextureParameterValue(FHashedMaterialParameterInfo(N), T) && T) BM->SetTextureParameterValue(N, T); }
	if (GPTCollarBlend && Body->GetSkeletalMeshAsset())
	{
		FString BDir = FPackageName::GetLongPackagePath(Body->GetSkeletalMeshAsset()->GetPathName());
		if (BDir.Contains(TEXT("/Kid/Body"))) { FString X = Body->GetSkeletalMeshAsset()->GetName(); X.RemoveFromStart(TEXT("SKM_Kid_")); X.RemoveFromEnd(TEXT("_Body")); BDir = FString::Printf(TEXT("/Game/PrimalTribes/People/Built/MH_%s/MH_%s/Body"), *X, *X); } // child body (keira\kidbody) lives in Kid/Body: use its source body's collar-blended normal
		if (UTexture* NT = LoadObject<UTexture>(nullptr, *(BDir + TEXT("/Baked/s31e_T_Body_N_blend.s31e_T_Body_N_blend")), nullptr, LOAD_NoWarn | LOAD_Quiet)) BM->SetTextureParameterValue(TEXT("Normal Baked VT"), NT);
	} // S31e: body normal flattened toward neutral within 4 cm of the face collar (matches the flattened face edge)
	if (!GPTBodyFaceParent) // 19 Dec: MI_Body_Baked_VT has Use Micro Skin Details = true while MI_Face_Skin_Baked_LOD1_VT has it false; neutralize body micro-detail so shading matches across the clavicle seam
	{
		BM->SetScalarParameterValue(TEXT("Micro Skin Normal Strength"), 0.f);
		BM->SetScalarParameterValue(TEXT("Micro Skin Cavity Specular Multiply"), 1.f);
		BM->SetScalarParameterValue(TEXT("Micro MaskA Strength"), 0.f);
		BM->SetScalarParameterValue(TEXT("Micro MaskD Strength"), 0.f);
	}
	if (GPTSeamNoAO) // seam: turn Material AO off on face (and body if on face parent) so T_MH_BentNormal_AO does not darken the face side of the clavicle seam
	{
		BM->SetScalarParameterValue(TEXT("Material AO Power"), 0.f);
		const TArray<FName> SN = Face->GetMaterialSlotNames();
		for (int32 i = 0; i < Face->GetNumMaterials(); ++i) if (PTIsFaceSkinSlot(Face, i, SN)) if (UMaterialInstanceDynamic* FD = Face->CreateDynamicMaterialInstance(i)) FD->SetScalarParameterValue(TEXT("Material AO Power"), 0.f);
		bFaceOv = true;
	}
	PTBodyTone(Body, FM);
	if (!FMath::IsNearlyEqual(GPTSkinBodyVal, 1.f)) { float V = 1.f; FM->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("Basecolor Global Value Post-Bake")), V); BM->SetScalarParameterValue(TEXT("Basecolor Global Value Post-Bake"), V * GPTSkinBodyVal); }
	return bFaceOv;
}

int32 GPTHairRebinds = 0;
static int32 GPTHairOverride = 0; static FAutoConsoleVariableRef CVHairOvr(TEXT("pt.hair.override"), GPTHairOverride, TEXT("17 Dec: 1 = use our hair physics setup (head-bone local space), 0 = the groom asset's own"));
static float GPTHairLinVel = 0.f, GPTHairAngVel = 0.1f;
static int32 GPTHairShortStiff = 1; static FAutoConsoleVariableRef CVHairShortStiff(TEXT("pt.hair.shortstiff"), GPTHairShortStiff, TEXT("18 Dec: 1 = short hair (Hair_S_*) simulates with stiff, well damped constraints so the cap stays seated on a moving head; 0 = the groom asset's own constraints"));
static float GPTShortBend = 1.0f, GPTShortBendDamp = 0.3f, GPTShortStretch = 10.f, GPTShortStretchDamp = 0.3f;
static FAutoConsoleVariableRef CVShortBend(TEXT("pt.hair.shortbend"), GPTShortBend, TEXT("short hair bend stiffness (GPa) when pt.hair.shortstiff=1"));
static FAutoConsoleVariableRef CVShortBendD(TEXT("pt.hair.shortbenddamp"), GPTShortBendDamp, TEXT("short hair bend damping 0..1"));
static FAutoConsoleVariableRef CVShortStretch(TEXT("pt.hair.shortstretch"), GPTShortStretch, TEXT("short hair stretch stiffness (GPa)"));
static FAutoConsoleVariableRef CVShortStretchD(TEXT("pt.hair.shortstretchdamp"), GPTShortStretchDamp, TEXT("short hair stretch damping 0..1"));
static void PTHairPhysicsFor(UGroomComponent* G, const UGroomAsset* GA = nullptr) // 19 Dec (Gideon: hair physics stays ON, locked to scalp): use each MetaHuman GroomAsset's authored AngularSprings physics (bOverrideSettings=false) in head-bone local space so short/medium/long hair never blows off or detaches from the skull
{
	if (!G) return; const UGroomAsset* A = GA ? GA : G->GroomAsset.Get(); if (!A) return;
	FHairSimulationSetup& SS = G->SimulationSettings.SimulationSetup;
	SS.bLocalSimulation = true; SS.LocalBone = TEXT("head");
	SS.LinearVelocityScale = 0.05f; SS.AngularVelocityScale = 0.15f; SS.TeleportDistance = 50.f;
	G->SimulationSettings.SolverSettings.bEnableSimulation = true;
	G->SimulationSettings.bOverrideSettings = false;
}
static void PTHairSyncNiagaraPrereq(UGroomComponent* G, USceneComponent* FaceComp) // ensure Niagara hair solver ticks strictly after Face updates its bone transforms
{
	if (!G || !FaceComp) return;
	for (int32 g = 0; UNiagaraComponent* NC = G->GetNiagaraComponent(g); ++g)
		NC->AddTickPrerequisiteComponent(FaceComp);
}
static void PTHairMaterialFor(UGroomComponent* G, float Mel, float Red, bool bElder = false) // 19 Dec: natural matte-satin prehistoric hair shading (fixes glowing neon-white backlit hair)
{
	if (!G) return;
	const float M = bElder ? FMath::Max(Mel, 0.52f) : FMath::Max(Mel, 0.56f);
	G->SetScalarParameterValueOnMaterials("hairMelanin", M);
	G->SetScalarParameterValueOnMaterials("hairRedness", bElder ? 0.02f : Red);
	G->SetScalarParameterValueOnMaterials("Ombre", 0.f);
	G->SetScalarParameterValueOnMaterials("Highlights", 0.f);
	G->SetScalarParameterValueOnMaterials("OmbreMelanin", M);
	G->SetScalarParameterValueOnMaterials("HighlightsMelanin", M);
	G->SetScalarParameterValueOnMaterials("HairRoughness", 0.62f);
	G->SetScalarParameterValueOnMaterials("Spec0", 0.20f);
	G->SetScalarParameterValueOnMaterials("Spec1", 0.12f);
	G->SetScalarParameterValueOnMaterials("SpecEdge", 0.10f);
	G->SetScalarParameterValueOnMaterials("SpecFront", 0.18f);
	G->SetScalarParameterValueOnMaterials("TRTIntensity", 0.02f);
	G->SetScalarParameterValueOnMaterials("RIntensity", 0.08f);
	G->SetScalarParameterValueOnMaterials("LightAmount", 0.25f);
	G->SetScalarParameterValueOnMaterials("Desat", bElder ? 0.85f : 0.14f);
}
static FAutoConsoleVariableRef CVHairLin(TEXT("pt.hair.linvel"), GPTHairLinVel, TEXT("17 Dec: share of the body's walking/running speed fed into the hair physics (was 0.08: hair blew off the head when running); set before people spawn")), CVHairAng(TEXT("pt.hair.angvel"), GPTHairAngVel, TEXT("17 Dec: share of head turns fed into the hair physics (was 0.6)"));
static int32 GPTClothShag = 0; static FAutoConsoleVariableRef CVPTClothShag(TEXT("pt.cloth.shag"), GPTClothShag, TEXT("S32: show the garments' spiky shag card strips (0 = hidden, soft fur only)"));
static float GPTClothDark = 0.8f; static FAutoConsoleVariableRef CVPTClothDark(TEXT("pt.cloth.dark"), GPTClothDark, TEXT("S32: darkening of mild vests / cold furs (was 0.55, read as black)"));
static int32 GPTHairStable = 1; static FAutoConsoleVariableRef CVHairStable(TEXT("pt.hair.stable"), GPTHairStable, TEXT("S32: stable rasterization on every groom: strands stay >= 1 pixel wide, so scalp hair does not thin away at RTS distance (bald head with the ponytail left behind)"));
float GPTHairRoot = 1.8f; static FAutoConsoleVariableRef CVHairRoot(TEXT("pt.hair.root"), GPTHairRoot, TEXT("hair strand thickness at the root (1 = groom default); thicker roots hide the scalp at the parting"));
float GPTGuardSpearZ = 25.f; static FAutoConsoleVariableRef CVGuardSpearZ(TEXT("pt.guard.spearz"), GPTGuardSpearZ, TEXT("guard spear: shaft centre above the hand"));
const FPTPersonLook* UPTPeopleLooks::Pick(ETribe Tribe, bool bFemale, uint32 Seed) const
{
	TArray<const FPTPersonLook*> C;
	for (const FPTPersonLook& L : Looks) if (L.Tribe == Tribe && L.bFemale == bFemale) C.Add(&L);
	if (!C.Num()) for (const FPTPersonLook& L : Looks) if (L.bFemale == bFemale) C.Add(&L);
	if (!C.Num()) return nullptr;
	return C[Seed % C.Num()];
}

APTPerson::APTPerson()
{
	PrimaryActorTick.bCanEverTick = false;
	Body = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Body"));
	RootComponent = Body;
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetAnimationMode(EAnimationMode::AnimationBlueprint); Body->SetAnimInstanceClass(UPTPersonAnim::StaticClass()); // native anim: loops the clip + child body proportions
	Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
	Face = MakeSlot(TEXT("Face")); Torso = MakeSlot(TEXT("Torso")); Legs = MakeSlot(TEXT("Legs"));
	Feet = MakeSlot(TEXT("Feet")); Acc = MakeSlot(TEXT("Acc")); Acc2 = MakeSlot(TEXT("Acc2"));
	Hair = CreateDefaultSubobject<UGroomComponent>(TEXT("Hair")); Hair->SetupAttachment(Face); Hair->AddTickPrerequisiteComponent(Face);
	Beard = CreateDefaultSubobject<UGroomComponent>(TEXT("Beard")); Beard->SetupAttachment(Face); Beard->AddTickPrerequisiteComponent(Face);
	Brows = CreateDefaultSubobject<UGroomComponent>(TEXT("Brows")); Brows->SetupAttachment(Face); Brows->AddTickPrerequisiteComponent(Face);
	// hair physics stays on, but simulated in the character's own space: the default feeds 100% of the walking speed into the
	// strands as inertia, so the hair trailed behind the head while walking and caught up when they stopped. Keep a little of
	// it (a slight swing when they set off) and most of the head turns; the bob/sway of the walk cycle itself still moves it.
	for (UGroomComponent* G : { Hair.Get(), Beard.Get(), Brows.Get() })
	{
		FHairSimulationSetup& SS = G->SimulationSettings.SimulationSetup;
		SS.bLocalSimulation = true; SS.LinearVelocityScale = GPTHairLinVel; SS.AngularVelocityScale = GPTHairAngVel; SS.LocalBone = TEXT("head"); SS.TeleportDistance = 60.f; // 17 Dec: simulate relative to the head bone, not the root - a forward-leaning runner left the hair hanging where the head used to be.: running blew the whole hair off the back of the head (0.08 of the run speed): walking/running now feeds nothing in, head turns still swing it
			G->SimulationSettings.bOverrideSettings = GPTHairOverride != 0; // 17 Dec: 0 = the groom's own stiffness/gravity (the engine defaults made long hair stick out sideways); the setup above applies either way
			if (G != Hair.Get()) { G->SimulationSettings.bOverrideSettings = true; G->SimulationSettings.SolverSettings.bEnableSimulation = false; } // brows and beards: no physics (they never swing, and they lagged off the face) // pooled people jump to new spots: reset instead of whipping
	}
	// Socketed parts start on Body with no socket: Body has no mesh yet, and asking an empty Body for hand/spine sockets logged
	// "GetSocketInfoByName ... No SkeletalMesh" for every pooled person. AttachPartsToSockets() moves them once Body has its mesh.
	Tool = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Tool")); Tool->SetupAttachment(Body); Tool->SetCollisionEnabled(ECollisionEnabled::NoCollision); Tool->SetVisibility(false); Tool->SetCastShadow(true);
	Tool2 = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Tool2")); Tool2->SetupAttachment(Body); Tool2->SetCollisionEnabled(ECollisionEnabled::NoCollision); Tool2->SetVisibility(false); Tool2->SetCastShadow(true);
	Weapon = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Weapon")); Weapon->SetupAttachment(Body); Weapon->SetCollisionEnabled(ECollisionEnabled::NoCollision); Weapon->SetVisibility(false);
	Bundle = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Bundle")); Bundle->SetupAttachment(Body); Bundle->SetCollisionEnabled(ECollisionEnabled::NoCollision); Bundle->SetVisibility(false);
	BundleSK = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("BundleSK")); BundleSK->SetupAttachment(Body); BundleSK->SetCollisionEnabled(ECollisionEnabled::NoCollision); BundleSK->SetVisibility(false); BundleSK->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	Quiver = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Quiver")); Quiver->SetupAttachment(Body); Quiver->SetCollisionEnabled(ECollisionEnabled::NoCollision); Quiver->SetVisibility(false);
	BowMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("BowMesh")); BowMesh->SetupAttachment(Body); BowMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision); BowMesh->SetVisibility(false);
}

// Moves each socketed part onto its default socket, once Body has a mesh that carries it.
// Parts already on a socket are left alone: PTSetProp picks the hand for held tools.
static void PTAttachPartToSocket(USkeletalMeshComponent* Body, USceneComponent* Part, const TCHAR* Socket)
{
	const FName S(Socket);
	if (!Body || !Part || !Body->GetSkeletalMeshAsset() || !Part->GetAttachSocketName().IsNone() || !Body->DoesSocketExist(S)) return;
	Part->AttachToComponent(Body, FAttachmentTransformRules::KeepRelativeTransform, S);
}
static void PTAttachPartsToSockets(USkeletalMeshComponent* Body, USceneComponent* Tool, USceneComponent* Tool2, USceneComponent* Weapon, USceneComponent* Bundle, USceneComponent* Quiver, USceneComponent* BowMesh)
{
	PTAttachPartToSocket(Body, Tool, TEXT("hand_r")); PTAttachPartToSocket(Body, Tool2, TEXT("hand_l")); PTAttachPartToSocket(Body, Weapon, TEXT("hand_r"));
	PTAttachPartToSocket(Body, Bundle, TEXT("spine_03")); PTAttachPartToSocket(Body, Quiver, TEXT("spine_04")); PTAttachPartToSocket(Body, BowMesh, TEXT("hand_l"));
}

USkeletalMeshComponent* APTPerson::MakeSlot(const TCHAR* Name)
{
	USkeletalMeshComponent* S = CreateDefaultSubobject<USkeletalMeshComponent>(Name);
	S->SetupAttachment(Body);
	S->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	S->SetLeaderPoseComponent(Body);
	return S;
}

static void SetMesh(USkeletalMeshComponent* C, const TSoftObjectPtr<USkeletalMesh>& M, USkeletalMeshComponent* Leader)
{
	USkeletalMesh* Mesh = M.IsNull() ? nullptr : M.LoadSynchronous();
	C->EmptyOverrideMaterials(); // SetXParameterValueOnMaterials leaves per-slot dynamic materials behind; without this a new outfit inherited the previous outfit's materials (cream dress, tan 'nude' woman)
	C->SetSkeletalMesh(Mesh);
	C->SetVisibility(Mesh != nullptr);
	if (Mesh) C->SetLeaderPoseComponent(Leader);
}

static float GPTKidForce = -1.f;
static FAutoConsoleVariableRef CVarPTKidForce(TEXT("pt.kidage"), GPTKidForce, TEXT("debug: force every child's age fraction (0..1) for the body-proportion anim; -1 = real age"));
void APTPerson::EnsureAnim()
{
	if (Body->GetAnimationMode() != EAnimationMode::AnimationBlueprint || Body->GetAnimClass() != UPTPersonAnim::StaticClass())
	{
		Body->SetAnimationMode(EAnimationMode::AnimationBlueprint); Body->SetAnimInstanceClass(UPTPersonAnim::StaticClass());
	}
}
void APTPerson::PTPlay(UAnimSequence* A)
{
	PendingSeq = A; EnsureAnim(); PushShape();
}
void APTPerson::PTRate(float R)
{
	PendingRate = R; if (UPTPersonAnim* PA = Cast<UPTPersonAnim>(Body->GetAnimInstance())) PA->Rate = R;
}
void APTPerson::SetCondition(float Preg, int32 Stump) { Preg = FMath::RoundToFloat(Preg * 20.f) / 20.f; if (Preg != KPreg || Stump != KStump) { KPreg = Preg; KStump = Stump; ApplyPregMesh(Preg); PushShape(); } }
void APTPerson::PushShape()
{
	if (UPTPersonAnim* PA = Cast<UPTPersonAnim>(Body->GetAnimInstance())) { if (PendingSeq) PA->Seq = PendingSeq; PA->Rate = PendingRate; PA->HeadS = KHead * THead; PA->SpineS = KSpine; PA->ArmS = KArm * TArm; PA->LegS = KLeg * TLeg; PA->FootS = TFoot * KFoot; PA->Girth = KGirth * KKidSlim * KElderSlim; PA->ShoulderW = KShoulder * KKidSlim * KKidSlim; PA->HandS = KHand; PA->HipW = KHip; PA->BellyS = KBelly; PA->LimbSlim = KLimb; PA->NeckS = KNeck * TNeck; PA->TorsoW = KTorsoW; PA->NeckW = KNeckW; PA->Preg = bPregMesh ? 0.f : KPreg; PA->Stump = KStump; PA->Soft = KSoft; }
}
static int32 GPTKidHair = 1; static FAutoConsoleVariableRef CVKidHair(TEXT("pt.kidhair"), GPTKidHair, TEXT("S18: children use a child hairstyle bound to their face (1) or the adult look's hair (0)"));
static float GPTKidSkinSoft = 1.f; static FAutoConsoleVariableRef CVKidSkinSoft(TEXT("pt.kid.skinsoft"), GPTKidSkinSoft, TEXT("child body: soften the adult muscle normal map (0 off)"));
static float GPTKidFaceGain = 1.0f; static FAutoConsoleVariableRef CVKidFaceGain(TEXT("pt.face.gain"), GPTKidFaceGain, TEXT("S18: child face strength = gain * (1 - age fraction)"));
static int32 GPTDenKidSapFace = 0; static FAutoConsoleVariableRef CVDenKidSapFace(TEXT("pt.denkid.sapface"), GPTDenKidSapFace, TEXT("S31: default off (Sapiens face on a Denisovan body left a collar line). S24: Denisovan children wear a Sapiens child face (Denisovan body, outfit, skin tint and hair colour kept)"));
static float GPTNeckNea = 1.18f; static FAutoConsoleVariableRef CVNeckNea(TEXT("pt.neck.nea"), GPTNeckNea, TEXT("S31b: Neanderthal neck length factor (neck_01/02/head offsets)"));
static float GPTDenKidFace = 1.0f; /* was 1.85: overdriven morph = beak nose, pursed mouth */ /* demo: younger Denisovan kid faces (was 1.6) */ static FAutoConsoleVariableRef CVDenKidFace(TEXT("pt.denkid.morph"), GPTDenKidFace, TEXT("S31b: Denisovan kids' ChildFace2 factor on top of the heavy factor (was 1.25); the morph is masked above mid-neck"));
static float GPTDenKidFaceJ = 1.0f; /* was 1.5: beak noses */ /* demo: was 1.35 */ static FAutoConsoleVariableRef CVDenKidFaceJ(TEXT("pt.denkid.face"), GPTDenKidFaceJ, TEXT("S31b: Denisovan kids' child facial-joint strength factor (jaw/nose/eyes/cheeks)"));
static float GPTChildMorphHeavy = 1.0f; /* was 1.6: overdriven morph = beak nose, pursed mouth */ static FAutoConsoleVariableRef CVChildMorphHeavy(TEXT("pt.childmorph.heavy"), GPTChildMorphHeavy, TEXT("S22: extra ChildFace weight for Neanderthal / Denisovan kids (heavy adult faces)"));
static float GPTChildMorphW = 1.f; static FAutoConsoleVariableRef CVChildMorphW(TEXT("pt.childmorph"), GPTChildMorphW, TEXT("S21: ChildFace morph strength (0 off)"));
static int32 GPTKidFaceMesh = 0; static FAutoConsoleVariableRef CVKidFaceMesh(TEXT("pt.kidfacemesh"), GPTKidFaceMesh, TEXT("S20: children use the morphed child face mesh"));
static int32 GPTHideBraidBand = 1; static FAutoConsoleVariableRef CVHideBraid(TEXT("pt.hidebraidband"), GPTHideBraidBand, TEXT("S19: hide the braid section of the Sapiens women necklace (band across the eyes)"));
static float GPTElderWrinkle = 1.0f; /* demo: was 1.f */ static FAutoConsoleVariableRef CVElderWr(TEXT("pt.elder.wrinkle"), GPTElderWrinkle, TEXT("S31: elder wrinkle-map strength"));
static float GPTElderMicro = 3.f; static FAutoConsoleVariableRef CVElderMicro(TEXT("pt.elder.micro"), GPTElderMicro, TEXT("S31: elder micro skin normal strength"));
static float GPTElderMel = 0.06f; static FAutoConsoleVariableRef CVElderMel(TEXT("pt.elder.melanin"), GPTElderMel, TEXT("S28: elder hair melanin (0 white .. 1 black)"));
static int32 GPTHairSimLOD = -1; static FAutoConsoleVariableRef CVHairSimLOD(TEXT("pt.hair.simlod"), GPTHairSimLOD, TEXT("17 Dec perf: hair physics runs up to this crowd LOD (0 = within 20 m, 1 = within 45 m, -1 = everyone, -2 = no one: test)"));
static int32 GPTCrowdLOD = 1; static FAutoConsoleVariableRef CVCrowdLOD(TEXT("pt.crowdlod"), GPTCrowdLOD, TEXT("perf: 1 = people further from the camera use lower mesh LODs (face, body and clothes together)"));
void APTPerson::SetCrowdLOD(int32 L)
{
	if (!GPTCrowdLOD) L = 0; if (L == CrowdLOD) return; CrowdLOD = L;
	const int32 F = L + 1; // forced LOD index is LOD + 1
	if (Face) Face->SetForcedLOD(1); /* S32: the hair groom is bound to face LOD0: a lower face LOD left the hair floating behind a bald head at some zooms */ if (Body) Body->SetForcedLOD(L == 0 ? GPTSeamBodyLOD : F);
	TArray<USceneComponent*> Ch; if (Body) Body->GetChildrenComponents(false, Ch);
	for (USceneComponent* K : Ch) if (USkinnedMeshComponent* S = Cast<USkinnedMeshComponent>(K)) if (S != Face) S->SetForcedLOD(L == 0 ? 0 : F);
	/* 17 Dec perf: the hair physics solver (Niagara, ~6 ms GPU for a camp) only runs for people near the camera; further out the hair keeps its last shape */
	if (Hair) { const bool bSim = GPTHairSimLOD == -1 || (GPTHairSimLOD >= 0 && L <= GPTHairSimLOD); bool bUnpaused = false; for (int32 g = 0; UNiagaraComponent* NC = Hair->GetNiagaraComponent(g); ++g) { if (Face) NC->AddTickPrerequisiteComponent(Face); if (bSim && NC->IsPaused()) bUnpaused = true; NC->SetPaused(!bSim); } if (bUnpaused) Hair->ResetSimulation(); }
}
void APTPerson::SetWear(float W) // demo: clothes get dirty and worn with use; the ecosystem renews them every few weeks
{
	W = FMath::RoundToFloat(FMath::Clamp(W, 0.f, 0.8f) * 20.f) / 20.f; KWear = W;
	if (FMath::IsNearlyEqual(W, KWearApplied)) return; KWearApplied = W;
	for (USkeletalMeshComponent* S : { Torso.Get(), Legs.Get(), Feet.Get() }) if (S) S->SetScalarParameterValueOnMaterials("Wear", FMath::Min(1.f, BaseWear + W));
}
static float GPTElderSat = -0.15f; static FAutoConsoleVariableRef CVElderSat(TEXT("pt.elder.sat"), GPTElderSat, TEXT("demo: elder skin saturation offset"));
static float GPTElderNorm = 1.7f; static FAutoConsoleVariableRef CVElderNorm(TEXT("pt.elder.norm"), GPTElderNorm, TEXT("demo: elder face normal strength"));
void APTPerson::SetElder(bool bOn)
{
	if (bOn == bElderLook) return; bElderLook = bOn; KElderSlim = bOn ? 0.9f : 1.f;
	if (bOn) { YoungMel = HairMel; YoungRed = HairRed; HairMel = GPTElderMel; HairRed = 0.02f; } else { HairMel = YoungMel; HairRed = YoungRed; } // HairMel is what every groom rebind uses
	const float M = HairMel, Rd = HairRed;
	for (UGroomComponent* G : { Hair.Get(), Beard.Get(), Brows.Get() }) if (G) { PTHairMaterialFor(G, M, Rd, bOn); G->SetScalarParameterValueOnMaterials("hairWhiteness", bOn ? 1.f : 0.f); G->SetScalarParameterValueOnMaterials("Greyness", bOn ? 1.f : 0.f); }
	if (Face && bOn) // S31: aged skin on the MetaHuman face material - its own wrinkle-map masks held on (forehead, frown, crow's feet, nasolabial, lip and neck lines), deeper micro detail, rougher, paler and less saturated skin
	{
		static const TCHAR* WM[] = { TEXT("head_wm1_normal_head_wm1_browsRaiseInner_L"), TEXT("head_wm1_normal_head_wm1_browsRaiseInner_R"), TEXT("head_wm1_normal_head_wm1_browsRaiseOuter_L"), TEXT("head_wm1_normal_head_wm1_browsRaiseOuter_R"),
			TEXT("head_wm1_normal_head_wm1_squintInner_L"), TEXT("head_wm1_normal_head_wm1_squintInner_R"), TEXT("head_wm1_normal_head_wm1_chinRaise_L"), TEXT("head_wm1_normal_head_wm1_chinRaise_R"),
			TEXT("head_wm1_normal_head_wm13_lips_UL"), TEXT("head_wm1_normal_head_wm13_lips_UR"), TEXT("head_wm1_normal_head_wm13_lips_DL"), TEXT("head_wm1_normal_head_wm13_lips_DR"),
			TEXT("head_wm2_normal_head_wm2_browsLateral_L"), TEXT("head_wm2_normal_head_wm2_browsLateral_R"), TEXT("head_wm2_normal_head_wm2_neckStretch_L"), TEXT("head_wm2_normal_head_wm2_neckStretch_R"),
			TEXT("head_wm3_normal_head_wm3_cheekRaiseOuter_L"), TEXT("head_wm3_normal_head_wm3_cheekRaiseOuter_R"), TEXT("head_wm3_normal_head_wm3_smile_L"), TEXT("head_wm3_normal_head_wm3_smile_R"), TEXT("head_wm2_normal_head_wm2_noseWrinkler_L"), TEXT("head_wm2_normal_head_wm2_noseWrinkler_R"), TEXT("head_wm2_normal_head_wm2_mouthStretch_L"), TEXT("head_wm2_normal_head_wm2_mouthStretch_R"), TEXT("head_wm3_normal_head_wm3_cheekRaiseInner_L"), TEXT("head_wm3_normal_head_wm3_cheekRaiseInner_R"), TEXT("head_wm2_normal_head_wm2_browsDown_L"), TEXT("head_wm2_normal_head_wm2_browsDown_R") }; // demo: + nasolabial, nose and frown lines
		for (const TCHAR* N : WM) Face->SetScalarParameterValueOnMaterials(N, GPTElderWrinkle);
		Face->SetScalarParameterValueOnMaterials(TEXT("Micro Skin Normal Strength"), GPTElderMicro);
		Face->SetScalarParameterValueOnMaterials(TEXT("Normal Global Strength Post-Bake"), 1.6f);
		Face->SetScalarParameterValueOnMaterials(TEXT("Roughness Global Offset Post-Bake"), 0.08f);
		if (Body) { Body->SetScalarParameterValueOnMaterials(TEXT("Micro Skin Normal Strength"), GPTElderMicro); Body->SetScalarParameterValueOnMaterials(TEXT("Normal Global Strength Post-Bake"), 1.6f); Body->SetScalarParameterValueOnMaterials(TEXT("Roughness Global Offset Post-Bake"), 0.08f); } // S31b: body ages with the face (no tone/roughness step at the collar)
		if (Face->GetSkeletalMeshAsset()) // demo: aged face textures (keira\demo\elder: forehead, frown, crow's feet, under-eye, nasolabial, marionette, lip and neck lines + age spots baked into this head's normal/basecolor)
		{
			const FString Dir = FPackageName::GetLongPackagePath(Face->GetSkeletalMeshAsset()->GetPathName());
			UTexture* EN = LoadObject<UTexture>(nullptr, *(Dir + TEXT("/Baked/pt_elder_T_Head_N.pt_elder_T_Head_N")), nullptr, LOAD_NoWarn | LOAD_Quiet);
			UTexture* EB = LoadObject<UTexture>(nullptr, *(Dir + TEXT("/Baked/pt_elder_T_Head_BC.pt_elder_T_Head_BC")), nullptr, LOAD_NoWarn | LOAD_Quiet);
			const TArray<FName> SN = Face->GetMaterialSlotNames();
			if (EN || EB) for (int32 k = 0; k < SN.Num(); ++k) if (SN[k].ToString().Contains(TEXT("head"), ESearchCase::IgnoreCase)) if (UMaterialInstanceDynamic* FD = Face->CreateDynamicMaterialInstance(k))
			{ if (EN) FD->SetTextureParameterValue(TEXT("Normal Baked VT"), EN); if (EB) FD->SetTextureParameterValue(TEXT("Basecolor Baked VT"), EB); FD->SetScalarParameterValue(TEXT("Basecolor Global Saturation Post-Bake"), GPTElderSat); FD->SetScalarParameterValue(TEXT("Normal Global Strength Post-Bake"), GPTElderNorm); }
			if ((EN || EB) && Body) Body->SetScalarParameterValueOnMaterials(TEXT("Basecolor Global Saturation Post-Bake"), GPTElderSat); // skin tones: the elder face is desaturated, so the body must be too (was a pale face on a tan body)
		}
		bFaceAged = true;
	}
	PushShape();
}
int32 GPTBabyProp = 0; /* demo: real baby held by default */ static FAutoConsoleVariableRef CVBabyProp(TEXT("pt.babyprop"), GPTBabyProp, TEXT("S28: mothers carry the hide-bundle prop (1) or nothing - a real baby pawn is held (0)"));
float APTPerson::SetKidShape(float F)
{
	// age fraction F (0 newborn .. 1 adult) -> overall scale S plus relative head / torso / arm / leg factors.
	// toddler ~0.85 m, head ~1/4 of height; child ~1.2 m, head ~1/5.5; young teen ~1.5 m, near-adult proportions
	struct FK { float F, S, L, T, H, A; };
	// S28 rebuild from child proportion charts (maturity ~16 yrs: F .15 = 2.5 y, .31 = 5 y, .62 = 10 y, .88 = 14 y). Adult ref 175 cm: legs (hip height) 90, torso 62, head 23 (1:7.6).
	// height % of adult: newborn 29, 2.5 y 53, 5 y 63, 10 y 79, 14 y 93; head size % of adult 60 / 95 / 92 / 97 / 99; hip height % of height 37 / 42 / 45 / 48 / 50
	// -> head:height 1:3.6 newborn, 1:4.2 at 2.5 y, 1:5.2 at 5, 1:6.2 at 10, 1:7.1 at 14. S = overall, L = leg, T = torso, H = head (absolute = S*H), A = arm.
	static const FK K[] = { {0.f, 0.286f, 0.68f, 0.98f, 1.84f, 0.76f}, {0.15f, 0.515f, 0.80f, 0.98f, 1.48f, 0.83f} /* S31: toddler heads -5 % */, {0.31f, 0.63f, 0.9f, 0.98f, 1.28f, 0.93f}, {0.62f, 0.79f, 0.96f, 0.99f, 1.18f, 0.98f} /* S30: 5-10 y longer, thinner legs and arms */, {0.88f, 0.926f, 0.97f, 1.01f, 1.07f, 0.98f}, {1.f, 1.f, 1.f, 1.f, 1.f, 1.f} };
	if (bKid && GPTKidForce >= 0.f) F = GPTKidForce;
	F = FMath::Clamp(F, 0.f, 1.f); int32 i = 0; while (i < 4 && F > K[i + 1].F) ++i;
	const float t = (F - K[i].F) / FMath::Max(0.001f, K[i + 1].F - K[i].F);
	KLeg = FMath::Lerp(K[i].L, K[i + 1].L, t); KSpine = FMath::Lerp(K[i].T, K[i + 1].T, t); KHead = FMath::Lerp(K[i].H, K[i + 1].H, t); KArm = FMath::Lerp(K[i].A, K[i + 1].A, t);
	if (Face) Face->SetMorphTarget(TEXT("ChildFace"), 0.f); // S31: old baked morph off (lifted the collar ring)
	if (Face) Face->SetMorphTarget(TEXT("ChildFace2"), bKid ? GPTChildMorphW * ((Cur && (FaceTribe == ETribe::Neanderthal || FaceTribe == ETribe::Denisovan)) ? GPTChildMorphHeavy * (FaceTribe == ETribe::Denisovan ? GPTDenKidFace : 1.f) : 1.f) * FMath::Pow(FMath::Clamp((1.f - F) / 0.4f, 0.f, 1.f), 0.7f) : 0.f); // S21: child face morph by age (1 up to ~8 yrs, ~0.8 at 10)
	if (UPTFaceAnim* FA = Face ? Cast<UPTFaceAnim>(Face->GetAnimInstance()) : nullptr) FA->Kid = bKid ? FMath::Clamp(GPTKidFaceGain * (FaceTribe == ETribe::Denisovan ? GPTDenKidFaceJ : 1.f) * (1.f - F), 0.f, 1.f) : 0.f; // S17 child face strength
	KSoft = bKid ? FMath::Clamp((0.9f - F) / 0.5f, 0.f, 1.f) : 0.f; // child body: full softness up to ~10 y, gone by ~14 y
	{ const float NS = FMath::RoundToFloat((1.f - 0.75f * KSoft * GPTKidSkinSoft) * 20.f) / 20.f; if (Body && !FMath::IsNearlyEqual(NS, KSoftApplied)) { KSoftApplied = NS; Body->SetScalarParameterValueOnMaterials(TEXT("Normal Global Strength Post-Bake"), NS); } } // child skin: the adult body normal map draws pecs, abs and veins - soften it
	KKidSlim = bKid ? FMath::Lerp(0.87f, 1.f, FMath::Clamp((F - 0.1f) / 0.9f, 0.f, 1.f) * FMath::Clamp((F - 0.1f) / 0.9f, 0.f, 1.f)) : 1.f; // S15: narrow child shoulders, slim limbs, no adult bulk
	{ // S28: hands/feet smaller, narrow pelvis, slim limbs, toddler belly, short neck; all blend out by ~16 (F 1)
		const float Y = bKid ? FMath::Clamp(1.f - F, 0.f, 1.f) : 0.f; // 1 newborn .. 0 adult
		KHand = 1.f - 0.15f * Y; KFoot = 1.f - 0.1f * Y; KHip = 1.f - 0.15f * Y; KLimb = F < 0.12f ? 1.06f : F < 0.25f ? 0.99f : FMath::Lerp(0.91f, 1.f, FMath::Clamp((F - 0.25f) / 0.75f, 0.f, 1.f)); /* S30: soft toddler limbs, slim 5-10 y limbs (S28 0.84-0.87, S29 1.04 overshot) */ KNeck = 1.f - 0.05f * Y; /* S31: slightly longer toddler necks */ /* S28b: 0.45 hid the neck in the robe collar (bobble-head) */
		KBelly = !bKid ? 1.f : F < 0.22f ? 1.03f : F < 0.35f ? FMath::Lerp(1.03f, 1.f, (F - 0.22f) / 0.13f) /* S31: belly 1.07 -> 1.03 */ : F < 0.62f ? FMath::Lerp(1.f, 0.93f, (F - 0.35f) / 0.27f) : FMath::Lerp(0.93f, 1.f, FMath::Clamp((F - 0.62f) / 0.3f, 0.f, 1.f)); // S30: slight toddler belly only; a visible waist around 10
		if (bStockyKid) KBelly *= F < 0.45f ? 0.84f : 0.9f; /* demo: Denisovan/Neanderthal boys had adult pot bellies (was 0.93 under 0.45) */ // S31: the Neanderthal/Denisovan male body carries a heavy belly - slimmer for their toddlers
		KTorsoW = 1.f + 0.03f * Y; KNeckW = 1.f + 0.13f * Y; // S30: torso near normal width (S29 +14 % read stocky), neck between S28 and S29
	}
	if (UPTPersonAnim* PA = Body ? Cast<UPTPersonAnim>(Body->GetAnimInstance()) : nullptr) PA->bChestPhys = bAdultFemale && !bKid && F >= 0.99f;
	PushShape();
	return FMath::Lerp(K[i].S, K[i + 1].S, t);
}

static int32 GPTKidFaceBody = 1; static FAutoConsoleVariableRef CVKidFaceBody(TEXT("pt.kid.facebody"), GPTKidFaceBody, TEXT("S32: a kid with a borrowed face uses that face's child body (matching collar)"));
static int32 GPTKidBody = 1; static FAutoConsoleVariableRef CVKidBody(TEXT("pt.kid.body"), GPTKidBody, TEXT("children use the smoothed child body mesh (no adult muscle relief)"));
static int32 GPTKidFaceAnim = 1; static FAutoConsoleVariableRef CVKidFaceAnim(TEXT("pt.kidfaceanim"), GPTKidFaceAnim, TEXT("children drive the face from their own anim instance (child facial joints); 0 = follow the body like adults"));
static int32 GPTKidWear = 1; static FAutoConsoleVariableRef CVKidWear(TEXT("pt.kid.wear"), GPTKidWear, TEXT("children wear child garments (knee-length tunic / coat by tier, no adult necklace)"));
static int32 GPTKidSummer = 0; static FAutoConsoleVariableRef CVKidSummer(TEXT("pt.kid.summer"), GPTKidSummer, TEXT("S29: children wear the summer outfit (boys bare-chested skirt, girls skirt + covering top)"));
static int32 GPTKidFlatBody = 1; static FAutoConsoleVariableRef CVKidFlatBody(TEXT("pt.kid.flatbody"), GPTKidFlatBody, TEXT("S28: girls (all children) use the tribe's male body + garments: no bust on any child"));
void APTPerson::Apply(const FPTPersonLook& L, EOutfitTier InTier, uint32 Seed, bool bChild)
{
	const bool bWasHidden = IsHidden();
	const bool bSummerWant = bChild && !bBabyHint && (GPTKidSummer || InTier == EOutfitTier::Hot || (InTier == EOutfitTier::Mild && L.Tribe == ETribe::Floresiensis)); // S31: babies always wrapped (cold robe); kids: summer wear when it is hot (Floresiensis also when mild)
	const bool bSame = Cur == &L && Tier == InTier && bSummerOn == bSummerWant && bKid == bChild;
	Cur = &L; Tier = InTier; LookId = L.Id;
	if (!bSame) { PregOrig[0] = PregOrig[1] = PregOrig[2] = nullptr; bPregMesh = false; KPreg = -1.f; }
	{ const bool bNea = L.Tribe == ETribe::Neanderthal, bDen = L.Tribe == ETribe::Denisovan, bFlo = L.Tribe == ETribe::Floresiensis; KGirth = bNea ? 1.13f : bDen ? 1.1f : 1.f; KShoulder = bNea ? 1.1f : bDen ? 1.08f : 1.f;
	  if (bChild) { KGirth = 1.f + (KGirth - 1.f) * 0.12f; KShoulder = 1.f + (KShoulder - 1.f) * 0.12f; } /* S31: Neanderthal/Denisovan kids barely stocky (0.35 read chunky) */ bStockyKid = bChild && (bNea || bDen); /* S22: kids are not stocky like adults */ THead = bFlo ? 0.92f : 1.f; TNeck = bNea ? GPTNeckNea : 1.f; /* S31b: Neanderthal necks modestly longer (head sat in the shoulders) - neck chain translations, identical on face and body */ TArm = bFlo ? 1.1f : 1.f; TLeg = bFlo ? 0.9f : 1.f; TFoot = bFlo ? 1.3f : 1.f; PushShape(); } // stocky Neanderthal / Denisovan build; Floresiensis proportions
	if (!bSame)
	{
		// S28 (Gideon: girls had adult female bodies with a bust): every child (under maturity ~16) uses a MALE body and the male garments of its own tribe,
		// so no child has a bust under any outfit; the girl keeps her own face, child hair, hair colour and paint.
		const FPTPersonLook* BL = &L;
		if (bChild && L.bFemale && GPTKidFlatBody)
		{
			static TWeakObjectPtr<UPTPeopleLooks> GPLB; if (!GPLB.IsValid()) GPLB = LoadObject<UPTPeopleLooks>(nullptr, TEXT("/Game/PrimalTribes/People/DA_PeopleLooks.DA_PeopleLooks"), nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (GPLB.IsValid()) if (const FPTPersonLook* ML = GPLB->Pick(L.Tribe, false, Seed * 2654435761u + 7u)) if (!ML->Body.IsNull()) BL = ML;
		}
		Body->SetSkeletalMesh(BL->Body.LoadSynchronous());
		if (bChild && GPTKidBody) // child body (keira\kidbody): the tribe's male body with the adult muscle relief (pecs, abs, deltoids, quads) smoothed away; same skeleton, weights and neck seam
		{
			FString X = BL->Body.ToSoftObjectPath().GetAssetName(); X.RemoveFromStart(TEXT("SKM_MH_")); X.RemoveFromEnd(TEXT("_BodyMesh"));
			if (USkeletalMesh* KB = LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("/Game/PrimalTribes/People/Kid/Body/SKM_Kid_%s_Body.SKM_Kid_%s_Body"), *X, *X), nullptr, LOAD_NoWarn | LOAD_Quiet)) Body->SetSkeletalMesh(KB);
		}
		PTAttachPartsToSockets(Body, Tool, Tool2, Weapon, Bundle, Quiver, BowMesh); // now that Body has a mesh, put the hand/spine parts on their sockets
		for (const TCHAR* MT : { TEXT("Breasts"), TEXT("breasts"), TEXT("BreastSize"), TEXT("Bust") }) Body->SetMorphTarget(MT, 0.f);
		const FPTPersonLook* FLp = &L; // S24: face source look
		if (bChild && GPTDenKidSapFace && L.Tribe == ETribe::Denisovan)
		{
			static TWeakObjectPtr<UPTPeopleLooks> GPL; if (!GPL.IsValid()) GPL = LoadObject<UPTPeopleLooks>(nullptr, TEXT("/Game/PrimalTribes/People/DA_PeopleLooks.DA_PeopleLooks"), nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (GPL.IsValid()) if (const FPTPersonLook* SL = GPL->Pick(ETribe::Sapiens, L.bFemale, Seed * 2246822519u + 3u)) if (!SL->Face.IsNull()) FLp = SL;
		}
		const FPTPersonLook& FL = *FLp; FaceTribe = FL.Tribe; BrowG = FL.BrowGroom; BrowB = FL.BrowBinding;
		if (FLp != &L && bChild && GPTKidBody && GPTKidFaceBody && !FL.Body.IsNull()) // S32 seam: a kid wearing another tribe's face gets that face's own child body, so face and body meet at the same collar (a mismatched collar left a light line across the chest)
		{
			FString X = FL.Body.ToSoftObjectPath().GetAssetName(); X.RemoveFromStart(TEXT("SKM_MH_")); X.RemoveFromEnd(TEXT("_BodyMesh"));
			USkeletalMesh* KB = LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("/Game/PrimalTribes/People/Kid/Body/SKM_Kid_%s_Body.SKM_Kid_%s_Body"), *X, *X), nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (!KB) KB = LoadObject<USkeletalMesh>(nullptr, X.StartsWith(TEXT("Sapiens")) ? TEXT("/Game/PrimalTribes/People/Kid/Body/SKM_Kid_Sapiens_M_Body.SKM_Kid_Sapiens_M_Body") : TEXT("/Game/PrimalTribes/People/Kid/Body/SKM_Kid_Neanderthal_M1_Body.SKM_Kid_Neanderthal_M1_Body"), nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (KB) { Body->SetSkeletalMesh(KB); PTAttachPartsToSockets(Body, Tool, Tool2, Weapon, Bundle, Quiver, BowMesh); for (const TCHAR* MT : { TEXT("Breasts"), TEXT("breasts"), TEXT("BreastSize"), TEXT("Bust") }) Body->SetMorphTarget(MT, 0.f); }
		}
		SetMesh(Face, FL.Face, Body); if (bFaceAged) { Face->EmptyOverrideMaterials(); bFaceAged = false; } Face->SetForcedLOD(1); if (Body) Body->SetForcedLOD(GPTSeamBodyLOD); CrowdLOD = -1; // seam: body LOD must match the face LOD0 at the collar (auto body LOD dropped to LOD1+ at gameplay distance while the face stayed LOD0)
		// S31: drop a previous elder's aged-skin material instances
		if (bChild && GPTKidFaceMesh && !FL.Face.IsNull()) // S20: real child face mesh (Blender morph of this face, same vertices and skeleton; keira\s20\childface.py) - load BEFORE PTMatchBodySkin so collar blend & AO overrides land on the child face mesh
		{
			FString X = FL.Face.ToSoftObjectPath().GetAssetName(); X.RemoveFromStart(TEXT("SKM_MH_")); X.RemoveFromEnd(TEXT("_FaceMesh"));
			if (USkeletalMesh* CF = LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("/Game/PrimalTribes/People/Kid/Faces/SKM_%s_ChildFace.SKM_%s_ChildFace"), *X, *X), nullptr, LOAD_NoWarn | LOAD_Quiet)) { Face->SetSkeletalMeshAsset(CF); Face->SetForcedLOD(1); /* S32: was 0 = auto LOD -> hair off the head when zoomed out */ Face->SkinCacheUsage.Init(ESkinCacheUsage::Enabled, FMath::Max(1, CF->GetLODNum())); Face->MarkRenderStateDirty(); } // groom strands need the GPU skin cache on the target mesh
		}
		const FString FaceDir = FL.Face.IsNull() ? FString() : FPackageName::GetLongPackagePath(FL.Face.ToSoftObjectPath().GetLongPackageName());
		if (PTMatchBodySkin(Body, Face, BL != &L ? L.Body.LoadSynchronous() : nullptr, FaceDir)) bFaceAged = true; KSoftApplied = -1.f; if (KSoft > 0.f) { const float NS = FMath::RoundToFloat((1.f - 0.75f * KSoft * GPTKidSkinSoft) * 20.f) / 20.f; KSoftApplied = NS; Body->SetScalarParameterValueOnMaterials(TEXT("Normal Global Strength Post-Bake"), NS); } // child skin re-applied on the new body instance; S31b: one skin per person - body instance follows the face instance
		bAdultFemale = L.bFemale && !bChild;
		if (UPTPersonAnim* PA = Body ? Cast<UPTPersonAnim>(Body->GetAnimInstance()) : nullptr) PA->bChestPhys = bAdultFemale;
		CurAction = 0; CarryKind = 0; UpdateProps(0);
		// Dec 19: ALL people (adults and children) run UPTFaceAnim AFTER Body on the same frame (zero neck seam) for live facial emotions, talking, blinking, and child face shaping
		if (GPTKidFaceAnim && Face->GetSkeletalMeshAsset())
		{
			Face->SetLeaderPoseComponent(nullptr); Face->SetComponentTickEnabled(true);
			Face->AddTickPrerequisiteComponent(Body);
			Face->SetAnimationMode(EAnimationMode::AnimationBlueprint);
			if (Face->GetAnimClass() != UPTFaceAnim::StaticClass()) Face->SetAnimInstanceClass(UPTFaceAnim::StaticClass()); if (!Cast<UPTFaceAnim>(Face->GetAnimInstance())) Face->InitAnim(true);
			if (UPTFaceAnim* FA = Cast<UPTFaceAnim>(Face->GetAnimInstance())) { FA->Source = Body; FA->Kid = bChild ? 0.8f : 0.f; FA->FaceSeed = Seed; }
		}
		else if (Face->GetAnimClass() == UPTFaceAnim::StaticClass()) { Face->RemoveTickPrerequisiteComponent(Body); Face->SetAnimInstanceClass(nullptr); Face->SetLeaderPoseComponent(Body); } // keep the face at LOD0: groom bindings are built against it, a face LOD switch made the hair vanish
		// children are always fully clothed; women's chest is always covered (their hot torso is a wrap)
		const EOutfitTier T = InTier;
		const EOutfitTier TT = bChild ? EOutfitTier::Cold : T; // S17: children wear the full-cover top (the mild tops left a bare belly gap)
		bSummerOn = bSummerWant;
		if (bSummerWant) // S29 (Gideon): summer outfits on kids so the bodies read - boys bare-chested in the summer skirt/loincloth, girls the same skirt plus a child-cut chest-covering top
		{
			const FString CN = BL->ColdTorso.ToSoftObjectPath().GetAssetName();
			const TCHAR* K = CN.StartsWith(TEXT("G_NM_")) ? TEXT("NM") : CN.StartsWith(TEXT("G_DM_")) ? TEXT("DM") : TEXT("SM");
			TSoftObjectPtr<USkeletalMesh> GirlTop = BL->MildTorso.IsNull() ? BL->ColdTorso : BL->MildTorso;
			if (L.bFemale && GPTKidWear)
			{
				if (USkeletalMesh* ST = LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("/Game/PrimalTribes/People/Kid/Garments/G_KID_%s_SummerTop.G_KID_%s_SummerTop"), K, K), nullptr, LOAD_NoWarn | LOAD_Quiet))
					GirlTop = TSoftObjectPtr<USkeletalMesh>(ST);
			}
			SetMesh(Torso, L.bFemale ? GirlTop : BL->HotTorso, Body);
			TSoftObjectPtr<USkeletalMesh> KidLegs = BL->HotLegs.IsNull() ? BL->MildLegs : BL->HotLegs;
			if (GPTKidWear && L.Tribe == ETribe::Sapiens)
			{
				if (USkeletalMesh* KS = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/PrimalTribes/People/Kid/Garments/G_KID_SM_SummerSkirt.G_KID_SM_SummerSkirt"), nullptr, LOAD_NoWarn | LOAD_Quiet))
					KidLegs = TSoftObjectPtr<USkeletalMesh>(KS);
			}
			SetMesh(Legs, KidLegs, Body);
			if (L.Tribe == ETribe::Floresiensis) // S30: Floresiensis men's summer wear is a full tunic - kids take the women's fringe skirt (boys bare-chested), girls also a child-cut summer top
			{
				const FPTPersonLook* FW = &L;
				if (!L.bFemale) { static TWeakObjectPtr<UPTPeopleLooks> GPLF; if (!GPLF.IsValid()) GPLF = LoadObject<UPTPeopleLooks>(nullptr, TEXT("/Game/PrimalTribes/People/DA_PeopleLooks.DA_PeopleLooks"), nullptr, LOAD_NoWarn | LOAD_Quiet); if (GPLF.IsValid()) if (const FPTPersonLook* W = GPLF->Pick(ETribe::Floresiensis, true, Seed * 2246822519u + 11u)) FW = W; }
				if (FW->bFemale && !FW->HotLegs.IsNull()) SetMesh(Legs, FW->HotLegs, Body);
				TSoftObjectPtr<USkeletalMesh> Top;
				if (L.bFemale)
				{
					if (GPTKidWear) if (USkeletalMesh* ST = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/PrimalTribes/People/Kid/Garments/G_KID_DM_SummerTop.G_KID_DM_SummerTop"), nullptr, LOAD_NoWarn | LOAD_Quiet)) Top = TSoftObjectPtr<USkeletalMesh>(ST);
					if (Top.IsNull()) { static TWeakObjectPtr<UPTPeopleLooks> GPLT; if (!GPLT.IsValid()) GPLT = LoadObject<UPTPeopleLooks>(nullptr, TEXT("/Game/PrimalTribes/People/DA_PeopleLooks.DA_PeopleLooks"), nullptr, LOAD_NoWarn | LOAD_Quiet); if (GPLT.IsValid()) if (const FPTPersonLook* DM = GPLT->Pick(ETribe::Denisovan, false, Seed * 2246822519u + 5u)) Top = DM->MildTorso; }
					if (Top.IsNull()) Top = BL->MildTorso;
				}
				SetMesh(Torso, Top, Body);
			}
		}
		else
		{
		SetMesh(Torso, TT == EOutfitTier::Hot ? BL->HotTorso : TT == EOutfitTier::Mild ? BL->MildTorso : BL->ColdTorso, Body);
		SetMesh(Legs, T == EOutfitTier::Hot ? BL->HotLegs : T == EOutfitTier::Mild ? BL->MildLegs : BL->ColdLegs, Body);
		if (bChild && !bBabyHint && GPTKidWear) // child garments (keira\kidwear): the tribe's coat / tunic cut above the knee - mild: tunic, cold: coat
		{
			const FString CN = BL->ColdTorso.ToSoftObjectPath().GetAssetName(); const TCHAR* K = CN.StartsWith(TEXT("G_NM_")) ? TEXT("NM") : CN.StartsWith(TEXT("G_DM_")) ? TEXT("DM") : TEXT("SM");
			const TCHAR* W = T == EOutfitTier::Cold ? TEXT("Coat") : TEXT("Tunic");
			if (USkeletalMesh* KM = LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("/Game/PrimalTribes/People/Kid/Garments/G_KID_%s_%s.G_KID_%s_%s"), K, W, K, W), nullptr, LOAD_NoWarn | LOAD_Quiet)) SetMesh(Torso, TSoftObjectPtr<USkeletalMesh>(KM), Body);
		}
		}
		SetMesh(Feet, T == EOutfitTier::Hot && !bChild ? TSoftObjectPtr<USkeletalMesh>() : BL->Feet, Body);
		FRandomStream R(Seed);
		const bool bSap = L.Tribe == ETribe::Sapiens;
		const bool bAllAcc = bSap || L.Tribe == ETribe::Floresiensis;
		SetMesh(Acc, ((R.FRand() < 0.8f || bAllAcc) && !(bChild && GPTKidWear) && T != EOutfitTier::Cold) ? BL->Accessory : TSoftObjectPtr<USkeletalMesh>(), Body); // kids: no adult necklace; cold: winter fur coat covers chest & sleeves
		{ // S19: the Sapiens women's necklace mesh carries twin braids with a braided band that sat across the eyes on our faces: hide its MAT_Braid section
			USkeletalMesh* AM = Acc ? Acc->GetSkeletalMeshAsset() : nullptr;
			if (AM && AM->GetResourceForRendering()) { FSkeletalMeshRenderData* RD = AM->GetResourceForRendering(); const int32 BI = Acc->GetMaterialIndex(TEXT("MAT_Braid"));
				for (int32 l = 0; l < RD->LODRenderData.Num(); ++l) { Acc->ShowAllMaterialSections(l); if (BI != INDEX_NONE && GPTHideBraidBand && (GPTHideBraidBand >= 2 || AM->GetName().StartsWith(TEXT("G_SF_Acc")) || AM->GetName().Contains(TEXT("_Acc")))) for (int32 k = 0; k < RD->LODRenderData[l].RenderSections.Num(); ++k) if (RD->LODRenderData[l].RenderSections[k].MaterialIndex == BI) Acc->ShowMaterialSection(BI, k, false, l); } }
		}
		SetMesh(Acc2, ((R.FRand() < 0.6f && !bChild) || (bAllAcc && !bChild)) ? L.Accessory2 : TSoftObjectPtr<USkeletalMesh>(), Body);
		if (USkeletalMesh* AM2 = Acc2 ? Acc2->GetSkeletalMeshAsset() : nullptr) if (GPTHideBraidBand && AM2->GetResourceForRendering()) { // 17 Dec: braid strands on any accessory hung in the air beside the face (they are not part of the hair): hide them
			FSkeletalMeshRenderData* RD = AM2->GetResourceForRendering(); const int32 BI = Acc2->GetMaterialIndex(TEXT("MAT_Braid")); for (int32 l = 0; l < RD->LODRenderData.Num(); ++l) { Acc2->ShowAllMaterialSections(l); if (BI != INDEX_NONE) for (int32 k = 0; k < RD->LODRenderData[l].RenderSections.Num(); ++k) if (RD->LODRenderData[l].RenderSections[k].MaterialIndex == BI) Acc2->ShowMaterialSection(BI, k, false, l); } }
		// S32 (Gideon: "the fur looks like spiky tufts"): the garments' MAT_Shag / MAT_ShagTip card strips read as black spikes;
		// hide them so the soft fur surface underneath shows. pt.cloth.shag 1 brings them back.
		for (USkeletalMeshComponent* S : { Torso.Get(), Legs.Get(), Feet.Get() })
		{
			USkeletalMesh* SM = S ? S->GetSkeletalMeshAsset() : nullptr; if (!SM || !SM->GetResourceForRendering()) continue;
			FSkeletalMeshRenderData* RD = SM->GetResourceForRendering();
			const int32 I1 = S->GetMaterialIndex(TEXT("MAT_Shag")), I2 = S->GetMaterialIndex(TEXT("MAT_ShagTip"));
			for (int32 l = 0; l < RD->LODRenderData.Num(); ++l)
			{
				S->ShowAllMaterialSections(l);
				if (!GPTClothShag) for (int32 k = 0; k < RD->LODRenderData[l].RenderSections.Num(); ++k) { const int32 MI = RD->LODRenderData[l].RenderSections[k].MaterialIndex; if ((I1 != INDEX_NONE && MI == I1) || (I2 != INDEX_NONE && MI == I2)) S->ShowMaterialSection(MI, k, false, l); }
			}
		}
		// per-individual hide colour and wear
		const float TK = R.FRandRange(0.7f, 1.15f); const FLinearColor Tint = FLinearColor(TK, TK * R.FRandRange(0.94f, 1.03f), TK * R.FRandRange(0.88f, 1.02f)); // brown hide shades only, never green
		for (USkeletalMeshComponent* S : { Torso.Get(), Legs.Get(), Feet.Get() })
		{
			const float Dk = (!L.bFemale && T != EOutfitTier::Hot) || (L.bFemale && T == EOutfitTier::Cold) ? GPTClothDark : 1.f; /* mild vests and cold furs are darkened so they never read as bare skin */
			if (L.Tribe == ETribe::Neanderthal) { const FLinearColor TC = Tint * Dk * FLinearColor(0.95f, 0.72f, 0.5f); S->SetVectorParameterValueOnMaterials("Tint", FVector(TC.R, TC.G, TC.B)); } /* S32: lighter, warmer hide (read as near-black) */
				else if (L.Tribe == ETribe::Denisovan) { for (int32 m = 0; m < S->GetNumMaterials(); ++m) if (UMaterialInterface* Mi = S->GetMaterial(m)) if (Mi->GetName().Contains(TEXT("snowleopard"))) { FLinearColor Base(0.92f, 0.86f, 0.78f); Mi->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Tint")), Base); if (UMaterialInstanceDynamic* D = S->CreateDynamicMaterialInstance(m)) { const FLinearColor TC = Base * Tint * FLinearColor(1.1f, 0.94f, 0.76f); D->SetVectorParameterValue(TEXT("Tint"), TC); } } } /* S32: snow-leopard pelts read green-grey: warm them to tawny grey */ // Sapiens keep the sheet's light tan / cream material colours
			BaseWear = L.Tribe == ETribe::Denisovan ? R.FRandRange(0.35f, 0.6f) : L.Tribe != ETribe::Neanderthal ? R.FRandRange(0.f, 0.12f) : R.FRandRange(0.f, 0.6f); KWearApplied = -1.f; S->SetScalarParameterValueOnMaterials("Wear", FMath::Min(1.f, BaseWear + KWear)); // sheet hides are clean; KWear = dirt/wear from use (SetWear)
		}
		// hair, beard and hair colour vary per individual (fair-skinned tribes: blond to dark brown, some red)
		auto SetGroom = [this](UGroomComponent* G, UGroomAsset* A) { if (G == Hair.Get() && A) PTHairPhysicsFor(G, A); G->SetGroomAsset(A); G->SetVisibility(A != nullptr); if (A) { G->ResetSimulation(); G->ResetCollisionComponents(); PTHairSyncNiagaraPrereq(G, Face); } };
		auto SetBound = [this](UGroomComponent* G, const TSoftObjectPtr<UGroomAsset>& A, const TSoftObjectPtr<UGroomBindingAsset>& Bd)
		{
			UGroomAsset* GA = A.IsNull() ? nullptr : A.LoadSynchronous();
			UGroomBindingAsset* BA = Bd.IsNull() ? nullptr : Bd.LoadSynchronous();
			G->SetGroomAsset(nullptr, nullptr); // pooled actors switch face meshes: drop the old binding first so the new one re-initialises (fixes bald reuse)
			if (G == Hair.Get() && GA) PTHairPhysicsFor(G, GA);
			G->SetGroomAsset(GA, BA);
			G->SetVisibility(GA != nullptr);
			if (GA) { G->ResetSimulation(); G->ResetCollisionComponents(); PTHairSyncNiagaraPrereq(G, Face); }
		};
		HairG = L.HairGroom; HairB = L.HairBinding;
		if (bChild && GPTKidHair && !FL.Face.IsNull()) // S18: child hairstyle bound to this face (Grooms/Kid/KB_<face>, made by keira\s18\kidhair.py)
		{
			const FString FN = Face->GetSkeletalMeshAsset() ? Face->GetSkeletalMeshAsset()->GetName() : FL.Face.ToSoftObjectPath().GetAssetName();
			if (UGroomBindingAsset* KB = LoadObject<UGroomBindingAsset>(nullptr, *FString::Printf(TEXT("/Game/PrimalTribes/People/Grooms/Kid/KB_%s.KB_%s"), *FN, *FN), nullptr, LOAD_NoWarn | LOAD_Quiet))
				if (KB->GetGroom()) { HairG = KB->GetGroom(); HairB = KB; }
		}
		if (!HairG.IsNull()) SetBound(Hair, HairG, HairB);
		else SetGroom(Hair, L.Hairs.Num() ? L.Hairs[R.RandRange(0, L.Hairs.Num() - 1)].LoadSynchronous() : nullptr);
		bNoBeard = !L.bFemale && L.Body.ToSoftObjectPath().GetAssetName().Contains(TEXT("Sapiens")) && FRandomStream(Seed * 31 + 7).FRand() < 0.45f; // sheet: stubble / clean faces for many men
		if (!L.BeardGroom.IsNull()) SetBound(Beard, (!bChild && !bNoBeard) ? L.BeardGroom : TSoftObjectPtr<UGroomAsset>(), L.BeardBinding);
		else SetGroom(Beard, (!L.bFemale && !bChild && L.Beards.Num() && R.FRand() < 0.75f) ? L.Beards[R.RandRange(0, L.Beards.Num() - 1)].LoadSynchronous() : nullptr);
		// mostly dark brown / near-black; Sapiens_M3 auburn and Sapiens_F3 dark blond as the lighter exceptions
		const FString BN = L.Body.ToSoftObjectPath().GetAssetName();
		int32 HC = R.FRand() < 0.7f ? 0 : R.RandRange(1, 2); // 0 dark brown/black, 1 dark blond, 2 auburn
		if (BN.Contains(TEXT("Sapiens"))) HC = 3; // sheet: light-brown to dark-blond
		float Mel = (HC == 3 && BN.Contains(TEXT("Sapiens_F"))) ? (BN.Contains(TEXT("Sapiens_F3")) ? R.FRandRange(0.5f, 0.56f) : R.FRandRange(0.36f, 0.44f)) /* women: honey/dark-blond braids */ : HC == 3 ? ((BN.Contains(TEXT("Sapiens_F")) && !BN.Contains(TEXT("Sapiens_F2")) && !BN.Contains(TEXT("Sapiens_F3"))) || BN.Contains(TEXT("Sapiens_M3")) || (!BN.Contains(TEXT("Sapiens_F3")) && R.FRand() < 0.25f) ? R.FRandRange(0.38f, 0.45f) : R.FRandRange(0.6f, 0.68f)) /* sheet: golden/dark-blond for a good share, light brown for the rest */ : HC == 0 ? R.FRandRange(0.88f, 0.98f) : HC == 1 ? R.FRandRange(0.5f, 0.55f) : R.FRandRange(0.5f, 0.6f); // dark blond needs low melanin to read blond
		float Red = HC == 3 ? R.FRandRange(0.22f, 0.3f) : HC == 2 ? R.FRandRange(0.65f, 0.8f) : HC == 1 ? 0.22f : R.FRandRange(0.05f, 0.15f);
		if (bChild && HC == 3 && R.FRand() < 0.7f) Mel = R.FRandRange(0.36f, 0.46f); // Sapiens kids: often blond
		if (BN.Contains(TEXT("Neanderthal"))) { const float Rn = R.FRand(); if (!L.bFemale) { if (Rn < 0.5f) { Mel = R.FRandRange(0.28f, 0.42f); Red = R.FRandRange(0.08f, 0.22f); } else { Mel = R.FRandRange(0.55f, 0.75f); Red = R.FRandRange(0.55f, 0.8f); } /* S18: blond men golden, not ginger */ } else { Mel = Rn < 0.45f ? R.FRandRange(0.32f, 0.46f) : R.FRandRange(0.75f, 0.9f); Red = R.FRandRange(0.2f, 0.4f); } } // sheet: red-brown men, dark-brown women, a few lighter
		if (L.Tribe == ETribe::Denisovan) { if (R.FRand() < 0.3f) { Mel = R.FRandRange(0.6f, 0.7f); Red = R.FRandRange(0.6f, 0.75f); } else { Mel = R.FRandRange(0.86f, 0.95f); Red = R.FRandRange(0.1f, 0.3f); } } // dark hair, some auburn
		if (L.Tribe == ETribe::Floresiensis) { Mel = R.FRandRange(0.62f, 0.88f); Red = R.FRandRange(0.22f, 0.35f); } // dark-brown to light-brown
		if (!BrowG.IsNull()) SetBound(Brows, BrowG, BrowB); else SetGroom(Brows, nullptr);
		HairMel = Mel; HairRed = Red;
		for (UGroomComponent* G : { Hair.Get(), Beard.Get(), Brows.Get() }) { G->SetForcedLOD(0); if (G->GroomAsset && GPTHairStable) G->SetStableRasterization(true); } if (Hair && Hair->GroomAsset && GPTHairRoot > 0.f) Hair->SetHairRootScale(GPTHairRoot); CrowdLOD = -1; /* re-apply the hair sim pause: the groom's solver components were rebuilt */ // keep strands at group distance (cards/helmet LODs popped to bald)
		for (UGroomComponent* G : { Hair.Get(), Beard.Get(), Brows.Get() }) PTHairMaterialFor(G, Mel, Red, bElderLook);
		bMovingNow = false; LocoMode = 0;
		if (UAnimSequence* A = L.IdleAnim.LoadSynchronous()) PTPlay(A);
		{ const float Start = R.FRandRange(0.f, 5.f); if (UPTPersonAnim* PA = Cast<UPTPersonAnim>(Body->GetAnimInstance())) PA->SetStartTime(Start); } // stagger idles (Body->SetPosition is ignored in anim-blueprint mode)
	}
	SetActorHiddenInGame(false);
	bKid = bChild;
	if (!bSame) { bElderLook = false; KElderSlim = 1.f; } // S28: pooled actor, new person: SetElder is re-applied by the ecosystem
	if (bWasHidden || !bSame) EnsureHair(true);
}

static int32 GPTHairReset = 1; static FAutoConsoleVariableRef CVPTHairReset(TEXT("pt.hair.reset"), GPTHairReset, TEXT("after a teleport: 0 nothing, 1 reset strand sim + collision, 2 collision only"));
void APTPerson::ResetHairSim()
{
	if (GPTHairReset == 0) return;
	if (GPTHairReset == 2) { for (UGroomComponent* G : { Hair.Get(), Beard.Get(), Brows.Get() }) if (G && G->GroomAsset) G->ResetCollisionComponents(); return; }
	for (UGroomComponent* G : { Hair.Get(), Beard.Get(), Brows.Get() }) if (G && G->GroomAsset) { G->ResetSimulation(); G->ResetCollisionComponents(); }
}
void APTPerson::EnsureHair(bool bForce)
{
	if (bForce && Cur)
	{
		// full rebind of every groom (used whenever a pooled person is shown again): hair/beard/brows lost their render binding while hidden
		auto Re = [this](UGroomComponent* G, const TSoftObjectPtr<UGroomAsset>& A, const TSoftObjectPtr<UGroomBindingAsset>& Bd)
		{
			if (!G || A.IsNull()) return;
			UGroomAsset* GA = A.LoadSynchronous(); UGroomBindingAsset* BA = Bd.IsNull() ? nullptr : Bd.LoadSynchronous();
			G->SetGroomAsset(nullptr, nullptr); if (G == Hair.Get() && GA) PTHairPhysicsFor(G, GA); G->SetGroomAsset(GA, BA); G->SetHiddenInGame(false); G->SetVisibility(GA != nullptr); G->SetForcedLOD(0); if (GA && GPTHairStable) G->SetStableRasterization(true); if (GA) { G->ResetSimulation(); G->ResetCollisionComponents(); PTHairSyncNiagaraPrereq(G, Face); }
			PTHairMaterialFor(G, HairMel, HairRed, bElderLook);
		};
		Re(Hair, HairG, HairB); if (GPTHairRoot > 0.f) Hair->SetHairRootScale(GPTHairRoot); ScalpCover(HairMel, HairRed);
		if (!bKid && !bNoBeard) Re(Beard, Cur->BeardGroom, Cur->BeardBinding);
		Re(Brows, BrowG.IsNull() ? Cur->BrowGroom : BrowG, BrowG.IsNull() ? Cur->BrowBinding : BrowB);
		++GPTHairRebinds; UE_LOG(LogTemp, Verbose, TEXT("[PTHair] forced rebind %s"), *LookId.ToString());
		return;
	}
	// watchdog: if the hair groom was dropped or hidden (outfit switch, pool reuse, streaming), bind it again
	if (!Cur || HairG.IsNull() || !Hair) return;
	UGroomAsset* GA = HairG.LoadSynchronous();
	if (!GA) return;
	if (Hair->GroomAsset == GA && Hair->IsVisible() && !Hair->bHiddenInGame) return;
	UGroomBindingAsset* BA = HairB.IsNull() ? nullptr : HairB.LoadSynchronous();
	Hair->SetGroomAsset(nullptr, nullptr); PTHairPhysicsFor(Hair, GA); Hair->SetGroomAsset(GA, BA); Hair->SetHiddenInGame(false); Hair->SetVisibility(true); Hair->SetForcedLOD(0); if (GPTHairStable) Hair->SetStableRasterization(true); if (GPTHairRoot > 0.f) Hair->SetHairRootScale(GPTHairRoot); Hair->ResetSimulation(); Hair->ResetCollisionComponents(); PTHairSyncNiagaraPrereq(Hair, Face);
	ScalpCover(HairMel, HairRed); // 16 Dec: hair-coloured skin under the parting
	PTHairMaterialFor(Hair, HairMel, HairRed, bElderLook);
	++GPTHairRebinds; UE_LOG(LogTemp, Log, TEXT("[PTHair] rebound hair on %s (total %d)"), *LookId.ToString(), GPTHairRebinds);
}

static float GPTGaitExp = 0.6f; static FAutoConsoleVariableRef CVGaitExp(TEXT("pt.gait.exp"), GPTGaitExp, TEXT("walk cadence vs speed exponent (1 = clip rate strictly follows speed)"));
static float GPTGaitMin = 0.8f; static FAutoConsoleVariableRef CVGaitMin(TEXT("pt.gait.min"), GPTGaitMin, TEXT("lowest walk/run clip play rate (below this a walk reads as slow motion)"));
static float GPTGaitCad = 0.8f; /* S32: was 0.68 - the arm swing of the clip at 0.62-0.68x read as slow motion */ static FAutoConsoleVariableRef CVGaitCad(TEXT("pt.gait.cad"), GPTGaitCad, TEXT("walk clip play rate at a typical villager pace (0.68 of the brisk clip = ~110 steps/min)"));
int64 GPTWalkN = 0, GPTWalkSlow = 0, GPTWalkPreg = 0; double GPTWalkPregRate = 0.0, GPTWalkPregSpd = 0.0; double GPTWalkRateSum = 0.0, GPTWalkSpdSum = 0.0, GPTWalkRatioSum = 0.0;
static FAutoConsoleCommand GPTGaitStat(TEXT("pt.gait.stat"), TEXT("log the average walk speed and clip play rate of moving people since the last call"), FConsoleCommandDelegate::CreateLambda([]()
{
	UE_LOG(LogTemp, Display, TEXT("[PTWalk] samples=%lld avgSpeed=%.0f cm/s avgSpeedRatio=%.2f avgClipRate=%.2f"), GPTWalkN, GPTWalkN ? GPTWalkSpdSum / GPTWalkN : 0.0, GPTWalkN ? GPTWalkRatioSum / GPTWalkN : 0.0, GPTWalkN ? GPTWalkRateSum / GPTWalkN : 0.0);
	UE_LOG(LogTemp, Display, TEXT("[PTWalk] slow-motion samples (clip rate < 0.7) %lld of %lld; pregnant walk samples %lld avgSpeed %.0f avgRate %.2f"), GPTWalkSlow, GPTWalkN, GPTWalkPreg, GPTWalkPreg ? GPTWalkPregSpd / GPTWalkPreg : 0.0, GPTWalkPreg ? GPTWalkPregRate / GPTWalkPreg : 0.0);
	GPTWalkSlow = GPTWalkPreg = 0; GPTWalkPregRate = GPTWalkPregSpd = 0.0;
	GPTWalkN = 0; GPTWalkRateSum = GPTWalkSpdSum = GPTWalkRatioSum = 0.0;
}));
// Measure a locomotion clip's true ground speed (cm/s at rate 1): the planted (lowest) foot slides backward in mesh space at the walking speed.
float PTMeasureClipSpeed(UAnimSequence* S)
{
	if (!S || !S->GetSkeleton()) return 0.f;
	const FReferenceSkeleton& RS = S->GetSkeleton()->GetReferenceSkeleton();
	auto CS = [&](const TCHAR* Bone, double T) -> FVector
	{
		int32 I = RS.FindBoneIndex(FName(Bone)); FTransform Acc = FTransform::Identity;
		while (I > 0) { FTransform L; S->GetBoneTransform(L, FSkeletonPoseBoneIndex(I), FAnimExtractContext(T, false), false); Acc = Acc * L; I = RS.GetParentIndex(I); } // relative to the root bone (root motion excluded)
		return Acc.GetLocation();
	};
	if (RS.FindBoneIndex(TEXT("foot_l")) == INDEX_NONE || RS.FindBoneIndex(TEXT("foot_r")) == INDEX_NONE) return 0.f;
	const double Len = FMath::Max(0.05, (double)S->GetPlayLength()); const int32 N = 96; const double Dt = Len / N;
	double Sum = 0.0; int32 Cnt = 0;
	FVector PL = CS(TEXT("foot_l"), 0.0), PR = CS(TEXT("foot_r"), 0.0); const FVector Root0 = CS(TEXT("pelvis"), 0.0);
	for (int32 k = 1; k <= N; ++k)
	{
		const double T = FMath::Min(Len - 0.001, k * Dt);
		const FVector L = CS(TEXT("foot_l"), T), R = CS(TEXT("foot_r"), T);
		const bool bLeftDown = (L.Z + PL.Z) < (R.Z + PR.Z);
		const FVector D = bLeftDown ? (L - PL) : (R - PR);
		Sum += FVector2D(D.X, D.Y).Size() / Dt; ++Cnt; PL = L; PR = R;
	}
	const double RootV = 0.0; (void)Root0; double YMin = 1e9, YMax = -1e9; for (int32 k = 0; k <= 48; ++k) { const FVector F = CS(TEXT("foot_l"), Len * k / 48.0); YMin = FMath::Min(YMin, (double)F.Y); YMax = FMath::Max(YMax, (double)F.Y); }
	UE_LOG(LogTemp, Display, TEXT("[PTGait]   %s foot_l fore-aft swing %.0f cm per %.2fs cycle"), *S->GetName(), YMax - YMin, Len);
	// planted-foot speed: only frames where a foot is within 3 cm of its lowest point; median of its backward speed
	TArray<double> V; int32 Strikes = 0;
	for (const TCHAR* FB : { TEXT("foot_l"), TEXT("foot_r") })
	{
		TArray<FVector> P; P.SetNum(N + 1); double ZMin = 1e9; for (int32 k = 0; k <= N; ++k) { P[k] = CS(FB, FMath::Min(Len - 0.001, k * Dt)); ZMin = FMath::Min(ZMin, (double)P[k].Z); }
		bool bWas = P[0].Z < ZMin + 3.0;
		for (int32 k = 1; k <= N; ++k) { const bool bDown = P[k].Z < ZMin + 3.0 && P[k - 1].Z < ZMin + 3.0; if (bDown) V.Add(FVector2D(P[k].X - P[k - 1].X, P[k].Y - P[k - 1].Y).Size() / Dt); const bool bNow = P[k].Z < ZMin + 3.0; if (bNow && !bWas) ++Strikes; bWas = bNow; }
	}
	V.Sort(); const double Med = V.Num() ? V[V.Num() / 2] : 0.0;
	UE_LOG(LogTemp, Display, TEXT("[PTGait]   %s len=%.2fs plantedSpeed=%.0f cm/s footStrikes=%d (both feet) samples=%d"), *S->GetName(), Len, Med, Strikes, V.Num());
	return (float)Med;
}
static FAutoConsoleCommandWithWorld GPTGaitMeasure(TEXT("pt.gait.measure"), TEXT("log each person look's walk/run clip ground speed (measured from the feet) vs the look's WalkSpeed/RunSpeed"), FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* W)
{
	TSet<FName> Done;
	for (TActorIterator<APTPerson> It(W); It; ++It) if (const FPTPersonLook* L = It->GetLook()) if (!Done.Contains(L->Id))
	{
		Done.Add(L->Id);
		UAnimSequence* Wk = L->WalkAnim.LoadSynchronous(); UAnimSequence* Rn = L->RunAnim.LoadSynchronous();
		UE_LOG(LogTemp, Display, TEXT("[PTGait] look=%s walk=%s measured=%.0f data=%.0f | run=%s measured=%.0f data=%.0f"), *L->Id.ToString(), Wk ? *Wk->GetName() : TEXT("-"), PTMeasureClipSpeed(Wk), L->WalkSpeed, Rn ? *Rn->GetName() : TEXT("-"), PTMeasureClipSpeed(Rn), L->RunSpeed);
	}
}));
void APTPerson::SetSpeed(float Speed)
{
	if (!Cur) return;
	EnsureHair(); if (!bScalpDone && !IsHidden() && GetWorld()) { ScalpWait -= GetWorld()->GetDeltaSeconds(); if (ScalpWait <= 0.f) { bScalpDone = true; ScalpCoverNow(); } }
	if (CombatMode) return; // demo combat drives the clips itself
	// 0 idle, 1 walk, 2 run; play rate scaled so stride matches ground speed (no foot sliding)
	const bool bRun = Speed > 260.f && !Cur->RunAnim.IsNull();
	const int32 Mode = Speed < (LocoMode == 0 ? 35.f : 20.f) ? 0 : (bRun ? 2 : 1); // hysteresis: no idle/walk flicker at a stop
	if (Mode != LocoMode)
	{
		LocoMode = Mode;
		bMovingNow = Mode != 0;
		UAnimSequence* A = Mode == 2 ? Cur->RunAnim.LoadSynchronous() : Mode == 1 && !Cur->WalkAnim.IsNull() ? Cur->WalkAnim.LoadSynchronous() : Cur->IdleAnim.LoadSynchronous();
		if (bPregMesh && KPreg > 0.45f && Mode != 2) { const TCHAR* PN = Mode == 1 ? TEXT("A_MH_Pregnant_Walk") : TEXT("A_MH_Pregnant_Idle"); if (UAnimSequence* PA2 = LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("/Game/PrimalTribes/People/Preg/Anims/%s.%s"), PN, PN), nullptr, LOAD_NoWarn | LOAD_Quiet)) A = PA2; } // demo birth pack: late pregnancy walk / idle
		if (A) PTPlay(A);
	}
	const float BodySc = FMath::Max(0.2f, (float)GetActorScale3D().X); // a smaller body takes shorter strides: scale the natural speed with it
	const bool bPregWalk = bPregMesh && KPreg > 0.45f && Mode == 1;
	const float Ref = (bPregWalk ? 46.f /* S32: measured foot speed of A_MH_Pregnant_Walk (was 98: feet slid = gliding) */ : Mode == 2 ? Cur->RunSpeed : Cur->WalkSpeed) * BodySc;
	// Natural gait: people change speed mostly by stride length, not cadence. Matching the clip rate 1:1 to ground speed
	// played the walk at 0.2-0.5x when someone ambled (the "slow motion" walk). Cadence follows speed with a softer
	// curve (rate = ratio^0.6) and stays within a believable 0.8-1.4x band; the small mismatch reads as a shorter step.
	// The shared walk clip is a brisk ~3 m/s power walk. A villager at ~1.35 m/s walks at ~110 steps/min with ~0.7 m steps:
	// play the clip at a natural cadence and shorten the leg swing so the planted foot moves with the ground (no slide, no slow motion).
	const float Ratio = Speed / FMath::Max(1.f, Ref);
	float R = 1.f, Stride = 1.f;
	if (bPregWalk) R = FMath::Clamp(Ratio, 0.75f, 1.7f); // the sim caps late-pregnant walkers at ~72 cm/s: a quicker short step, feet planted
	else if (Mode == 1 && Ratio < 0.95f)
	{
		R = FMath::Clamp(GPTGaitCad * FMath::Pow(FMath::Max(Ratio, 0.01f) / 0.44f, 0.45f), 0.74f, 1.f); // 0.44 = 135 / 310: a typical villager pace
		Stride = FMath::Clamp(Ratio / R, 0.25f, 1.f);
		R = FMath::Max(Ratio / Stride, 0.74f); // S32: exact match down to a short shuffle; never below 0.62x (the slow-motion walk)
	}
	else if (Mode != 0) R = FMath::Clamp(Ratio, 0.75f, 1.5f);
	PTRate(R);
	if (UPTPersonAnim* PA = Cast<UPTPersonAnim>(Body->GetAnimInstance())) PA->StrideS = Stride;
	if (Mode != 0) { if (R < 0.7f) GPTWalkSlow++; if (bPregWalk) { GPTWalkPreg++; GPTWalkPregRate += R; GPTWalkPregSpd += Speed; } GPTWalkN++; GPTWalkRateSum += R; GPTWalkSpdSum += Speed; GPTWalkRatioSum += Ratio; }
}

void APTPerson::SetMoving(bool bMoving)
{
	if (!Cur || bMoving == bMovingNow) return;
	bMovingNow = bMoving;
	UAnimSequence* A = bMoving && !Cur->WalkAnim.IsNull() ? Cur->WalkAnim.LoadSynchronous() : Cur->IdleAnim.LoadSynchronous();
	if (A) PTPlay(A);
}

// prop sizes in cm (mesh box X,Y,Z), attach point on the hand: the shaft of long tools runs along the hand bone's Z axis
static float GPTGripX = -9.f, GPTGripY = 2.5f;
static float GPTStabOff = -45.f; static FAutoConsoleVariableRef CVStabOff(TEXT("pt.stab.off"), GPTStabOff, TEXT("thrusting spear: centre offset along hand X (sign picks the finger direction)"));
static float GPTGBasketS = 32.f, GPTGBasketX = 48.f, GPTGBasketY = 38.f, GPTGBasketZ = 22.f; static FAutoConsoleVariableRef CVGBS(TEXT("pt.gbasket.s"), GPTGBasketS, TEXT("gathering basket size")), CVGBX(TEXT("pt.gbasket.x"), GPTGBasketX, TEXT("gathering basket offset across (+ left)")), CVGBY(TEXT("pt.gbasket.y"), GPTGBasketY, TEXT("gathering basket offset forward")), CVGBZ(TEXT("pt.gbasket.z"), GPTGBasketZ, TEXT("gathering basket height"));
static FAutoConsoleVariableRef CVPTGripX(TEXT("pt.grip.x"), GPTGripX, TEXT("palm offset along hand_r X"));
static FAutoConsoleVariableRef CVPTGripY(TEXT("pt.grip.y"), GPTGripY, TEXT("palm offset along hand_r Y"));
static UStaticMesh* PTProp(const TCHAR* N) { return LoadObject<UStaticMesh>(nullptr, N, nullptr, LOAD_NoWarn | LOAD_Quiet); }
static void PTSetProp(UStaticMeshComponent* C, USceneComponent* Parent, FName Socket, const TCHAR* MeshPath, const FVector& SizeCm, const FVector& Loc, const FRotator& Rot, const TCHAR* Mat = nullptr)
{
	UStaticMesh* M = MeshPath ? PTProp(MeshPath) : nullptr;
	if (!M) { C->SetVisibility(false); return; }
	if (C->GetAttachParent() != Parent || C->GetAttachSocketName() != Socket) C->AttachToComponent(Parent, FAttachmentTransformRules::KeepRelativeTransform, Socket);
	C->SetStaticMesh(M);
	if (Mat) { if (UMaterialInterface* MI = LoadObject<UMaterialInterface>(nullptr, Mat, nullptr, LOAD_NoWarn | LOAD_Quiet)) C->SetMaterial(0, MI); }
	else C->EmptyOverrideMaterials();
	const FVector E = M->GetBounds().BoxExtent * 2.f;
	const FVector S(SizeCm.X / FMath::Max(0.1f, E.X), SizeCm.Y / FMath::Max(0.1f, E.Y), SizeCm.Z / FMath::Max(0.1f, E.Z));
	// the mesh's own pivot may be off-centre: shift so its bounds centre sits at Loc
	const FVector Ctr = Rot.RotateVector(M->GetBounds().Origin * S);
	C->SetRelativeTransform(FTransform(Rot, Loc - Ctr, S));
	{ const APTPerson* OP = Cast<APTPerson>(C->GetOwner()); C->SetVisibility(!(OP && OP->bNoProps)); } // S30: scripted scenes keep hands free
}
void APTPerson::UpdateProps(int32 A)
{
	static const TCHAR* LogM = TEXT("/Game/PrimalTribes/S8/SM_PT_Log.SM_PT_Log");
	static const TCHAR* StoneM = TEXT("/Game/PrimalTribes/S8/stone_01.stone_01");
	static const TCHAR* Basket = TEXT("/Game/PrimalTribes/S8/wicker_basket_01.wicker_basket_01");
	static const TCHAR* Meat = TEXT("/Game/PrimalTribes/S8/SM_PT_MeatHaunch.SM_PT_MeatHaunch");
	static const TCHAR* Strip = TEXT("/Game/PrimalTribes/S8/SM_PT_MeatStrip.SM_PT_MeatStrip");
	static const TCHAR* Roll = TEXT("/Game/PrimalTribes/S8/SM_PT_HideRoll.SM_PT_HideRoll");
	static const TCHAR* Cyl = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
	static const TCHAR* Hide = TEXT("/Game/PrimalTribes/S8/M_PT_HideLeather.M_PT_HideLeather");
	const FName HR(TEXT("hand_r")), HL(TEXT("hand_l")), NoS = NAME_None;
	const FVector G(GPTGripX, GPTGripY, 0.f); const FVector GL(-GPTGripX, -GPTGripY, 0.f);
	const FRotator Shaft(90.f, 0.f, 0.f); // mesh X (log length) -> hand Z
	Tool->SetVisibility(false); Tool2->SetVisibility(false);
	int32 IK = 0; float Grip = 0.f;
	switch (A)
	{
	case 1: PTSetProp(Tool, Body, HR, LogM, FVector(75.f, 4.f, 4.f), G + FVector(0, 0, 22.f), Shaft); PTSetProp(Tool2, Body, HR, StoneM, FVector(15.f, 9.f, 5.f), G + FVector(0, 4.f, 55.f), FRotator(0.f, 90.f, 0.f)); IK = 1; Grip = 30.f; break; // hafted stone axe
	case 2: PTSetProp(Tool, Body, HR, StoneM, FVector(8.f, 7.f, 6.f), G, FRotator::ZeroRotator); PTSetProp(Tool2, Body, HL, StoneM, FVector(13.f, 10.f, 6.f), GL, FRotator(0.f, 40.f, 0.f)); break; // hammerstone + core
	case 3: PTSetProp(Tool, Body, HR, StoneM, FVector(10.f, 7.f, 2.5f), G, FRotator::ZeroRotator); break; // scraper
	case 4: PTSetProp(Tool2, Body, NoS, Basket, FVector(GPTGBasketS, GPTGBasketS, GPTGBasketS * 0.75f), FVector(GPTGBasketX, GPTGBasketY, GPTGBasketZ), FRotator::ZeroRotator);break; // 16 Dec: the gathering basket stands on the ground at her left foot (was: a crate-sized basket held tilted against the chest)
	case 5: PTSetProp(Tool, Body, HR, LogM, FVector(120.f, 4.f, 4.f), G + FVector(0, 0, -20.f), Shaft); IK = 1; Grip = 35.f; break; // digging stick
	case 6: // carrying a load on the right shoulder (the carry pose holds it there): what it is follows the load
	{
		const FVector Sh(-16.f, 4.f, 152.f); const FRotator AlongY(0.f, 90.f, 0.f);
		switch (CarryKind)
		{
		case 1: PTSetProp(Tool, Body, NoS, LogM, FVector(230.f, 8.f, 8.f), Sh + FVector(0, 15.f, 6.f), AlongY); PTSetProp(Tool2, Body, NoS, LogM, FVector(215.f, 7.f, 7.f), Sh + FVector(6.f, 5.f, 13.f), FRotator(0.f, 91.5f, 0.f)); break; // a pair of poles
		case 2: PTSetProp(Tool, Body, NoS, Cyl, FVector(34.f, 34.f, 120.f), Sh + FVector(0, 0, 12.f), FRotator(0.f, 0.f, 90.f), TEXT("/Game/PrimalTribes/Buildings/S15/M_PT_Thatch.M_PT_Thatch")); break; // tied grass bundle
		case 3: PTSetProp(Tool, Body, NoS, Roll, FVector(70.f, 22.f, 22.f), Sh + FVector(0, 0, 12.f), AlongY); PTSetProp(Tool2, Body, NoS, Roll, FVector(62.f, 18.f, 18.f), Sh + FVector(4.f, -3.f, 30.f), FRotator(0.f, 85.f, 0.f)); break; // rolled hides
		case 4: PTSetProp(Tool, Body, NoS, StoneM, FVector(30.f, 26.f, 20.f), Sh + FVector(2.f, 0, 14.f), FRotator::ZeroRotator); break; // stone block
		case 5: PTSetProp(Tool, Body, NoS, Basket, FVector(34.f, 34.f, 34.f), FVector(0.f, -26.f, 112.f), FRotator::ZeroRotator); break; // basket of food carried on the back like a pack (17 Dec: was at head height)
		case 6: PTSetProp(Tool, Body, NoS, Meat, FVector(46.f, 24.f, 24.f), Sh + FVector(0, 0, 14.f), AlongY); break; // meat haunch
		case 7: PTSetProp(Tool, Body, NoS, LogM, FVector(150.f, 9.f, 9.f), Sh + FVector(0, 10.f, 6.f), AlongY, TEXT("/Game/PrimalTribes/S8/M_PT_BoneS8.M_PT_BoneS8")); break; // long bones / tusk
		default: break;
		}
		break;
	}
	case 7: PTSetProp(Tool, Body, HR, StoneM, FVector(9.f, 8.f, 7.f), G, FRotator::ZeroRotator); break; // hammerstone
	case 8: PTSetProp(Tool, Body, HR, LogM, FVector(85.f, 3.5f, 3.5f), G + FVector(0, 0, 30.f), Shaft); break; // poking stick
	case 9: PTSetProp(Tool, Body, HR, Strip, FVector(5.f, 4.f, 20.f), G + FVector(0, 0, 8.f), FRotator::ZeroRotator); break;
	case 10: PTSetProp(Tool, Body, HR, Meat, FVector(16.f, 10.f, 10.f), G + FVector(0, 0, 4.f), FRotator::ZeroRotator); break;
	case 11: PTSetProp(Tool, Body, HR, Roll, FVector(24.f, 13.f, 13.f), G, FRotator(90.f, 0.f, 0.f)); break; // waterskin
	case 20: PTSetProp(Tool, Body, HR, StoneM, FVector(11.f, 6.f, 2.f), G, FRotator::ZeroRotator); break; // flake knife
	case 42: PTSetProp(Tool, Body, HR, LogM, FVector(210.f, 3.5f, 3.5f), G + FVector(0, 0, GPTGuardSpearZ), Shaft); PTSetProp(Tool2, Body, HR, StoneM, FVector(4.f, 3.f, 14.f), G + FVector(0, 0, GPTGuardSpearZ + 110.f), FRotator::ZeroRotator); break; // 16 Dec: the guard's spear, grounded
	case 21: PTSetProp(Tool, Body, HR, LogM, FVector(210.f, 3.5f, 3.5f), G + FVector(0, 0, 45.f), Shaft); PTSetProp(Tool2, Body, HR, StoneM, FVector(4.f, 3.f, 14.f), G + FVector(0, 0, 155.f), FRotator::ZeroRotator); break; // spear with stone point
	case 22: case 32: PTSetProp(Tool, Body, HR, LogM, FVector(210.f, 3.5f, 3.5f), G + FVector(GPTStabOff, 0, 0), FRotator::ZeroRotator); PTSetProp(Tool2, Body, HR, StoneM, FVector(14.f, 3.f, 4.f), G + FVector(GPTStabOff + FMath::Sign(GPTStabOff) * 110.f, 0, 0), FRotator::ZeroRotator); IK = 2; Grip = GPTStabOff * 0.55f; break; // 16 Dec: thrusting spear along the forearm line, point forward
	case 17: PTSetProp(Tool, Body, NoS, Cyl, FVector(38.f, 38.f, 26.f), FVector(0.f, 48.f, 14.f), FRotator::ZeroRotator, Hide); break; // hide drum on the ground in front
	case 26: PTSetProp(Tool, Body, HR, TEXT("/Game/PrimalTribes/Interiors/SM_PTI_ToyHideBall.SM_PTI_ToyHideBall"), FVector(13.f, 13.f, 13.f), G + FVector(0, 0, 4.f), FRotator::ZeroRotator); break; // routines: kids play with the stitched hide ball from the hut toys
	case 25: PTSetProp(Tool, Body, NoS, Roll, GPTBabyProp ? FVector(48.f, 22.f, 22.f) : FVector(0.01f, 0.01f, 0.01f), FVector(0.f, 22.f, 112.f), FRotator(0.f, 0.f, 0.f)); break; // baby in a hide bundle
	default: break;
	}
	if (UPTPersonAnim* PA = Cast<UPTPersonAnim>(Body->GetAnimInstance())) { PA->IKMode = IK; PA->IKGrip = Grip; }
}
void APTPerson::ScenePlay(UAnimSequence* A, bool bHold, float Rate)
{
	SetAction(0); Tool->SetVisibility(false); Tool2->SetVisibility(false);
	if (UPTPersonAnim* PA = Cast<UPTPersonAnim>(Body->GetAnimInstance())) { PA->bNoLoop = bHold; PA->OneShot = nullptr; }
	PendingRate = Rate; PTPlay(A);
}
void APTPerson::SceneStop()
{
	UpdateProps(bDeadPose ? 0 : CurAction); if (BundleSK->IsVisible()) BundleClip(nullptr, false); // S30: tools back after scripted scenes. 17 Dec: only the tools of the current action (it re-showed the last meshes, so a walker kept a log or a stone stuck to the hand)
	if (UPTPersonAnim* PA = Cast<UPTPersonAnim>(Body->GetAnimInstance())) PA->bNoLoop = false;
	bMovingNow = !bMovingNow; SetMoving(!bMovingNow); // force the locomotion clip back
}
int32 APTPerson::SoundEvents(float Dt)
{
	int32 Ev = 0;
	if (!Body || bDeadPose || CombatMode) return 0;
	// footsteps: a foot lands when its bone drops back to its lowest height after being lifted
	if (LocoMode != 0)
	{
		const float Sc = FMath::Max(0.2f, (float)GetActorScale3D().X); const float Base = GetActorLocation().Z;
		static const FName FootN[2] = { TEXT("ball_l"), TEXT("ball_r") };
		for (int32 k = 0; k < 2; ++k)
		{
			const float H = Body->GetSocketLocation(FootN[k]).Z - Base;
			StepMinH[k] = FMath::Min(StepMinH[k] + 2.f * Dt, H); // the floor of the swing, relaxing slowly (slopes, crossfades)
			if (H > StepMinH[k] + 7.f * Sc) bFootUp[k] = true;
			else if (bFootUp[k] && H < StepMinH[k] + 2.5f * Sc) { bFootUp[k] = false; Ev |= 1; }
		}
	}
	else { bFootUp[0] = bFootUp[1] = false; }
	// work blows: the same clock and per-person phase as PTPersonAnim's action layer
	UPTPersonAnim* PA = Cast<UPTPersonAnim>(Body->GetAnimInstance());
	if (PA && CurAction != 0 && LocoMode == 0 && PA->MirActW > 0.6f)
	{
		const float Ph = (AgentIndex % 97) * 0.173f; const float T = PA->MirActT + Ph;
		float Hz = 0.f, Hit = 0.f; int32 Bit = 0;
		switch (CurAction) { case 1: Hz = 0.8f; Hit = 0.75f; Bit = 2; break; case 2: Hz = 2.6f; Hit = 0.5f; Bit = 4; break; case 7: Hz = 1.4f; Hit = 0.75f; Bit = 8; break; default: break; }
		if (Bit)
		{
			const float X = T * Hz - Hit;
			if (LastSndAct == CurAction && LastActX >= 0.f && FMath::FloorToInt(X) != FMath::FloorToInt(LastActX) && X > LastActX) Ev |= Bit;
			LastActX = FMath::Max(0.f, X); LastSndAct = CurAction;
		}
	}
	else LastSndAct = -1;
	return Ev;
}void APTPerson::SetAction(int32 Action, float Rate)
{
	if (Action != CurAction && GetWorld()) ActionSince = GetWorld()->GetTimeSeconds();
	CurAction = Action;
	if (UPTPersonAnim* PA = Cast<UPTPersonAnim>(Body->GetAnimInstance())) { PA->Action = Action; PA->ActRate = Rate; PA->Var = (uint32)AgentIndex; PA->CarryKind = CarryKind; }
	UpdateProps(bDeadPose ? 0 : Action);
	if (Action == 0 || (Action >= 12 && Action <= 19) || Action == 25 || Action == 26 || Action == 29 || Action == 30 || Action == 31) { if (Tool) Tool->SetVisibility(false); if (Tool2) Tool2->SetVisibility(false); if (!CombatMode && Weapon) Weapon->SetVisibility(false); }
	{ // 16 Dec: the woven basket of the outfit was always held in the arms, also while hammering, scraping or carrying poles: only idle and walking people keep it
		const bool bShowB = false; // 17 Dec: the outfit basket is welded to the arm and swings with the hand - never shown; work baskets are props
		TArray<USceneComponent*> Ch; Body->GetChildrenComponents(true, Ch);
		for (USceneComponent* K : Ch) if (USkinnedMeshComponent* S3 = Cast<USkinnedMeshComponent>(K)) if (S3->GetSkinnedAsset() && S3->GetSkinnedAsset()->GetName().Contains(TEXT("Basket"))) S3->SetVisibility(bShowB);
	}
}
static int32 GPTDieProc = 1; static FAutoConsoleVariableRef CVDieProc(TEXT("pt.die.proc"), GPTDieProc, TEXT("deaths: 1 = the body crumples and topples, then lies limp (procedural); 0 = old mannequin fall clips"));
void APTPerson::SetFaceState(uint8 Emotion, float Strength, float Talk)
{
	if (UPTFaceAnim* FA = Face ? Cast<UPTFaceAnim>(Face->GetAnimInstance()) : nullptr)
	{
		FA->Emotion = (Emotion < (uint8)EPTFaceEmotion::Count) ? (EPTFaceEmotion)Emotion : EPTFaceEmotion::Neutral;
		FA->EmotionStrength = FMath::Clamp(Strength, 0.f, 1.f);
		FA->TalkStrength = FMath::Clamp(Talk, 0.f, 1.f);
	}
}
void APTPerson::SetDead(bool bDead, int32 Variant)
{
	static const TCHAR* DeathN[6] = { TEXT("MM_Death_Front_01"), TEXT("MM_Death_Front_02"), TEXT("MM_Death_Front_03"), TEXT("MM_Death_Back_01"), TEXT("MM_Death_Left_01"), TEXT("MM_Death_Right_01") };
	bDeadPose = bDead;
	UPTPersonAnim* PA = Cast<UPTPersonAnim>(Body->GetAnimInstance());
	if (bDead)
	{
		const bool bWasCombat = CombatMode != 0; if (bWasCombat) { CombatMode = 0; CombatPhase = -1; Weapon->SetVisibility(false); BowMesh->SetVisibility(false); Quiver->SetVisibility(false); }
		const TCHAR* N = bWasCombat ? ((Variant & 1) ? TEXT("Combat_Fall_Death_Back") : TEXT("Combat_Fall_Death_Front")) : DeathN[FMath::Abs(Variant) % 6];
		UAnimSequence* D = bWasCombat ? LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("/Game/PrimalTribes/People/Anims/Combat/A_MH_%s.A_MH_%s"), N, N), nullptr, LOAD_NoWarn | LOAD_Quiet) : nullptr;
		if (!D) N = DeathN[FMath::Abs(Variant) % 6];
		if (!D) D = LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("/Game/PrimalTribes/People/Anims/S9/MH_%s.MH_%s"), N, N), nullptr, LOAD_NoWarn | LOAD_Quiet);
		SetAction(0); Tool->SetVisibility(false); Tool2->SetVisibility(false);
		if (PA) { PA->bNoLoop = true; PA->OneShot = nullptr; PA->bDieProc = GPTDieProc != 0; PA->Var = (uint32)FMath::Abs(Variant) * 2654435761u + (uint32)AgentIndex; }
		if (D && !GPTDieProc) { PendingRate = 1.f; PTPlay(D); }
		UE_LOG(LogTemp, Log, TEXT("[PTAnim] dead pose %s clip=%s skel=%s hidden=%d at %s"), *GetName(), D ? *D->GetName() : TEXT("none"), (D && D->GetSkeleton()) ? *D->GetSkeleton()->GetName() : TEXT("-"), IsHidden() ? 1 : 0, *GetActorLocation().ToCompactString());
	}
	else
	{
		if (PA) { PA->bNoLoop = false; PA->bDieProc = false; }
		LocoMode = -1; LastHealth = -1.f;
	}
}
void APTPerson::PlayHit(int32 Variant)
{
	static const TCHAR* HitN[6] = { TEXT("MM_HitReact_Front_Lgt_01"), TEXT("MM_HitReact_Front_Lgt_02"), TEXT("MM_HitReact_Front_Med_01"), TEXT("MM_HitReact_Front_Med_02"), TEXT("MM_HitReact_Back_Med_01"), TEXT("MM_HitReact_Front_Hvy_01") };
	if (bDeadPose) return;
	const TCHAR* N = HitN[FMath::Abs(Variant) % 6];
	if (UAnimSequence* H = LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("/Game/PrimalTribes/People/Anims/S9/MH_%s.MH_%s"), N, N), nullptr, LOAD_NoWarn | LOAD_Quiet))
		if (UPTPersonAnim* PA = Cast<UPTPersonAnim>(Body->GetAnimInstance())) { PA->OneShot = H; PA->OneSerial++; }
}

#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
static FAutoConsoleCommandWithWorldAndArgs GPTSkinReapply(TEXT("pt.skin.bodyset"), TEXT("S31b: pt.skin.bodyset <value factor>: set body basecolor value = face value * factor on every person now (tone trim test)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
	{
		if (A.Num()) GPTSkinBodyVal = FCString::Atof(*A[0]);
		if (W) for (TActorIterator<APTPerson> It(W); It; ++It) if (It->Body && It->Face) { float V = 1.f; if (UMaterialInterface* FM = PTFaceSkinMat(It->Face)) FM->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("Basecolor Global Value Post-Bake")), V); It->Body->SetScalarParameterValueOnMaterials(TEXT("Basecolor Global Value Post-Bake"), V * GPTSkinBodyVal); PTBodyTone(It->Body, PTFaceSkinMat(It->Face)); }
	}));
static FAutoConsoleCommandWithWorldAndArgs GPTSeamParam(TEXT("pt.seam.param"), TEXT("pt.seam.param <face|body|both> <scalar name with _ for spaces> <value>: set a skin scalar live on every person"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
	{
		if (A.Num() < 3 || !W) return; const FString N = A[1].Replace(TEXT("_"), TEXT(" ")); const float V = FCString::Atof(*A[2]);
		for (TActorIterator<APTPerson> It(W); It; ++It) { if (It->Face && A[0] != TEXT("body")) It->Face->SetScalarParameterValueOnMaterials(FName(*N), V); if (It->Body && A[0] != TEXT("face")) It->Body->SetScalarParameterValueOnMaterials(FName(*N), V); }
		UE_LOG(LogTemp, Log, TEXT("[PTSeam] %s %s=%f"), *A[0], *N, V);
	}));
static FAutoConsoleCommandWithWorldAndArgs GPTSeamShadow(TEXT("pt.seam.shadow"), TEXT("pt.seam.shadow <mode>: 1 hidden parts cast no shadow, 2 only body+face cast, 3 face casts none, 4 body casts none, 0 log only"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
	{
		if (!W) return; const int32 Md = A.Num() ? FCString::Atoi(*A[0]) : 0; int32 NLog = 0;
		for (TActorIterator<APTPerson> It(W); It; ++It)
		{
			TArray<UPrimitiveComponent*> Pc; It->GetComponents<UPrimitiveComponent>(Pc);
			const bool bLog = NLog++ < 3;
			for (UPrimitiveComponent* P : Pc)
			{
				const bool bBF = P == It->Body || P == It->Face;
				if (bLog) UE_LOG(LogTemp, Log, TEXT("[PTSeamSh] %s %s vis=%d hid=%d cast=%d hidsh=%d"), *It->GetName(), *P->GetName(), P->IsVisible(), P->bHiddenInGame, P->CastShadow, P->bCastHiddenShadow);
				if (Md == 1 && (!P->IsVisible() || P->bHiddenInGame)) { P->SetCastShadow(false); P->SetCastHiddenShadow(false); }
				if (Md == 2 && !bBF) P->SetCastShadow(false);
				if (Md == 3 && P == It->Face) P->SetCastShadow(false);
				if (Md == 4 && P == It->Body) P->SetCastShadow(false);
			}
		}
	}));
static void PTSeamDumpComp(const FString& Who, USkeletalMeshComponent* C)
{
	if (!C) return;
	UE_LOG(LogTemp, Log, TEXT("[PTSeamDump] %s %s mesh=%s nmat=%d lod=%d"), *Who, *C->GetName(), C->GetSkeletalMeshAsset() ? *C->GetSkeletalMeshAsset()->GetPathName() : TEXT("-"), C->GetNumMaterials(), C->GetPredictedLODLevel());
	const TArray<FName> SN = C->GetMaterialSlotNames();
	for (int32 i = 0; i < C->GetNumMaterials(); ++i)
	{
		UMaterialInterface* M = C->GetMaterial(i); FString Ch; for (UMaterialInterface* X = M; X; ) { Ch += X->GetName() + TEXT(" > "); UMaterialInstance* MI = Cast<UMaterialInstance>(X); X = MI ? MI->Parent.Get() : nullptr; }
		FLinearColor Mul(-1, -1, -1); float V = -1.f; UTexture* BC = nullptr; UTexture* N = nullptr;
		if (M) { M->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Basecolor Global Multiply Post-Bake")), Mul); M->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("Basecolor Global Value Post-Bake")), V); M->GetTextureParameterValue(FHashedMaterialParameterInfo(TEXT("Basecolor Baked VT")), BC); M->GetTextureParameterValue(FHashedMaterialParameterInfo(TEXT("Normal Baked VT")), N); }
		UE_LOG(LogTemp, Log, TEXT("[PTSeamDump]   slot %d %s: %s mul=(%.3f %.3f %.3f) val=%.3f BC=%s N=%s"), i, SN.IsValidIndex(i) ? *SN[i].ToString() : TEXT("?"), *Ch, Mul.R, Mul.G, Mul.B, V, BC ? *BC->GetPathName() : TEXT("-"), N ? *N->GetName() : TEXT("-"));
	}
}
static FAutoConsoleCommandWithWorldAndArgs GPTSeamDump(TEXT("pt.seam.dump"), TEXT("pt.seam.dump [n]: log face/body material chains of the n people nearest the camera"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
	{
		if (!W) return; const int32 Nn = A.Num() ? FCString::Atoi(*A[0]) : 4;
		FVector Cam = FVector::ZeroVector; if (APlayerController* PC = W->GetFirstPlayerController()) if (PC->PlayerCameraManager) Cam = PC->PlayerCameraManager->GetCameraLocation();
		TArray<APTPerson*> P; for (TActorIterator<APTPerson> It(W); It; ++It) P.Add(*It);
		P.Sort([&](const APTPerson& X, const APTPerson& Y) { return FVector::DistSquared(X.GetActorLocation(), Cam) < FVector::DistSquared(Y.GetActorLocation(), Cam); });
		for (int32 i = 0; i < FMath::Min(Nn, P.Num()); ++i) { const FString Who = FString::Printf(TEXT("%s d=%.0f"), *P[i]->GetName(), FVector::Dist(P[i]->GetActorLocation(), Cam)); PTSeamDumpComp(Who, P[i]->Face); PTSeamDumpComp(Who, P[i]->Body); }
	}));
static FAutoConsoleCommandWithWorldAndArgs GPTDbgSlot(TEXT("pt.dbg.slot"), TEXT("pt.dbg.slot <Body|Face|Torso|Legs|Feet|Acc|Acc2|Hair> <0|1>: debug-hide one part on every person"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
	{
		if (!W || A.Num() < 2) return; const bool bV = FCString::Atoi(*A[1]) != 0;
		for (TActorIterator<APTPerson> It(W); It; ++It)
			for (UActorComponent* C : It->GetComponents()) if (USceneComponent* SC = Cast<USceneComponent>(C)) if (SC->GetName() == A[0]) SC->SetHiddenInGame(!bV);
		UE_LOG(LogTemp, Log, TEXT("[PTDbg] slot %s visible=%d"), *A[0], bV ? 1 : 0);
	}));

static FAutoConsoleCommandWithWorldAndArgs GPTDbgDump(TEXT("pt.dbg.dump"), TEXT("pt.dbg.dump <radius cm>: log every person part near the camera"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
	{
		if (!W) return; const float R = A.Num() ? FCString::Atof(*A[0]) : 1500.f;
		FVector Cam = FVector::ZeroVector; if (APlayerController* PC = W->GetFirstPlayerController()) if (PC->PlayerCameraManager) Cam = PC->PlayerCameraManager->GetCameraLocation();
		for (TActorIterator<APTPerson> It(W); It; ++It)
		{
			if (It->IsHidden() || FVector::Dist(It->GetActorLocation(), Cam) > R) continue;
			FString S; for (UActorComponent* C : It->GetComponents())
			{
				if (USkeletalMeshComponent* K = Cast<USkeletalMeshComponent>(C)) S += FString::Printf(TEXT(" %s=%s(v%d lead=%s)"), *K->GetName(), K->GetSkeletalMeshAsset() ? *K->GetSkeletalMeshAsset()->GetName() : TEXT("-"), K->IsVisible() ? 1 : 0, K->LeaderPoseComponent.IsValid() ? *K->LeaderPoseComponent->GetName() : TEXT("-"));
				else if (UGroomComponent* G = Cast<UGroomComponent>(C)) S += FString::Printf(TEXT(" %s=%s(v%d)"), *G->GetName(), G->GroomAsset ? *G->GroomAsset->GetName() : TEXT("-"), G->IsVisible() ? 1 : 0);
			}
			UE_LOG(LogTemp, Log, TEXT("[PTDbg] %s agent=%d d=%.0f%s"), *It->GetName(), It->AgentIndex, FVector::Dist(It->GetActorLocation(), Cam), *S);
		}
	}));

// S15: close-range hair check. Picks a person by tribe/kind and keeps a camera on their face every frame (works while they walk).
#include "Containers/Ticker.h"
#include "PTEcosystemSubsystem.h"
#include "PTSpeciesData.h"
void PTSetViewMinClear(float V);
static void SetViewMinClear(float V) { PTSetViewMinClear(V); }
static float GPTNeckDrop = 9.f; static FAutoConsoleVariableRef CVNeckDrop(TEXT("pt.neckshot.drop"), GPTNeckDrop, TEXT("19 Dec: pt.hairshot mode 3 camera height below the head bone (cm, x scale)"));
static FTSTicker::FDelegateHandle GPTHairTick; static int32 GPTHairAgent = INDEX_NONE; static float GPTHairDist = 170.f, GPTHairYaw = 0.f; static int32 GPTHairMode = 0;
static FAutoConsoleCommandWithWorldAndArgs GPTHairShot(TEXT("pt.hairshot"), TEXT("pt.hairshot <tribe> <0 man|1 woman|2 child> [dist cm] [yaw off] [nth] [mode 0 head|1 face|2 body|3 neck] ; pt.hairshot -1 = stop"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
	{
		UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr; if (!E) return;
		const int32 T = A.Num() ? FCString::Atoi(*A[0]) : 0;
		if (GPTHairTick.IsValid()) { FTSTicker::GetCoreTicker().RemoveTicker(GPTHairTick); GPTHairTick.Reset(); }
		if (T < 0) { GPTHairAgent = INDEX_NONE; SetViewMinClear(140.f); return; }
		const int32 K = A.Num() > 1 ? FCString::Atoi(*A[1]) : 0; GPTHairDist = A.Num() > 2 ? FCString::Atof(*A[2]) : 170.f; GPTHairYaw = A.Num() > 3 ? FCString::Atof(*A[3]) : 0.f; int32 Nth = A.Num() > 4 ? FCString::Atoi(*A[4]) : 0; GPTHairMode = A.Num() > 5 ? FCString::Atoi(*A[5]) : 0; SetViewMinClear(GPTHairMode ? 15.f : 140.f);
		GPTHairAgent = INDEX_NONE;
		for (TActorIterator<APTPerson> It(W); It; ++It)
		{
			const int32 i = It->AgentIndex; if (It->IsHidden() || !E->GetAgents().IsValidIndex(i)) continue; const FPTAgent& Ag = E->GetAgents()[i];
			if (!Ag.bAlive || Ag.Tribe != T) continue;
			if (E->Posed.Num() && !E->Posed.Contains(i)) continue; // S17: when a group is posed, pick from it (it stands where the pose camera loaded the ground)
			const bool bKid = E->FamChild(i); const int32 Kind = bKid ? 2 : Ag.bFemale ? 1 : 0; if (Kind != K) continue;
			if (Nth-- > 0) continue; GPTHairAgent = i; break;
		}
		if (GPTHairAgent == INDEX_NONE) { SetViewMinClear(140.f); UE_LOG(LogTemp, Warning, TEXT("[PTHair] no person tribe=%d kind=%d"), T, K); return; }
		TWeakObjectPtr<UPTEcosystemSubsystem> WE = E;
		GPTHairTick = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WE](float) -> bool
		{
			UPTEcosystemSubsystem* E2 = WE.Get(); if (!E2 || !E2->GetAgents().IsValidIndex(GPTHairAgent)) return false;
			const FPTAgent& Ag = E2->GetAgents()[GPTHairAgent];
			FVector Head = Ag.Pos + FVector(0, 0, 150.f * Ag.Scale);
			if (E2->GetWorld()) for (TActorIterator<APTPerson> It(E2->GetWorld()); It; ++It) if (It->AgentIndex == GPTHairAgent && It->Body) { Head = It->Body->GetSocketLocation(TEXT("head")); break; }
			const float HZ = FMath::Max(30.f, Head.Z - Ag.Pos.Z);
			if (GPTHairMode == 1) { const float FZ = HZ + 8.f * Ag.Scale; SetViewMinClear(FMath::Min(140.f, FZ - 15.f)); /* S22: short kids (Floresiensis) */ E2->ViewPointAt(FVector(Head.X, Head.Y, Ag.Pos.Z), GPTHairDist, FZ, Ag.Yaw + 180.f + GPTHairYaw, FZ); } // S18: child-eye level, looks straight at the face
			else if (GPTHairMode == 2) { const float MZ = FMath::Max(60.f, HZ * 0.62f); E2->ViewPointAt(FVector(Head.X, Head.Y, Ag.Pos.Z), GPTHairDist, MZ, Ag.Yaw + 180.f + GPTHairYaw, MZ); } // S18: full-body, level camera at mid height
			else if (GPTHairMode == 3) { const float NZ = HZ - GPTNeckDrop * Ag.Scale; SetViewMinClear(10.f); E2->ViewPointAt(FVector(Head.X, Head.Y, Ag.Pos.Z), GPTHairDist, NZ, Ag.Yaw + 180.f + GPTHairYaw, NZ); } // 19 Dec: neck/collar close-up, level camera at the neck join
			else E2->ViewPointAt(FVector(Head.X, Head.Y, Ag.Pos.Z), GPTHairDist, HZ + 10.f, Ag.Yaw + 180.f + GPTHairYaw, HZ);
			return true;
		}));
		const FPTAgent& Ag = E->GetAgents()[GPTHairAgent];
		FString S; for (TActorIterator<APTPerson> It(W); It; ++It) if (It->AgentIndex == GPTHairAgent)
			for (UActorComponent* C : It->GetComponents()) if (UGroomComponent* G = Cast<UGroomComponent>(C)) { S += FString::Printf(TEXT(" %s=%s(v%d hid%d)"), *G->GetName(), G->GroomAsset ? *G->GroomAsset->GetName() : TEXT("-"), G->IsVisible() ? 1 : 0, G->bHiddenInGame ? 1 : 0); if (G->GroomAsset) { int32 NN = 0, NP = 0; for (int32 g = 0; UNiagaraComponent* NC = G->GetNiagaraComponent(g); ++g) { ++NN; if (NC->IsPaused()) ++NP; } const FVector HB = It->Body ? It->Body->GetSocketLocation(TEXT("head")) : It->GetActorLocation(); const FVector Fwd = It->GetActorForwardVector(); const FBoxSphereBounds Bo = G->Bounds; const FVector D = Bo.Origin - HB; S += FString::Printf(TEXT("[sim%d local%d ovr%d niagara%d paused%d boundOff fwd%+.1f up%+.1f r%.1f faceLOD%d bind%d]"), G->SimulationSettings.SolverSettings.bEnableSimulation ? 1 : 0, G->SimulationSettings.SimulationSetup.bLocalSimulation ? 1 : 0, G->SimulationSettings.bOverrideSettings ? 1 : 0, NN, NP, FVector::DotProduct(D, Fwd), D.Z, Bo.SphereRadius, It->Face ? It->Face->GetForcedLOD() : -1, G->BindingAsset ? 1 : 0); if (G->GetName() == TEXT("Hair")) { const FTransform RH = G->GetRelativeTransform(); const FTransform RF = It->Face ? It->Face->GetRelativeTransform() : FTransform::Identity; const FTransform RB = It->Body ? It->Body->GetRelativeTransform() : FTransform::Identity; const FVector FH = It->Face ? It->Face->GetSocketLocation(TEXT("head")) : FVector::ZeroVector; S += FString::Printf(TEXT("{hairRel loc %s rot %s scale %s | faceRel loc %s rot %s scale %s parent %s | bodyScale %s | faceHead-bodyHead %s | attach %s:%s}"), *RH.GetLocation().ToCompactString(), *RH.Rotator().ToCompactString(), *RH.GetScale3D().ToCompactString(), *RF.GetLocation().ToCompactString(), *RF.Rotator().ToCompactString(), *RF.GetScale3D().ToCompactString(), It->Face && It->Face->GetAttachParent() ? *It->Face->GetAttachParent()->GetName() : TEXT("-"), *RB.GetScale3D().ToCompactString(), *(FH - HB).ToCompactString(), *G->GetAttachParent()->GetName(), *G->GetAttachSocketName().ToString()); } } }
		UE_LOG(LogTemp, Log, TEXT("[PTHair] tribe=%d kind=%d agent=%d %s age=%.0f speed=%.0f%s"), T, K, GPTHairAgent, *E->FamName(GPTHairAgent), Ag.AgeDays, Ag.Speed, *S);
	}));
#include "GroomAsset.h"
static FAutoConsoleCommandWithWorldAndArgs GPTDbgHairLod(TEXT("pt.dbg.hairlod"), TEXT("pt.dbg.hairlod <forced LOD, -1 auto>: force a groom LOD on every person and log the LOD setup of each groom asset"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
	{
		if (!W) return; const int32 L = A.Num() ? FCString::Atoi(*A[0]) : -1; TSet<FString> Seen;
		for (TActorIterator<APTPerson> It(W); It; ++It)
			for (UActorComponent* C : It->GetComponents()) if (UGroomComponent* G = Cast<UGroomComponent>(C))
			{
				if (!G->GroomAsset) continue;
				if (A.Num()) G->SetForcedLOD(L);
				const FString N = G->GroomAsset->GetName(); if (Seen.Contains(N)) continue; Seen.Add(N);
				FString S; const TArray<FHairGroupsLOD>& GL = G->GroomAsset->GetHairGroupsLOD();
				for (int32 g = 0; g < GL.Num(); ++g) { S += FString::Printf(TEXT(" g%d:"), g); for (int32 k = 0; k < GL[g].LODs.Num(); ++k) S += FString::Printf(TEXT("[%d t%d sd%.2f vis%d]"), k, (int32)GL[g].LODs[k].GeometryType, GL[g].LODs[k].ScreenSize, GL[g].LODs[k].bVisible ? 1 : 0); }
				UE_LOG(LogTemp, Log, TEXT("[PTHairLOD] %s cards=%d%s"), *N, G->GroomAsset->GetHairGroupsCards().Num(), *S);
			}
	}));
static FAutoConsoleCommandWithWorldAndArgs GPTDbgHairReset(TEXT("pt.dbg.hairreset"), TEXT("pt.dbg.hairreset: restart strand sim on every person"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (!W) return; int32 n = 0; for (TActorIterator<APTPerson> It(W); It; ++It) { It->ResetHairSim(); ++n; } UE_LOG(LogTemp, Log, TEXT("[PTHair] reset %d"), n); }));
static FAutoConsoleCommandWithWorldAndArgs GPTDbgFaceBones(TEXT("pt.dbg.facebones"), TEXT("pt.dbg.facebones [filter]: log the face mesh bones of the first visible person"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (!W) return; TSet<FString> Seen;
		for (TActorIterator<APTPerson> It(W); It; ++It) { USkeletalMeshComponent* F = It->Face; if (!F || !F->GetSkeletalMeshAsset() || Seen.Contains(F->GetSkeletalMeshAsset()->GetName())) continue; Seen.Add(F->GetSkeletalMeshAsset()->GetName());
			FString S; int32 n = F->GetNumBones(); for (int32 i = 0; i < n; ++i) { const FString B = F->GetBoneName(i).ToString(); if (!A.Num() || B.Contains(A[0])) S += B + TEXT(" "); }
			UE_LOG(LogTemp, Log, TEXT("[PTFace] %s bones=%d morphs=%d attachparent=%s : %s"), *F->GetSkeletalMeshAsset()->GetName(), n, F->GetSkeletalMeshAsset()->GetMorphTargets().Num(), F->GetAttachParent() ? *F->GetAttachParent()->GetName() : TEXT("-"), *S.Left(3000)); } }));


// S21: "ChildFace" morph target built on the ORIGINAL face meshes (same vertices, so every groom binding keeps working).
// Same shape as the Blender v4 child morph (keira\s20\childface.py): bigger eyes, small upturned nose, short soft jaw, no brow ridge, full cheeks, rounder cranium.
#include "Animation/MorphTarget.h"
#include "SkeletalMeshTypes.h"      // FSkinnedMeshComponentRecreateRenderStateContext
#include "UObject/UObjectIterator.h"
#if WITH_EDITORONLY_DATA
#include "Rendering/SkeletalMeshModel.h"
#include "Rendering/SkeletalMeshLODModel.h"
#endif
static int32 GPTChildMorphBuilt = 0;
// step 8: ResetCPUData is protected; a derived helper may name it through a member pointer, so the buffers rebuild with the new morph
struct FPTMorphBufReset : FMorphTargetVertexInfoBuffers { static void Reset(FMorphTargetVertexInfoBuffers& B) { void (FMorphTargetVertexInfoBuffers::*F)() = &FPTMorphBufReset::ResetCPUData; (B.*F)(); } };
static bool PTBuildChildMorph(USkeletalMesh* SM)
{
#if WITH_EDITORONLY_DATA
	if (!SM || SM->FindMorphTarget(TEXT("ChildFace2"))) return false; // S31: ChildFace2 = the neck-masked rebuild (the baked ChildFace in the assets still has the collar lift)
	FSkeletalMeshModel* IM = SM->GetImportedModel(); if (!IM || !IM->LODModels.Num()) return false;
	const FReferenceSkeleton& RS = SM->GetRefSkeleton(); const TArray<FTransform>& RP = RS.GetRefBonePose();
	TArray<FTransform> CS; CS.SetNum(RP.Num());
	for (int32 i = 0; i < RP.Num(); ++i) { const int32 Pa = RS.GetParentIndex(i); CS[i] = Pa == INDEX_NONE ? RP[i] : RP[i] * CS[Pa]; }
	auto BP = [&](const TCHAR* N, bool& bOk) { const int32 i = RS.FindBoneIndex(N); if (i == INDEX_NONE) { bOk = false; return FVector::ZeroVector; } return CS[i].GetLocation(); };
	bool bOk = true; const FVector EL = BP(TEXT("FACIAL_L_Eye"), bOk), ER = BP(TEXT("FACIAL_R_Eye"), bOk), NT = BP(TEXT("FACIAL_C_NoseTip"), bOk);
	if (!bOk) { UE_LOG(LogTemp, Warning, TEXT("[PTMorph] %s: landmark bones missing"), *SM->GetName()); return false; }
	const float D = (EL - ER).Size(); const FVector EC = (EL + ER) * 0.5f; const FVector U(0, 0, 1);
	const FVector Fw = FVector(NT.X - EC.X, NT.Y - EC.Y, 0).GetSafeNormal(); const FVector Lt = FVector::CrossProduct(U, Fw).GetSafeNormal();
	const FVector HC = EC - Fw * 0.95f * D - U * 0.2f * D, MO = NT - U * 0.62f * D, NB = NT - Fw * 0.42f * D + U * 0.05f * D;
	auto G = [](float X, float S) { return FMath::Exp(-(X * X) / (2.f * S * S)); };
	auto SmS = [](float A, float B, float X) { const float T = FMath::Clamp((X - A) / (B - A), 0.f, 1.f); return T * T * (3.f - 2.f * T); };
	auto Deform = [&](const FVector& P) -> FVector
	{
		FVector Q = P; const float fwd = FVector::DotProduct(P - HC, Fw) / D, up = FVector::DotProduct(P - EC, U) / D, lat = FVector::DotProduct(P - EC, Lt) / D;
		const float front = SmS(0.2f, 0.9f, fwd);
		for (const FVector& E : { EL, ER }) Q += (P - E) * 0.09f * G((P - E).Size(), 0.42f * D);
		const float wn = G((P - NT).Size(), 0.55f * D) * front; Q += (NB - P) * 0.28f * wn; Q += U * 0.10f * D * G((P - NT).Size(), 0.3f * D) * front;
		const float h = SmS(0.f, 1.6f, FVector::DotProduct(MO - P, U) / D) * front * SmS(-0.2f, 0.5f, fwd);
		Q += U * 0.22f * D * h - Fw * 0.14f * D * h - Lt * lat * D * 0.12f * h;
		const float wb = SmS(0.15f, 0.45f, up) * (1.f - SmS(0.9f, 1.4f, up)) * SmS(0.5f, 1.0f, fwd); Q -= Fw * 0.09f * D * wb;
		for (const float Sg : { 1.f, -1.f }) { const FVector C = EC - U * 0.75f * D + Lt * Sg * 0.62f * D + Fw * 0.1f * D; const float w = G((P - C).Size(), 0.5f * D); const FVector R = FVector(P.X - HC.X, P.Y - HC.Y, 0).GetSafeNormal(); Q += R * 0.07f * D * w; }
		Q += (P - HC) * 0.05f * SmS(0.5f, 1.6f, up);
		return P + (Q - P) * SmS(-3.0f, -2.1f, up); // S31 neck seam: the chin-shortening term had no lower falloff and lifted/squeezed the whole throat and collar ring of the face mesh off the body (slit/seam at the base of the neck); fade every delta out between just under the chin and mid-neck
	};
	UMorphTarget* MT = NewObject<UMorphTarget>(SM, TEXT("ChildFace2"));
	int32 NTot = 0;
	for (int32 L = 0; L < IM->LODModels.Num(); ++L)
	{
		FSkeletalMeshLODModel& LM = IM->LODModels[L]; TArray<FMorphTargetDelta> Ds;
		for (const FSkelMeshSection& Sec : LM.Sections)
			for (int32 v = 0; v < Sec.SoftVertices.Num(); ++v)
			{
				const FVector P = (FVector)Sec.SoftVertices[v].Position; const FVector Dl = Deform(P) - P;
				if (Dl.SizeSquared() < 1e-6f) continue;
				FMorphTargetDelta Dt; Dt.PositionDelta = (FVector3f)Dl; Dt.TangentZDelta = FVector3f::ZeroVector; Dt.SourceIdx = Sec.BaseVertexIndex + v; Ds.Add(Dt);
			}
		MT->PopulateDeltas(Ds, L, LM.Sections, false, false);
		NTot += Ds.Num();
	}

	{
		// Components already using this face (level actors, the editor world's copies during PIE) must drop their render state while the mesh
		// changes, else their scene proxies keep the old morph buffers: "Ensure condition failed: MorphTargetWeights.Num() == ...GetNumMorphs()".
		FSkinnedMeshComponentRecreateRenderStateContext RecreateCtx(SM, false);
		SM->ReleaseResources(); // release and re-init are queued in order on the render thread
		SM->RegisterMorphTarget(MT, false);
		SM->InitMorphTargets();
		// step 8: the GPU morph buffers are only rebuilt when their CPU data is reset - otherwise they kept the 1 baked morph and ChildFace2 never
		// reached the GPU (weights 2 vs buffers 1: the first-frame "MorphTargetWeights.Num() == ...GetNumMorphs()" ensure). Wait for the release first.
		FlushRenderingCommands();
		if (FSkeletalMeshRenderData* RD = SM->GetResourceForRendering()) for (FSkeletalMeshLODRenderData& LD : RD->LODRenderData) FPTMorphBufReset::Reset(LD.MorphTargetVertexInfoBuffers);
		SM->InitResources();
		// step 8 (first-frame morph ensure): the weight arrays must grow by the new target BEFORE the context above re-creates the render
		// state on scope exit - resizing them after it sent one frame with N weights against N+1 morph buffers. Followers (leader pose) too.
		const int32 NMorph = SM->GetMorphTargets().Num();
		for (TObjectIterator<USkinnedMeshComponent> It; It; ++It)
			if (It->GetSkinnedAsset() == SM && !It->IsTemplate()) { It->MorphTargetWeights.SetNumZeroed(NMorph); if (USkeletalMeshComponent* SK = Cast<USkeletalMeshComponent>(*It)) if (SK->IsRegistered()) SK->InitAnim(true); }
	}
	++GPTChildMorphBuilt;
	UE_LOG(LogTemp, Log, TEXT("[PTMorph] %s ChildFace built: %d deltas over %d LODs (eye dist %.2f cm)"), *SM->GetName(), NTot, IM->LODModels.Num(), D);
	return true;
#else
	return false;
#endif
}
void PTBuildChildMorphs(const UPTPeopleLooks* PL)
{
	if (!PL) return; TSet<USkeletalMesh*> Done;
	for (const FPTPersonLook& L : PL->Looks) if (USkeletalMesh* F = L.Face.LoadSynchronous()) if (!Done.Contains(F)) { Done.Add(F); PTBuildChildMorph(F); }
}

// S22: bake ChildFace into the face ASSETS (mesh description morph attribute, then rebuild) so packaged builds have it. Editor only; run from a Python commandlet then save.
#if WITH_EDITOR
#include "MeshDescription.h"
#include "SkeletalMeshAttributes.h"
static bool PTBakeChildMorph(USkeletalMesh* SM)
{
	if (!SM) return false;
	const FReferenceSkeleton& RS = SM->GetRefSkeleton(); const TArray<FTransform>& RP = RS.GetRefBonePose();
	TArray<FTransform> CS; CS.SetNum(RP.Num());
	for (int32 i = 0; i < RP.Num(); ++i) { const int32 Pa = RS.GetParentIndex(i); CS[i] = Pa == INDEX_NONE ? RP[i] : RP[i] * CS[Pa]; }
	auto BP = [&](const TCHAR* N, bool& bOk) { const int32 i = RS.FindBoneIndex(N); if (i == INDEX_NONE) { bOk = false; return FVector::ZeroVector; } return CS[i].GetLocation(); };
	bool bOk = true; const FVector EL = BP(TEXT("FACIAL_L_Eye"), bOk), ER = BP(TEXT("FACIAL_R_Eye"), bOk), NT = BP(TEXT("FACIAL_C_NoseTip"), bOk);
	if (!bOk) { UE_LOG(LogTemp, Warning, TEXT("[PTMorph] %s: landmark bones missing"), *SM->GetName()); return false; }
	const float D = (EL - ER).Size(); const FVector EC = (EL + ER) * 0.5f; const FVector U(0, 0, 1);
	const FVector Fw = FVector(NT.X - EC.X, NT.Y - EC.Y, 0).GetSafeNormal(); const FVector Lt = FVector::CrossProduct(U, Fw).GetSafeNormal();
	const FVector HC = EC - Fw * 0.95f * D - U * 0.2f * D, MO = NT - U * 0.62f * D, NB = NT - Fw * 0.42f * D + U * 0.05f * D;
	auto G = [](float X, float S) { return FMath::Exp(-(X * X) / (2.f * S * S)); };
	auto SmS = [](float A, float B, float X) { const float T = FMath::Clamp((X - A) / (B - A), 0.f, 1.f); return T * T * (3.f - 2.f * T); };
	auto Deform = [&](const FVector& P) -> FVector
	{
		FVector Q = P; const float fwd = FVector::DotProduct(P - HC, Fw) / D, up = FVector::DotProduct(P - EC, U) / D, lat = FVector::DotProduct(P - EC, Lt) / D;
		const float front = SmS(0.2f, 0.9f, fwd);
		for (const FVector& E : { EL, ER }) Q += (P - E) * 0.09f * G((P - E).Size(), 0.42f * D);
		const float wn = G((P - NT).Size(), 0.55f * D) * front; Q += (NB - P) * 0.28f * wn; Q += U * 0.10f * D * G((P - NT).Size(), 0.3f * D) * front;
		const float h = SmS(0.f, 1.6f, FVector::DotProduct(MO - P, U) / D) * front * SmS(-0.2f, 0.5f, fwd);
		Q += U * 0.22f * D * h - Fw * 0.14f * D * h - Lt * lat * D * 0.12f * h;
		const float wb = SmS(0.15f, 0.45f, up) * (1.f - SmS(0.9f, 1.4f, up)) * SmS(0.5f, 1.0f, fwd); Q -= Fw * 0.09f * D * wb;
		for (const float Sg : { 1.f, -1.f }) { const FVector C = EC - U * 0.75f * D + Lt * Sg * 0.62f * D + Fw * 0.1f * D; const float w = G((P - C).Size(), 0.5f * D); const FVector R = FVector(P.X - HC.X, P.Y - HC.Y, 0).GetSafeNormal(); Q += R * 0.07f * D * w; }
		Q += (P - HC) * 0.05f * SmS(0.5f, 1.6f, up);
		return P + (Q - P) * SmS(-3.0f, -2.1f, up); // S31 neck seam: the chin-shortening term had no lower falloff and lifted/squeezed the whole throat and collar ring of the face mesh off the body (slit/seam at the base of the neck); fade every delta out between just under the chin and mid-neck
	};
	int32 NL = 0, NV = 0;
	for (int32 L = 0; L < SM->GetLODNum(); ++L)
	{
		FMeshDescription* MD = SM->GetMeshDescription(L); if (!MD) continue;
		FSkeletalMeshAttributes A(*MD);
		if (!A.GetMorphTargetNames().Contains(FName(TEXT("ChildFace")))) A.RegisterMorphTargetAttribute(FName(TEXT("ChildFace")), false);
		TVertexAttributesRef<FVector3f> MP = A.GetVertexMorphPositionDelta(FName(TEXT("ChildFace")));
		TVertexAttributesConstRef<FVector3f> Pos = A.GetVertexPositions();
		for (const FVertexID V : MD->Vertices().GetElementIDs()) { const FVector P = (FVector)Pos[V]; MP[V] = (FVector3f)(Deform(P) - P); ++NV; }
		SM->CommitMeshDescription(L); ++NL;
	}
	if (!NL) { UE_LOG(LogTemp, Warning, TEXT("[PTBake] %s: no mesh descriptions"), *SM->GetName()); return false; }
	SM->Build(); SM->PostEditChange(); SM->MarkPackageDirty();
	UE_LOG(LogTemp, Log, TEXT("[PTBake] %s baked ChildFace: %d LODs, %d verts, morphs now %d"), *SM->GetName(), NL, NV, SM->GetMorphTargets().Num());
	return true;
}
static FAutoConsoleCommand GPTBakeChild(TEXT("pt.bakechildmorph"), TEXT("S22 editor: bake the ChildFace morph into every face mesh asset in DA_PeopleLooks (save afterwards)"), FConsoleCommandDelegate::CreateLambda([]()
{
	const UPTPeopleLooks* PL = LoadObject<UPTPeopleLooks>(nullptr, TEXT("/Game/PrimalTribes/People/DA_PeopleLooks.DA_PeopleLooks"));
	if (!PL) { UE_LOG(LogTemp, Warning, TEXT("[PTBake] no DA_PeopleLooks")); return; }
	TSet<USkeletalMesh*> Done;
	for (const FPTPersonLook& L : PL->Looks) if (USkeletalMesh* F = L.Face.LoadSynchronous()) if (!Done.Contains(F)) { Done.Add(F); PTBakeChildMorph(F); UE_LOG(LogTemp, Log, TEXT("[PTBakePath] %s"), *F->GetPathName()); }
}));
#endif

// ---- demo combat (helpers\combat v1) ----
static float GCbW[6] = { -9.f, 2.5f, 0.f, 90.f, 0.f, 0.f }; // weapon on hand_r: loc xyz, rot pitch yaw roll (prop +X along the shaft -> hand Z, like the old spear)
static float GCbB[6] = { 9.f, -2.5f, 0.f, 0.f, 0.f, 0.f };  // bow on hand_l
static float GCbQ[6] = { 0.f, -16.f, 0.f, -65.f, 0.f, 0.f };  // quiver on spine_04
static FAutoConsoleCommand GCbSet(TEXT("pt.cb.set"), TEXT("pt.cb.set <w|b|q> x y z pitch yaw roll: combat prop placement"), FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& A)
{ if (A.Num() < 7) return; float* T = A[0] == TEXT("b") ? GCbB : A[0] == TEXT("q") ? GCbQ : GCbW; for (int32 k = 0; k < 6; ++k) T[k] = FCString::Atof(*A[k + 1]); UE_LOG(LogTemp, Log, TEXT("[PTCombat] %s = %.1f %.1f %.1f / %.1f %.1f %.1f"), *A[0], T[0], T[1], T[2], T[3], T[4], T[5]); }));
static UAnimSequence* PTCbClip(const TCHAR* N)
{
	static TMap<FString, UAnimSequence*> C; if (UAnimSequence** F = C.Find(N)) return *F;
	UAnimSequence* S = LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("/Game/PrimalTribes/People/Anims/Combat/A_MH_Combat_%s.A_MH_Combat_%s"), N, N), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!S) S = LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("/Game/PrimalTribes/Props/Combat/%s.%s"), N, N), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (S) S->AddToRoot(); C.Add(N, S); if (!S) UE_LOG(LogTemp, Warning, TEXT("[PTCombat] missing clip %s"), N); return S;
}
static FTransform PTCbXf(const float* T) { return FTransform(FRotator(T[3], T[4], T[5]), FVector(T[0], T[1], T[2])); }
void APTPerson::CombatOneShot(const TCHAR* Clip)
{
	if (UAnimSequence* H = PTCbClip(Clip)) if (UPTPersonAnim* PA = Cast<UPTPersonAnim>(Body->GetAnimInstance())) { PA->OneShot = H; PA->OneSerial++; }
}
int32 APTPerson::CombatTick(int32 Mode, float Dt, float Speed, int32 Var)
{
	if (Mode != CombatMode)
	{
		CombatMode = Mode; CombatPhase = -1; CombatT = 0.f;
		Weapon->SetVisibility(false); Quiver->SetVisibility(false); BowMesh->SetVisibility(false);
		if (Mode == 0) { if (UPTPersonAnim* PA = Cast<UPTPersonAnim>(Body->GetAnimInstance())) PA->bNoLoop = false; LocoMode = -1; SetSpeed(Speed); return 0; }
		SetAction(0);
		if (Mode <= 3)
		{
			const TCHAR* WN = Mode == 1 ? TEXT("SM_Spear_Flint") : Mode == 2 ? TEXT("SM_Club_Stone") : TEXT("SM_Club_Wood");
			if (UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/PrimalTribes/Props/Combat/%s.%s"), WN, WN), nullptr, LOAD_NoWarn | LOAD_Quiet)) { Weapon->SetStaticMesh(M); Weapon->SetVisibility(true); }
		}
		else
		{
			if (USkeletalMesh* B = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/PrimalTribes/Props/Combat/SK_Bow_Self.SK_Bow_Self"), nullptr, LOAD_NoWarn | LOAD_Quiet)) { BowMesh->SetSkeletalMesh(B); BowMesh->SetVisibility(true); }
			UStaticMesh* Q = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/PrimalTribes/Props/Combat/SM_Quiver_Hide.SM_Quiver_Hide"), nullptr, LOAD_NoWarn | LOAD_Quiet); if (Q) { Quiver->SetStaticMesh(Q); Quiver->SetVisibility(true); }
		}
	}
	if (!Mode) return 0;
	Weapon->SetRelativeTransform(PTCbXf(GCbW)); BowMesh->SetRelativeTransform(PTCbXf(GCbB)); Quiver->SetRelativeTransform(PTCbXf(GCbQ));
	if (CurAction != 0) SetAction(0);
	if (Mode <= 3) { Weapon->SetVisibility(true); } // SetAction/UpdateProps only touch Tool/Tool2
	int32 Ret = 0; const bool bMove = Speed > 40.f;
	if (bMove)
	{
		const bool bRun = Speed > 260.f;
		const int32 Ph = bRun ? 10 : 11;
		if (CombatPhase != Ph) { CombatPhase = Ph; UAnimSequence* A = (bRun && Mode <= 3) ? PTCbClip(TEXT("Run_Charge_Spear")) : nullptr; if (!A && Cur) A = bRun && !Cur->RunAnim.IsNull() ? Cur->RunAnim.LoadSynchronous() : Cur->WalkAnim.LoadSynchronous(); if (A) PTPlay(A); }
		PTRate(FMath::Clamp(Speed / ((bRun && Mode <= 3) ? 550.f : bRun && Cur ? FMath::Max(1.f, Cur->RunSpeed) : Cur ? FMath::Max(1.f, Cur->WalkSpeed) : 150.f) / FMath::Max(0.2f, (float)GetActorScale3D().X), 0.8f, 1.6f));
		return 0;
	}
	CombatT += Dt;
	if (Mode <= 3)
	{
		if (CombatPhase != 1) { CombatPhase = 1; if (UAnimSequence* A = PTCbClip(TEXT("Combat_Idle_Spear"))) PTPlay(A); PTRate(1.f); CombatT = 0.f; CombatNext = 0.3f + (Var % 7) * 0.12f; }
		if (CombatT > CombatNext)
		{
			CombatT = 0.f; ++CombatSwing; CombatNext = 1.4f + ((Var + CombatSwing) % 5) * 0.22f;
			CombatOneShot(Mode == 1 ? ((CombatSwing % 4 == 3) ? TEXT("Block_Shield_Arm") : TEXT("Spear_Thrust")) : ((CombatSwing % 2) ? TEXT("Club_Swing_Overhead") : TEXT("Club_Swing_Side")));
			Ret = 2;
		}
		return Ret;
	}
	// archer: nock -> draw -> release, about 2.6 s per arrow
	UAnimSequence* Nock = PTCbClip(TEXT("Arrow_Nock")); UAnimSequence* Draw = PTCbClip((Var % 3 == 1) ? TEXT("Bow_Draw_Kneel") : TEXT("Bow_Draw_Aim")); UAnimSequence* Rel = PTCbClip(TEXT("Bow_Release"));
	auto BowPlay = [this](const TCHAR* N) { if (UAnimSequence* S = PTCbClip(N)) BowMesh->PlayAnimation(S, false); };
	if (!Nock || !Draw || !Rel) return 0;
	if (CombatPhase < 1 || CombatPhase > 3) { CombatPhase = 1; CombatT = -(Var % 5) * 0.3f; PTPlay(Nock); PTRate(1.f); BowPlay(TEXT("A_Bow_Rest")); }
	else if (CombatPhase == 1 && CombatT > Nock->GetPlayLength() - 0.05f) { CombatPhase = 2; CombatT = 0.f; PTPlay(Draw); BowPlay(TEXT("A_Bow_Draw")); }
	else if (CombatPhase == 2 && CombatT > Draw->GetPlayLength() - 0.05f) { CombatPhase = 3; CombatT = 0.f; PTPlay(Rel); BowPlay(TEXT("A_Bow_Release")); Ret = 1; }
	else if (CombatPhase == 3 && CombatT > Rel->GetPlayLength() - 0.05f) { CombatPhase = 1; CombatT = 0.f; PTPlay(Nock); BowPlay(TEXT("A_Bow_Rest")); }
	return Ret;
}

// ---- demo birth pack (helpers\birth v1) ----
static int32 GPTPregMorph = 1; static FAutoConsoleVariableRef CVPregMorph(TEXT("pt.preg.morph"), GPTPregMorph, TEXT("demo: pregnant women use the morph body + garments (birth pack)"));
static USkeletalMesh* PTPregVariant(USkeletalMesh* M)
{
	if (!M) return nullptr; const FString N = M->GetName(); FString P;
	if (N.StartsWith(TEXT("SKM_MH_")) && N.EndsWith(TEXT("_BodyMesh"))) P = TEXT("SK_MH_") + N.Mid(7, N.Len() - 7 - 9) + TEXT("_Pregnant");
	else if (N.StartsWith(TEXT("G_"))) P = N + TEXT("_Preg"); else return nullptr;
	static TMap<FString, USkeletalMesh*> C; if (USkeletalMesh** F = C.Find(P)) return *F;
	USkeletalMesh* R = LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("/Game/PrimalTribes/People/Preg/%s.%s"), *P, *P), nullptr, LOAD_NoWarn | LOAD_Quiet); if (R) R->AddToRoot(); C.Add(P, R); return R;
}
void APTPerson::ApplyPregMesh(float G)
{
	const bool bOn = G > 0.01f && GPTPregMorph != 0;
	USkeletalMeshComponent* Cs[3] = { Body, Torso, Legs };
	for (int32 k = 0; k < 3; ++k)
	{
		if (!Cs[k]) continue;
		if (bOn && !PregOrig[k]) { USkeletalMesh* CurM = Cs[k]->GetSkeletalMeshAsset(); if (USkeletalMesh* V = PTPregVariant(CurM)) { PregOrig[k] = CurM; TArray<UMaterialInterface*> OldM = Cs[k]->GetMaterials(); Cs[k]->SetSkeletalMesh(V, false); for (int32 m = 0; m < Cs[k]->GetNumMaterials(); ++m) if (OldM.Num()) Cs[k]->SetMaterial(m, OldM[FMath::Min(m, OldM.Num() - 1)]); if (k) Cs[k]->SetLeaderPoseComponent(Body); } }
		else if (!bOn && PregOrig[k]) { Cs[k]->SetSkeletalMesh(PregOrig[k], false); if (k) Cs[k]->SetLeaderPoseComponent(Body); PregOrig[k] = nullptr; }
	}
	{ const bool bWas = bPregMesh; bPregMesh = PregOrig[0] != nullptr; if (bWas != bPregMesh) LocoMode = -1; }
	if (bPregMesh && !Body->GetAnimInstance()) EnsureAnim();
	const float E = G <= 0.33f ? G / 0.33f : G <= 0.66f ? 1.f - (G - 0.33f) / 0.33f : 0.f;
	const float Mi = G <= 0.33f ? 0.f : G <= 0.66f ? (G - 0.33f) / 0.33f : 1.f - (G - 0.66f) / 0.34f;
	const float La = G <= 0.66f ? 0.f : (G - 0.66f) / 0.34f;
	for (int32 k = 0; k < 3; ++k) if (Cs[k] && PregOrig[k]) { Cs[k]->SetMorphTarget(TEXT("PT_Preg_Early"), bOn ? E : 0.f); Cs[k]->SetMorphTarget(TEXT("PT_Preg_Mid"), bOn ? Mi : 0.f); Cs[k]->SetMorphTarget(TEXT("PT_Preg_Late"), bOn ? La : 0.f); }
	UE_LOG(LogTemp, Verbose, TEXT("[PTPreg] %s g %.2f mesh %d"), *GetName(), G, bPregMesh ? 1 : 0);
}
static float GBun[6] = { 6.f, 18.f, 0.f, 0.f, 0.f, 90.f }; // bundle on spine_03: loc xyz, rot pitch yaw roll
static FAutoConsoleCommand GBunSet(TEXT("pt.bundle.set"), TEXT("pt.bundle.set x y z pitch yaw roll: newborn bundle placement on spine_03"), FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& A) { if (A.Num() >= 6) for (int32 k = 0; k < 6; ++k) GBun[k] = FCString::Atof(*A[k]); }));
void APTPerson::BundleClip(UAnimSequence* A, bool bLoop)
{
	if (!A) { BundleSK->Stop(); BundleSK->SetVisibility(false); return; }
	if (!BundleSK->GetSkeletalMeshAsset()) if (USkeletalMesh* M = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/PrimalTribes/People/Preg/Bundle/SK_Newborn_Bundle.SK_Newborn_Bundle"), nullptr, LOAD_NoWarn | LOAD_Quiet)) BundleSK->SetSkeletalMesh(M);
	BundleSK->SetRelativeTransform(FTransform::Identity); BundleSK->SetVisibility(true); BundleSK->PlayAnimation(A, bLoop); SetBundle(false);
}
static float GBunArm[4] = { 9.0f, 4.0f, 0.45f, 1.00f }; // 19 Dec: rests cleanly in the crook of mother's cradling forearms & palms
static FAutoConsoleCommand GBunArmSet(TEXT("pt.bundle.arms"), TEXT("pt.bundle.arms up fwd faceout scale"), FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& A) { for (int32 k = 0; k < FMath::Min(4, A.Num()); ++k) GBunArm[k] = FCString::Atof(*A[k]); }));
void APTPerson::BundleInArms(const FVector& Fwd)
{
	if (!Body) return; SetBundle(true);
	const FVector L = Body->GetSocketLocation(TEXT("hand_l")), R = Body->GetSocketLocation(TEXT("hand_r"));
	FVector Y = (L - R); if (Y.SizeSquared() < 25.f) Y = FVector::CrossProduct(FVector::UpVector, Fwd); Y.Normalize();
	FVector Z = (FVector::UpVector * (1.f - GBunArm[2]) + Fwd.GetSafeNormal2D() * GBunArm[2]).GetSafeNormal();
	const FRotator Rot = FRotationMatrix::MakeFromYZ(Y, Z).Rotator();
	const float S = GetActorScale3D().X;
	Bundle->SetWorldLocationAndRotation((L + R) * 0.5f + FVector::UpVector * GBunArm[0] * S + Fwd.GetSafeNormal2D() * GBunArm[1] * S, Rot);
	Bundle->SetWorldScale3D(FVector(GBunArm[3] * S));
}
void APTPerson::SetBundle(bool bOn)
{
	if (bOn && !Bundle->GetStaticMesh())
	{
		UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/PrimalTribes/People/Preg/Bundle/SM_Newborn_Infant.SM_Newborn_Infant"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!M) M = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/PrimalTribes/People/Preg/Bundle/SM_Newborn_Bundle.SM_Newborn_Bundle"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (M) Bundle->SetStaticMesh(M);
	}
	if (bOn) Bundle->SetRelativeTransform(FTransform(FRotator(GBun[3], GBun[4], GBun[5]), FVector(GBun[0], GBun[1], GBun[2])));
	if (bOn && !bBundleOn && Face && Face->GetSkeletalMeshAsset()) // newborn skin follows the mother's face (T_Newborn_Head_BC_<face>)
	{
		FString X = Face->GetSkeletalMeshAsset()->GetName(); X.RemoveFromStart(TEXT("SKM_MH_")); X.RemoveFromEnd(TEXT("_FaceMesh"));
		int32 Slot = Bundle->GetMaterialIndex(TEXT("M_Newborn_Skin"));
		if (Slot == INDEX_NONE) Slot = Bundle->GetMaterialIndex(TEXT("M_Newborn_Head"));
		UTexture* T = LoadObject<UTexture>(nullptr, *FString::Printf(TEXT("/Game/PrimalTribes/People/Preg/Bundle/T_Newborn_Head_BC_%s.T_Newborn_Head_BC_%s"), *X, *X), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (Slot != INDEX_NONE && T) if (UMaterialInstanceDynamic* MD = Bundle->CreateDynamicMaterialInstance(Slot)) { MD->SetTextureParameterValue(TEXT("DiffuseColorMap"), T); MD->SetTextureParameterValue(TEXT("BaseColor"), T); }
	}
	if (bOn != bBundleOn) { bBundleOn = bOn; Bundle->SetVisibility(bOn); }
}

// S32: census of what the user reported: people without hair, and people stuck holding a prop for a long time
static FAutoConsoleCommandWithWorldAndArgs GPTDbgCensus(TEXT("pt.dbg.census"), TEXT("pt.dbg.census [hold secs=90]: log visible people without hair, and people holding the same prop action for longer than N s"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
	{
		if (!W) return; const float Hold = A.Num() ? FCString::Atof(*A[0]) : 90.f; const double Now = W->GetTimeSeconds();
		int32 N = 0, NoHair = 0, HairHid = 0, Stuck = 0; FString SH, SS;
		for (TActorIterator<APTPerson> It(W); It; ++It)
		{
			APTPerson* P = *It; if (P->IsHidden() || !P->Body || !P->Body->IsVisible()) continue; ++N;
			const bool bHasHair = P->Hair && P->Hair->GroomAsset; const bool bVis = bHasHair && P->Hair->IsVisible() && !P->Hair->bHiddenInGame;
			if (!bHasHair) { ++NoHair; if (SH.Len() < 900) SH += FString::Printf(TEXT(" [%s ag%d face=%s]"), *P->LookId.ToString(), P->AgentIndex, P->Face && P->Face->GetSkeletalMeshAsset() ? *P->Face->GetSkeletalMeshAsset()->GetName() : TEXT("-")); }
			else if (!bVis) { ++HairHid; if (SH.Len() < 900) SH += FString::Printf(TEXT(" [HIDDEN %s ag%d]"), *P->LookId.ToString(), P->AgentIndex); }
			const bool bProp = (P->Tool && P->Tool->IsVisible()) || (P->Tool2 && P->Tool2->IsVisible());
			if (bProp && Now - P->ActionSince > Hold) { ++Stuck; if (SS.Len() < 1500) SS += FString::Printf(TEXT(" [ag%d act%d %.0fs carry%d]"), P->AgentIndex, P->CurAction, Now - P->ActionSince, P->CarryKind); }
		}
		UE_LOG(LogTemp, Log, TEXT("[PTCensus] people %d | no hair %d, hair hidden %d:%s"), N, NoHair, HairHid, *SH);
		UE_LOG(LogTemp, Log, TEXT("[PTCensus] holding a prop > %.0fs: %d%s"), Hold, Stuck, *SS);
	}));
// 16 Dec: war paint - red ochre hand prints pressed on the chest and smeared across the face before a raid (the cave-art ochre stencil as a decal riding the bones)
#include "Components/DecalComponent.h"
static float GPTPaintSize = 1.f; static FAutoConsoleVariableRef CVPaintSize(TEXT("pt.warpaint.size"), GPTPaintSize, TEXT("war paint decal size scale"));
int32 GPTPaintAllExt = 0; static FAutoConsoleVariableRef CVPaintAll(TEXT("pt.warpaint.all"), GPTPaintAllExt, TEXT("test: paint every adult man"));
// 17 Dec (Gideon: "make the leaders, the medicine people, the shamans, the witches all look different"): head regalia on the head bone.
// The meshes are modelled Z up / X forward with the origin at the head bone; the bone's X axis points up out of the crown.
// 21 Dec (Gideon: "fix the head gear like crowns and stuff"): the old FRotator(-90, -15, 0) turned every piece 90 degrees onto its side.
// Head bone axes: +X = up out of the crown, +Y = forward (out of the face), +Z = right ear. Meshes: +Z up, +X forward, +Y right.
// FRotator(0, 75, -90) maps mesh +X -> bone forward (15 deg tilt), mesh +Y -> bone +Z (right ear), mesh +Z -> bone up (15 deg back tilt).
// Base offset (0, -2, 0): centred on the cranium, the same Y as the scalp cover's cranial centre.
float GPTRankX = 0.f, GPTRankY = -2.f, GPTRankZ = 0.f, GPTRankP = 0.f, GPTRankYw = 75.f, GPTRankRl = -90.f, GPTRankS = 1.f; int32 GPTRankOn = 1, GPTRankGen = 0;
// per-rank fine tuning (index = rank: 1 Chief, 2 Healer, 3 Shaman, 4 Witch), in head-bone space (X up, Y forward, Z right ear), added on top of pt.rank.x/y/z
float GPTRankOff[5][3] = { { 0.f, 0.f, 0.f }, { 0.f, 0.f, 0.f }, { 0.f, 0.2f, 0.f }, { -0.3f, 0.f, 0.f }, { 0.2f, 0.f, 0.f } };
float GPTRankScale[5] = { 1.f, 1.f, 1.f, 1.f, 1.f };
float GPTRankFemaleS = 0.94f; static FAutoConsoleVariableRef CVRkFS(TEXT("pt.rank.female"), GPTRankFemaleS, TEXT("regalia scale multiplier for adult women (slightly smaller skull)"));
static FAutoConsoleCommand GPTRankTune(TEXT("pt.rank.tune"), TEXT("pt.rank.tune <rank 1-4> <dx> <dy> <dz> [scale]: per-rank regalia offset/scale on top of pt.rank.*; no args lists the values. Then pt.rank.refresh."),
	FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& A)
	{
		if (A.Num() >= 4) { const int32 R = FCString::Atoi(*A[0]); if (R >= 1 && R <= 4) { GPTRankOff[R][0] = FCString::Atof(*A[1]); GPTRankOff[R][1] = FCString::Atof(*A[2]); GPTRankOff[R][2] = FCString::Atof(*A[3]); if (A.Num() >= 5) GPTRankScale[R] = FCString::Atof(*A[4]); ++GPTRankGen; } }
		for (int32 R = 1; R <= 4; ++R) UE_LOG(LogTemp, Log, TEXT("[PTRank] rank %d offset (%.2f %.2f %.2f) scale %.3f"), R, GPTRankOff[R][0], GPTRankOff[R][1], GPTRankOff[R][2], GPTRankScale[R]);
	}));
static FAutoConsoleVariableRef CVRkX(TEXT("pt.rank.x"), GPTRankX, TEXT("regalia offset along the head bone X")); static FAutoConsoleVariableRef CVRkY(TEXT("pt.rank.y"), GPTRankY, TEXT("regalia offset Y")); static FAutoConsoleVariableRef CVRkZ(TEXT("pt.rank.z"), GPTRankZ, TEXT("regalia offset Z"));
static FAutoConsoleVariableRef CVRkP(TEXT("pt.rank.pitch"), GPTRankP, TEXT("regalia pitch")); static FAutoConsoleVariableRef CVRkW(TEXT("pt.rank.yaw"), GPTRankYw, TEXT("regalia yaw")); static FAutoConsoleVariableRef CVRkR(TEXT("pt.rank.roll"), GPTRankRl, TEXT("regalia roll"));
static FAutoConsoleVariableRef CVRkS(TEXT("pt.rank.size"), GPTRankS, TEXT("regalia scale")); static FAutoConsoleVariableRef CVRkOn(TEXT("pt.rank"), GPTRankOn, TEXT("regalia on/off"));
static FAutoConsoleCommand GPTRankRefresh(TEXT("pt.rank.refresh"), TEXT("re-attach every person's regalia (after changing pt.rank.* offsets)"), FConsoleCommandDelegate::CreateLambda([]() { ++GPTRankGen; }));
void APTPerson::SetRank(int32 R)
{
	if (!GPTRankOn) R = 0;
	if (R == Rank && RankGen == GPTRankGen && (R == 0 || RankProp)) return; Rank = R; RankGen = GPTRankGen;
	if (RankProp) { RankProp->DestroyComponent(); RankProp = nullptr; }
	if (R <= 0 || R > 4 || !Body) return;
	static const TCHAR* Paths[5] = { nullptr, TEXT("/Game/PrimalTribes/Regalia/SM_PT_Reg_Chief.SM_PT_Reg_Chief"), TEXT("/Game/PrimalTribes/Regalia/SM_PT_Reg_Healer.SM_PT_Reg_Healer"), TEXT("/Game/PrimalTribes/Regalia/SM_PT_Reg_Shaman.SM_PT_Reg_Shaman"), TEXT("/Game/PrimalTribes/Regalia/SM_PT_Reg_Witch.SM_PT_Reg_Witch") };
	static UStaticMesh* Mesh[5] = {}; static bool bTried[5] = {};
	if (!bTried[R]) { bTried[R] = true; Mesh[R] = LoadObject<UStaticMesh>(nullptr, Paths[R], nullptr, LOAD_NoWarn | LOAD_Quiet); if (Mesh[R]) Mesh[R]->AddToRoot(); if (!Mesh[R]) UE_LOG(LogTemp, Error, TEXT("[PTAudit] regalia mesh missing: %s"), Paths[R]); }
	if (!Mesh[R]) return;
	USkeletalMeshComponent* Par = Body.Get(); { TArray<USkeletalMeshComponent*> Sk; GetComponents<USkeletalMeshComponent>(Sk); for (USkeletalMeshComponent* S : Sk) if (S != Body && S->GetName().Contains(TEXT("Face")) && S->GetBoneIndex(FName(TEXT("head"))) != INDEX_NONE) Par = S; }
	if (Par->GetBoneIndex(FName(TEXT("head"))) == INDEX_NONE) { UE_LOG(LogTemp, Warning, TEXT("[PTRank] %s has no head bone for regalia"), *GetName()); return; }
	RankProp = NewObject<UStaticMeshComponent>(this); RankProp->SetStaticMesh(Mesh[R]); RankProp->SetCollisionEnabled(ECollisionEnabled::NoCollision); RankProp->SetGenerateOverlapEvents(false); RankProp->bReceivesDecals = false;
	RankProp->SetupAttachment(Par, FName(TEXT("head")));
	RankProp->SetRelativeLocation(FVector(GPTRankX + GPTRankOff[R][0], GPTRankY + GPTRankOff[R][1], GPTRankZ + GPTRankOff[R][2]));
	RankProp->SetRelativeRotation(FRotator(GPTRankP, GPTRankYw, GPTRankRl));
	RankProp->SetRelativeScale3D(FVector(GPTRankS * GPTRankScale[R] * (bAdultFemale ? GPTRankFemaleS : 1.f)));
	RankProp->RegisterComponent();
}void APTPerson::SetWarPaint(bool bOn)
{
	if (bOn == bWarPaint) return; bWarPaint = bOn;
	for (UDecalComponent* D : PaintDecals) if (D) D->DestroyComponent(); PaintDecals.Reset();
	if (!bOn || !Body) return;
	static UMaterialInterface* M = [] { UMaterialInterface* X = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PrimalTribes/Culture/Pack1/Decals/MI_T_Decal_HandStencils_Ochre.MI_T_Decal_HandStencils_Ochre"), nullptr, LOAD_NoWarn | LOAD_Quiet); if (X) X->AddToRoot(); return X; }(); // 17 Dec: rooted - garbage collection freed it and the next war paint crashed the game
	if (!M) return;
	USkeletalMeshComponent* FaceC = nullptr; { TArray<USkeletalMeshComponent*> Sk; GetComponents<USkeletalMeshComponent>(Sk); for (USkeletalMeshComponent* S : Sk) if (S != Body && S->GetName().Contains(TEXT("Face"))) FaceC = S; }
	struct FP { USkeletalMeshComponent* C; const TCHAR* Bone; FVector Off; FRotator Rot; FVector Size; };
	const float K = GPTPaintSize;
	const FP Ps[] = {
		{ FaceC ? FaceC : Body.Get(), TEXT("head"), FVector(6.f, 12.f, 0.f), FRotator(0.f, -90.f, 0.f), FVector(12.f, 9.f, 5.f) * K } }; // a red band smeared across the eyes
	for (const FP& P : Ps)
	{
		if (!P.C || P.C->GetBoneIndex(FName(P.Bone)) == INDEX_NONE) continue;
		UDecalComponent* D = NewObject<UDecalComponent>(this); D->SetDecalMaterial(M); D->DecalSize = P.Size; D->SetFadeScreenSize(0.f);
		D->SetupAttachment(P.C, FName(P.Bone)); D->SetRelativeLocation(P.Off); D->SetRelativeRotation(P.Rot); D->RegisterComponent(); PaintDecals.Add(D);
	}
}
// 16 Dec: the pale scalp skin showed through the parting of long hair. A soft decal in the hair's own colour is laid on the
// crown (riding the head bone), so the skin under the groom reads as hair-coloured roots.
extern float GPTScalpX_unused; float GPTScalpX = 15.f, GPTScalpY = -2.f, GPTScalpZ = 0.f, GPTScalpPitch = 0.f, GPTScalpYaw = 180.f, GPTScalpRoll = 0.f, GPTScalpSize = 1.f, GPTScalpOp = 0.92f; float GPTScalpDelay = 2.f; static FAutoConsoleVariableRef CVScDl(TEXT("pt.scalp.delay"), GPTScalpDelay, TEXT("seconds after setup before the scalp cover is laid")); int32 GPTScalpOn = 1, GPTScalpRed = 0, GPTScalpNoHair = 0; static FAutoConsoleVariableRef CVScNH(TEXT("pt.scalp.nohair"), GPTScalpNoHair, TEXT("test: hide hair to see the scalp cover")); static FAutoConsoleVariableRef CVScRed(TEXT("pt.scalp.red"), GPTScalpRed, TEXT("test: paint the scalp cover bright red"));
static FAutoConsoleVariableRef CVScX(TEXT("pt.scalp.x"), GPTScalpX, TEXT("scalp cover: offset along the head bone X")); static FAutoConsoleVariableRef CVScY(TEXT("pt.scalp.y"), GPTScalpY, TEXT("scalp cover: Y")); static FAutoConsoleVariableRef CVScZ(TEXT("pt.scalp.z"), GPTScalpZ, TEXT("scalp cover: Z"));
static FAutoConsoleVariableRef CVScP(TEXT("pt.scalp.pitch"), GPTScalpPitch, TEXT("scalp cover: pitch")); static FAutoConsoleVariableRef CVScW(TEXT("pt.scalp.yaw"), GPTScalpYaw, TEXT("scalp cover: yaw")); static FAutoConsoleVariableRef CVScR(TEXT("pt.scalp.roll"), GPTScalpRoll, TEXT("scalp cover: roll"));
static FAutoConsoleVariableRef CVScS(TEXT("pt.scalp.size"), GPTScalpSize, TEXT("scalp cover: size")); static FAutoConsoleVariableRef CVScO(TEXT("pt.scalp.op"), GPTScalpOp, TEXT("scalp cover: opacity")); static FAutoConsoleVariableRef CVScOn(TEXT("pt.scalp"), GPTScalpOn, TEXT("scalp cover on/off"));
void APTPerson::ScalpCover(float Mel, float Red)
{
	// laid a moment later from SetSpeed: a decal registered while the person is still being set up (or hidden in the pool) never renders
	ScalpWait = GPTScalpDelay; bScalpDone = false;
}
void APTPerson::ScalpCoverNow()
{
	const float Mel = HairMel, Red = HairRed;
	if (ScalpDecal) { ScalpDecal->DestroyComponent(); ScalpDecal = nullptr; }
	if (!GPTScalpOn || !Hair || !Hair->GroomAsset) return;
	static UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PrimalTribes/FX/M_PT_ScalpDecal.M_PT_ScalpDecal"), nullptr, LOAD_NoWarn | LOAD_Quiet); if (M && !M->IsRooted()) M->AddToRoot(); // 17 Dec: rooted (GC)
	USkeletalMeshComponent* FaceC = nullptr; { TArray<USkeletalMeshComponent*> Sk; GetComponents<USkeletalMeshComponent>(Sk); for (USkeletalMeshComponent* S : Sk) if (S != Body && S->GetName().Contains(TEXT("Face"))) FaceC = S; } if (!FaceC) FaceC = Body.Get(); if (!M || !FaceC || FaceC->GetBoneIndex(TEXT("head")) == INDEX_NONE) return;
	const float D = FMath::Pow(FMath::Clamp(Mel, 0.f, 1.f), 0.6f);
	FLinearColor C = FMath::Lerp(FLinearColor(0.42f, 0.30f, 0.16f), FLinearColor(0.016f, 0.012f, 0.009f), D); C.R *= 1.f + Red * 0.7f; C.G *= 1.f - Red * 0.15f; C.B *= 1.f - Red * 0.3f;
	UMaterialInstanceDynamic* MI = UMaterialInstanceDynamic::Create(M, this); MI->SetVectorParameterValue(TEXT("Color"), GPTScalpRed ? FLinearColor(1.f, 0.f, 0.f) : C); MI->SetScalarParameterValue(TEXT("Opacity"), GPTScalpOp);
	ScalpDecal = NewObject<UDecalComponent>(this); ScalpDecal->SetDecalMaterial(GPTScalpRed > 3 ? LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PrimalTribes/Culture/Pack1/Decals/MI_T_Decal_HandStencils_Ochre.MI_T_Decal_HandStencils_Ochre")) : GPTScalpRed > 2 ? LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PrimalTribes/FX/M_PT_BloodDecal.M_PT_BloodDecal")) : (UMaterialInterface*)MI); ScalpDecal->DecalSize = FVector(9.f, 9.f, 11.f) * GPTScalpSize; ScalpDecal->SetFadeScreenSize(0.f);
	ScalpDecal->SetupAttachment(FaceC, TEXT("head")); ScalpDecal->SetRelativeLocation(FVector(GPTScalpX, GPTScalpY, GPTScalpZ)); ScalpDecal->SetRelativeRotation(FRotator(GPTScalpPitch, GPTScalpYaw, GPTScalpRoll)); ScalpDecal->RegisterComponent();
	Hair->SetReceivesDecals(false); if (GPTScalpNoHair) Hair->SetVisibility(false);
}static FAutoConsoleCommandWithWorld CmdScalpApply(TEXT("pt.scalp.apply"), TEXT("re-apply the scalp cover to every person now"), FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* W)
{
	int32 N = 0, Ok = 0, WP = 0, DC = 0; for (TActorIterator<APTPerson> It(W); It; ++It) { It->ReScalp(); ++N; if (It->ScalpDecal) ++Ok; if (It->bWarPaint) ++WP; TArray<UDecalComponent*> Ds; It->GetComponents<UDecalComponent>(Ds); DC += Ds.Num(); }
	UE_LOG(LogTemp, Log, TEXT("[PTScalp] applied to %d people, %d have a decal, %d war paint, %d decal comps"), N, Ok, WP, DC);
}));
// 17 Dec: prop census for the "tools stuck / tools not in hands" bug. For every visible person near the camera:
// stray = a tool shows although the current action uses none; missing = a working action that needs a tool shows none;
// offhand = a hand tool whose nearest point is more than 6 cm (x body scale) from the hand bone it belongs to.
static FAutoConsoleCommandWithWorldAndArgs CmdPropsCensus(TEXT("pt.dbg.props"), TEXT("pt.dbg.props [radius cm=6000]: stray / missing / off-hand tools on people near the camera"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* W)
{
	if (!W) return; const float Rad = Args.Num() ? FCString::Atof(*Args[0]) : 6000.f;
	FVector Cam = FVector::ZeroVector; if (APlayerController* PC = W->GetFirstPlayerController()) if (PC->PlayerCameraManager) Cam = PC->PlayerCameraManager->GetCameraLocation();
	static const TSet<int32> HandTool = { 1, 2, 3, 5, 7, 8, 9, 10, 11, 20, 21, 22, 32, 42, 26 };
	static const TSet<int32> AnyTool = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 17, 20, 21, 22, 25, 26, 32, 42 };
	int32 N = 0, Work = 0, Stray = 0, Missing = 0, Off = 0, Ok = 0; FString Ex;
	for (TActorIterator<APTPerson> It(W); It; ++It)
	{
		APTPerson* P = *It; if (P->IsHidden() || P->AgentIndex < 0 || !P->Body || FVector::DistSquared2D(P->GetActorLocation(), Cam) > Rad * Rad || P->CombatMode != 0 || P->bDeadPose) continue;
		const int32 A = P->CurAction; if (A == 25) continue; ++N; const bool bT = P->Tool && P->Tool->IsVisible() && P->Tool->GetStaticMesh(); const bool bT2 = P->Tool2 && P->Tool2->IsVisible() && P->Tool2->GetStaticMesh();
		const bool bUses = AnyTool.Contains(A) && !(A == 6 && P->CarryKind == 0) && !(A == 25);
		if (!bUses && (bT || bT2)) { ++Stray; if (Ex.Len() < 600) Ex += FString::Printf(TEXT(" [stray act %d %s]"), A, bT ? *P->Tool->GetStaticMesh()->GetName() : *P->Tool2->GetStaticMesh()->GetName()); continue; }
		if (!bUses) continue;
		++Work;
		if (!bT && !bT2) { if (!P->bNoProps) { ++Missing; if (Ex.Len() < 600) Ex += FString::Printf(TEXT(" [missing act %d]"), A); } continue; }
		bool bBad = false;
		if (HandTool.Contains(A)) for (UStaticMeshComponent* C : { P->Tool.Get(), P->Tool2.Get() }) if (C && C->IsVisible() && C->GetStaticMesh() && C->GetAttachSocketName() != NAME_None)
		{
			const FVector H = P->Body->GetSocketLocation(C->GetAttachSocketName()); const FBox B = C->Bounds.GetBox();
			const float D = FMath::Sqrt(B.ComputeSquaredDistanceToPoint(H)); if (D > 6.f * FMath::Max(0.3f, (float)P->GetActorScale3D().X)) { bBad = true; if (Ex.Len() < 600) Ex += FString::Printf(TEXT(" [offhand act %d %s %.0fcm]"), A, *C->GetStaticMesh()->GetName(), D); }
		}
		if (bBad) ++Off; else ++Ok;
	}
	UE_LOG(LogTemp, Display, TEXT("[PTProps] people %d, using a tool %d: in hand/placed %d, stray %d, missing %d, off-hand %d%s"), N, Work, Ok, Stray, Missing, Off, *Ex);
}));

// pt.dbg.syncload: log the packages loaded synchronously (finds a missing asset requested every frame)
static TMap<FString, int32> GPTSyncLoads; static FDelegateHandle GPTSyncH;
static FAutoConsoleCommand CPTSyncLoad(TEXT("pt.dbg.syncload"), TEXT("1 start counting sync package loads, 0 print and stop"), FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& A)
{
	if (A.Num() && A[0] == TEXT("1")) { GPTSyncLoads.Reset(); if (!GPTSyncH.IsValid()) GPTSyncH = FCoreDelegates::OnSyncLoadPackage.AddLambda([](const FString& N) { ++GPTSyncLoads.FindOrAdd(N); }); return; }
	GPTSyncLoads.ValueSort([](int32 X, int32 Y) { return X > Y; }); int32 k = 0;
	for (const auto& It : GPTSyncLoads) { UE_LOG(LogTemp, Display, TEXT("[PTSync] %6d %s"), It.Value, *It.Key); if (++k >= 25) break; }
	UE_LOG(LogTemp, Display, TEXT("[PTSync] distinct %d"), GPTSyncLoads.Num());
	if (A.Num() && A[0] == TEXT("0") && GPTSyncH.IsValid()) { FCoreDelegates::OnSyncLoadPackage.Remove(GPTSyncH); GPTSyncH.Reset(); }
}));

// pt.dbg.water [secs=60]: per species, how much time animals spend in deep water (> 60 cm) and the longest unbroken stay (finds animals stuck in the river)
struct FPTWaterSt { int32 Samples = 0, Wet = 0; float Longest = 0.f; FString Ex; };
static TMap<int32, float> GPTWetRun; static TMap<FString, FPTWaterSt> GPTWaterSt; static double GPTWaterEnd = 0.0, GPTWaterNext = 0.0; static FTSTicker::FDelegateHandle GPTWaterH;
static FAutoConsoleCommandWithWorldAndArgs CPTDbgWater(TEXT("pt.dbg.water"), TEXT("pt.dbg.water [secs]: time animals spend in deep river water, per species"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
{
	if (!W) return; GPTWetRun.Reset(); GPTWaterSt.Reset(); GPTWaterEnd = W->GetTimeSeconds() + (A.Num() ? FCString::Atof(*A[0]) : 60.f); GPTWaterNext = 0.0;
	if (GPTWaterH.IsValid()) FTSTicker::GetCoreTicker().RemoveTicker(GPTWaterH);
	TWeakObjectPtr<UWorld> WW(W);
	GPTWaterH = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WW](float) -> bool
	{
		UWorld* W = WW.Get(); UPTEcosystemSubsystem* E = W ? W->GetSubsystem<UPTEcosystemSubsystem>() : nullptr; if (!E) return false;
		const double Now = W->GetTimeSeconds(); if (Now < GPTWaterNext && Now < GPTWaterEnd) return true; GPTWaterNext = Now + 1.0;
		const TArray<FPTAgent>& Ag = E->GetAgents();
		for (int32 i = 0; i < Ag.Num(); ++i)
		{
			const FPTAgent& G = Ag[i]; if (!G.bAlive || !E->GetSpeciesData(G.Species)) continue;
			const UPTSpeciesData* S = E->GetSpeciesData(G.Species); if (S->Movement != EPTMovement::Ground) continue;
			bool bOk = false; const float GZ = E->TraceGroundPub(G.Pos.X, G.Pos.Y, bOk); if (!bOk) continue;
			const float D = E->WaterDepthAt(G.Pos, GZ); FPTWaterSt& St = GPTWaterSt.FindOrAdd(S->GetName()); ++St.Samples;
			float& Run = GPTWetRun.FindOrAdd(i);
			if (D > 60.f) { ++St.Wet; Run += 1.f; if (Run > St.Longest) { St.Longest = Run; St.Ex = FString::Printf(TEXT("agent %d at %s depth %.0f state %d target %s"), i, *G.Pos.ToCompactString(), D, (int32)G.State, *G.Target.ToCompactString()); } }
			else Run = 0.f;
		}
		if (Now < GPTWaterEnd) return true;
		for (const auto& It : GPTWaterSt) UE_LOG(LogTemp, Display, TEXT("[PTWater] %-26s samples %6d in deep water %5.2f%%  longest stay %4.0f s  %s"), *It.Key, It.Value.Samples, 100.f * It.Value.Wet / FMath::Max(1, It.Value.Samples), It.Value.Longest, It.Value.Longest >= 20.f ? *It.Value.Ex : TEXT(""));
		GPTWaterH.Reset(); return false;
	}));
}));
