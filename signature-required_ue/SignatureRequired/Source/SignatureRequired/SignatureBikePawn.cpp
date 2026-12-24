// Copyright (c) dblab. Signature Required.

#include "SignatureBikePawn.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Animation/AnimSequence.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/SkeletalMesh.h"
#include "EngineUtils.h"
#include "SignatureHUD.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Sound/SoundWave.h"

namespace
{
	const FName kBikePath(TEXT("/Game/SignatureRequired/Bike"));
	// Rider v2: re-exported with normalised metre-scale rig (see bike-hero/scripts/export_rider_normalized.py)
	const FName kRiderPath(TEXT("/Game/SignatureRequired/Rider_v2"));
	// The imported bike faces local +Y (front wheel at +Y). Rotate the visual root so the
	// pawn's +X forward matches the bike's nose.
	constexpr float kVisualYaw = -90.f;
	// axle / crank spin axis in the bike component's local space (bike lateral axis = local X)
	const FVector kAxleAxis(1.f, 0.f, 0.f);
	// steering axis in the bike component's local space (head angle 74", leaning back toward -Y)
	const FVector kSteerAxisLocal(0.f, -0.2756f, 0.9613f);

	// runtime-loaded FX assets (created by tools/ue/make_bike_fx_assets.py)
	const TCHAR* kPlaneMeshPath = TEXT("/Engine/BasicShapes/Plane.Plane");
	const TCHAR* kSkidMarkMatPath = TEXT("/Game/SignatureRequired/Bike/FX/M_SkidMark.M_SkidMark");
	const TCHAR* kDustMatPath = TEXT("/Game/SignatureRequired/Bike/FX/M_Dust.M_Dust");
	const TCHAR* kSpeedLinesMatPath = TEXT("/Game/SignatureRequired/Bike/FX/M_SpeedLines.M_SpeedLines");
	const TCHAR* kSkidSoundPath = TEXT("/Game/SignatureRequired/Bike/FX/Audio/SW_TireScrub.SW_TireScrub");
	const TCHAR* kWindSoundPath = TEXT("/Game/SignatureRequired/Bike/FX/Audio/SW_Wind.SW_Wind");
	const TCHAR* kSkidChirpPath = TEXT("/Game/SignatureRequired/Bike/FX/Audio/SW_SkidChirp.SW_SkidChirp");
	const TCHAR* kChainWhirPath = TEXT("/Game/SignatureRequired/Bike/FX/Audio/SW_ChainWhir.SW_ChainWhir");
	const TCHAR* kExitWhooshPath = TEXT("/Game/SignatureRequired/Bike/FX/Audio/SW_ExitWhoosh.SW_ExitWhoosh");

	constexpr float kCapsuleHalfHeight = 50.f;
	constexpr int32 kSkidMarkSide = 100; // /Engine/BasicShapes/Plane is 100 x 100 cm
	constexpr int32 kTelemetryKey = 0x5A1E;
}

ASignatureBikePawn::ASignatureBikePawn()
{
	PrimaryActorTick.bCanEverTick = true;

	Capsule = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Capsule"));
	SetRootComponent(Capsule);
	Capsule->InitCapsuleSize(26.f, 50.f);
	Capsule->SetCollisionProfileName(TEXT("Pawn"));
	Capsule->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);

	VisualRoot = CreateDefaultSubobject<USceneComponent>(TEXT("VisualRoot"));
	VisualRoot->SetupAttachment(Capsule);
	VisualRoot->SetRelativeLocation(FVector(0.f, 0.f, -50.f)); // bike origin (tire contact) = capsule bottom
	VisualRoot->SetRelativeRotation(FRotator(0.f, kVisualYaw, 0.f));

	RiderRoot = CreateDefaultSubobject<USceneComponent>(TEXT("RiderRoot"));
	RiderRoot->SetupAttachment(VisualRoot);

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(Capsule);
	Camera->bUsePawnControlRotation = false;
	Camera->SetRelativeLocation(FVector(-340.f, 0.f, 140.f));
	Camera->SetRelativeRotation(FRotator(-14.f, 0.f, 0.f));
	Camera->SetFieldOfView(90.f);

	bUseControllerRotationYaw = false;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;
	AutoPossessPlayer = EAutoReceiveInput::Disabled;
}

// ============================================================================ helpers

void ASignatureBikePawn::SetScriptedInput(float InThrottle, float InSteer, bool bInBrake, bool bInSkid, bool bInPivot)
{
	bUseScriptedInput = true;
	ScriptedThrottle = InThrottle;
	ScriptedSteer = InSteer;
	bScriptedBrake = bInBrake;
	bScriptedSkid = bInSkid;
	bScriptedPivot = bInPivot;
}

void ASignatureBikePawn::ClearScriptedInput()
{
	bUseScriptedInput = false;
	ScriptedThrottle = 0.f;
	ScriptedSteer = 0.f;
	bScriptedBrake = false;
	bScriptedSkid = false;
	bScriptedPivot = false;
}

void ASignatureBikePawn::DoHop()
{
	if (bInAir)
	{
		return;
	}
	bInAir = true;
	HopOffset = 0.f;
	VerticalVel = Tuning.HopSpeed;
	State.bAirborne = true;
	bHopScored = true;
	HopAirTime = 0.f;
}

void ASignatureBikePawn::PushHudPopup(const FString& Text, const FLinearColor& Color, float Scale)
{
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (ASignatureHUD* HUD = Cast<ASignatureHUD>(PC->GetHUD()))
		{
			HUD->PushPopup(Text, Color, Scale);
		}
	}
}

void ASignatureBikePawn::SetupGameplayActors()
{
	CanPickups.Reset();
	CanRespawnTimers.Reset();
	Potholes.Reset();
	PotholeCooldowns.Reset();
	if (UWorld* W = GetWorld())
	{
		for (TActorIterator<AActor> It(W); It; ++It)
		{
			AActor* A = *It;
			if (!A)
			{
				continue;
			}
			if (A->ActorHasTag(FName(TEXT("ArizonaCan"))))
			{
				A->SetActorEnableCollision(false); // pickups never block the bike
				CanPickups.Add(A);
				CanRespawnTimers.Add(0.f);
			}
			else if (A->ActorHasTag(FName(TEXT("Pothole"))))
			{
				A->SetActorEnableCollision(false); // flat hazard overlays
				Potholes.Add(A);
				PotholeCooldowns.Add(0.f);
			}
		}
	}
	UE_LOG(LogTemp, Display, TEXT("[SignatureBikePawn] gameplay actors: cans=%d potholes=%d"), CanPickups.Num(), Potholes.Num());
}

void ASignatureBikePawn::ShowPopup(const FString& Text, const FLinearColor& Color, float Scale)
{
	PushHudPopup(Text, Color, Scale);
}

void ASignatureBikePawn::OnTrafficHit(const FVector& HitDir, float CarSpeed)
{
	if (TrafficHitCooldown > 0.f)
	{
		return;
	}
	TrafficHitCooldown = 0.9f;
	// being clipped always puts the wheels back on the ground
	bInAir = false;
	HopOffset = 0.f;
	VerticalVel = 0.f;
	State.bAirborne = false;
	FVector Dir2D(HitDir.X, HitDir.Y, 0.f);
	Dir2D.Normalize();
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Dir2D) * ((FMath::RandBool() ? 1.f : -1.f) * 170.f);
	FVector NewVel = State.Velocity * 0.35f + Dir2D * FMath::Min(CarSpeed * 0.8f, 1250.f) + Side;
	NewVel.Z = 0.f;
	SignatureBike::SyncAfterCollision(State, State.HeadingYaw, NewVel);
	ShakeTrauma = FMath::Min(1.f, ShakeTrauma + 0.55f);
	PlayOneShot(SkidChirpSound, SkidChirpVolume * 0.85f, 0.72f);
	SpawnRearDustBurst(5, 1.15f, DustColor, 0.2f);
	PendingDriftPoints = 0.f;
	if (bShowDriftPopups)
	{
		PushHudPopup(TEXT("CLIPPED!"), FLinearColor(1.f, 0.55f, 0.4f, 1.f), 0.8f);
	}
}

void ASignatureBikePawn::UpdateGameplayPickups(float Dt)
{
	const FVector BikeLoc = GetActorLocation();

	// ---- Arizona can pickups
	for (int32 i = 0; i < CanPickups.Num(); ++i)
	{
		AActor* A = CanPickups[i];
		if (!A)
		{
			continue;
		}
		if (CanRespawnTimers.IsValidIndex(i) && CanRespawnTimers[i] > 0.f)
		{
			CanRespawnTimers[i] -= Dt;
			if (CanRespawnTimers[i] <= 0.f)
			{
				CanRespawnTimers[i] = 0.f;
				A->SetActorHiddenInGame(false);
			}
			continue;
		}
		if (A->IsHidden())
		{
			continue;
		}
		const FVector D = A->GetActorLocation() - BikeLoc;
		if (FMath::Abs(D.Z) < 170.f && D.SizeSquared2D() <= FMath::Square(PickupRadius))
		{
			A->SetActorHiddenInGame(true);
			if (CanRespawnSeconds > 0.f && CanRespawnTimers.IsValidIndex(i))
			{
				CanRespawnTimers[i] = CanRespawnSeconds;
			}
			ArizonaCansCollected++;
			Score += CanScore;
			if (bShowDriftPopups)
			{
				PushHudPopup(FString::Printf(TEXT("ARIZONA CAN  +%d"), FMath::RoundToInt(CanScore)), FLinearColor(0.62f, 0.92f, 0.62f, 1.f), 0.95f);
			}
			PlayOneShot(ExitWhooshSound, ExitWhooshVolume * 0.55f, 1.42f);
		}
	}

	// ---- potholes: hitting one grounded costs speed and jolts the bike; hopping over it avoids it
	for (int32 i = 0; i < Potholes.Num(); ++i)
	{
		AActor* A = Potholes[i];
		if (!A)
		{
			continue;
		}
		if (PotholeCooldowns.IsValidIndex(i) && PotholeCooldowns[i] > 0.f)
		{
			PotholeCooldowns[i] -= Dt;
			continue;
		}
		if (bInAir)
		{
			continue;
		}
		const FVector D = A->GetActorLocation() - BikeLoc;
		if (D.SizeSquared2D() <= FMath::Square(PotholeRadius))
		{
			PotholeCooldowns[i] = 1.2f;
			const FVector NewVel = State.Velocity * FMath::Clamp(PotholeSpeedLoss, 0.1f, 1.f);
			SignatureBike::SyncAfterCollision(State, State.HeadingYaw, NewVel);
			ShakeTrauma = FMath::Min(1.f, ShakeTrauma + PotholeShake);
			PlayOneShot(SkidChirpSound, SkidChirpVolume * 0.8f, 0.75f);
			// small jolt: brief unplanned air so the bike skips/rattles over it (no hop score)
			bInAir = true;
			bHopScored = false;
			HopOffset = 0.f;
			VerticalVel = FMath::Max(140.f, Tuning.HopSpeed * 0.42f);
			HopAirTime = 0.f;
			State.bAirborne = true;
			if (bShowDriftPopups)
			{
				PushHudPopup(TEXT("POTHOLE!"), FLinearColor(1.f, 0.55f, 0.4f, 1.f), 0.8f);
			}
		}
	}
}

FVector ASignatureBikePawn::GetContactPoint(float LocalX, FVector* OutNormal) const
{
	const FVector Fwd = GetActorForwardVector();
	const FVector Loc = GetActorLocation();
	const float GroundZ = Loc.Z - kCapsuleHalfHeight;
	FVector P(Loc.X + Fwd.X * LocalX, Loc.Y + Fwd.Y * LocalX, GroundZ);
	FVector N = FVector::UpVector;
	if (UWorld* W = GetWorld())
	{
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(BikeContact), false, this);
		const FVector Start(P.X, P.Y, GroundZ + 30.f);
		const FVector End(P.X, P.Y, GroundZ - 40.f);
		if (W->LineTraceSingleByChannel(Hit, Start, End, ECC_WorldStatic, Params))
		{
			P.Z = Hit.ImpactPoint.Z;
			N = Hit.ImpactNormal;
		}
	}
	if (OutNormal)
	{
		*OutNormal = N;
	}
	return P;
}

FVector ASignatureBikePawn::GetRearContactPoint(FVector* OutNormal) const
{
	return GetContactPoint(RearAxleLocalX, OutNormal);
}

void ASignatureBikePawn::SnapToFloor()
{
	// drop the capsule onto the floor so the tires make contact (capsule half-height 50)
	if (UWorld* W = GetWorld())
	{
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(BikeSnapFloor), false, this);
		const FVector Start = GetActorLocation() + FVector(0.f, 0.f, 20.f);
		const FVector End = Start - FVector(0.f, 0.f, 600.f);
		if (W->LineTraceSingleByChannel(Hit, Start, End, ECC_WorldStatic, Params))
		{
			FVector Loc = GetActorLocation();
			Loc.Z = Hit.ImpactPoint.Z + kCapsuleHalfHeight + 0.2f;
			SetActorLocation(Loc, false, nullptr, ETeleportType::TeleportPhysics);
		}
	}
}

void ASignatureBikePawn::ResetRide()
{
	SignatureBike::ResetState(State, SpawnYaw);
	SetActorLocation(SpawnLocation, false, nullptr, ETeleportType::TeleportPhysics);
	SetActorRotation(FRotator(0.f, SpawnYaw, 0.f));
	if (VisualRoot)
	{
		VisualRoot->SetRelativeRotation(FRotator(0.f, kVisualYaw, 0.f));
	}
	VisualYawOffsetSmoothed = 0.f;
	PitchSmoothed = 0.f;
	WobbleTime = 0.f;
	CamYawLag = 0.f;
	CamRollRight = 0.f;
	CamFov = BaseFov;
	FovPop = 0.f;
	ShakeTrauma = 0.f;
	CurSkidVol = 0.f;
	CurWindVol = 0.f;
	CurChainVol = 0.f;
	bSkidMarkHasPrev = false;
	bCarveMarkHasPrev = false;
	SpeedLineBurst = 0.f;
	CurSpeedLineIntensity = 0.f;
	bWasSkidding = false;
	bWasPivoting = false;
	bInAir = false;
	HopOffset = 0.f;
	VerticalVel = 0.f;
	bPrevSpaceKey = false;
	bHopConsumeSpace = false;
	SpaceTapTimer = 10.f;
	SpaceHoldTime = 0.f;
	CamHopHold = 0.f;
	bHopScored = false;
	HopAirTime = 0.f;
	PendingDriftPoints = 0.f;
	bIntroActive = false;
	IntroBlend = 1.f;
	IntroFrontPoseT = 1.f;
	IntroTime = 0.f;
	DustSpawnAccum = 0.f;
	for (FSignatureDustPuff& P : DustPuffs)
	{
		P.bActive = false;
	}
	for (UStaticMeshComponent* Comp : DustComps)
	{
		if (Comp)
		{
			Comp->SetVisibility(false);
		}
	}
	LastPedalDir = 0;
	SnapToFloor();
}

// ============================================================================ asset binding

void ASignatureBikePawn::SetupAssets()
{
	FAssetRegistryModule& ARModule = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry"));
	IAssetRegistry& AR = ARModule.Get();

	// ---------------- bike: PoseableMeshComponents (procedural Crank / Pedal / Wheel bones)
	{
		FARFilter Filter;
		Filter.bRecursivePaths = true;
		Filter.PackagePaths.Add(kBikePath);
		Filter.ClassPaths.Add(USkeletalMesh::StaticClass()->GetClassPathName());
		TArray<FAssetData> Assets;
		AR.GetAssets(Filter, Assets);
		Assets.Sort([](const FAssetData& A, const FAssetData& B) { return A.AssetName.LexicalLess(B.AssetName); });
		for (const FAssetData& AD : Assets)
		{
			USkeletalMesh* Mesh = Cast<USkeletalMesh>(AD.GetAsset());
			if (!Mesh)
			{
				continue;
			}
			const FString MName = AD.AssetName.ToString();
			const FString CompName = FString::Printf(TEXT("SKM_Bike_%s"), *MName);
			UPoseableMeshComponent* Comp = NewObject<UPoseableMeshComponent>(this, FName(*CompName));
			if (!Comp)
			{
				continue;
			}
			Comp->SetSkinnedAssetAndUpdate(Mesh, true);
			Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Comp->SetGenerateOverlapEvents(false);
			Comp->RegisterComponent();
			Comp->AttachToComponent(VisualRoot, FAttachmentTransformRules::KeepRelativeTransform);
			Comp->SetRelativeTransform(FTransform::Identity);
			AddInstanceComponent(Comp);
			BikeComps.Add(Comp);
			if (MName == TEXT("Crankset"))
			{
				CompCrankset = Comp;
			}
			else if (MName.StartsWith(TEXT("Pedal_L")))
			{
				CompPedalL = Comp;
			}
			else if (MName.StartsWith(TEXT("Pedal_R")))
			{
				CompPedalR = Comp;
			}
			else if (MName.StartsWith(TEXT("Wheel_F")))
			{
				CompWheelF = Comp;
			}
			else if (MName.StartsWith(TEXT("Wheel_R")))
			{
				CompWheelR = Comp;
			}
			else if (MName == TEXT("Cog"))
			{
				CompCog = Comp;
			}
			else if (MName == TEXT("Fork"))
			{
				CompFork = Comp;
			}
			else if (MName == TEXT("Cockpit"))
			{
				CompCockpit = Comp;
			}
		}
	}

	// ---------------- rider: SkeletalMeshComponents (body, clothes, glasses + courier bag)
	{
		FARFilter Filter;
		Filter.bRecursivePaths = true;
		Filter.PackagePaths.Add(kRiderPath);
		Filter.ClassPaths.Add(USkeletalMesh::StaticClass()->GetClassPathName());
		TArray<FAssetData> Assets;
		AR.GetAssets(Filter, Assets);
		Assets.Sort([](const FAssetData& A, const FAssetData& B) { return A.AssetName.LexicalLess(B.AssetName); });
		for (const FAssetData& AD : Assets)
		{
			const FString MName = AD.AssetName.ToString();
			USkeletalMesh* Mesh = Cast<USkeletalMesh>(AD.GetAsset());
			if (!Mesh)
			{
				continue;
			}
			const FString CompName = FString::Printf(TEXT("SKM_Rider_%s"), *MName);
			USkeletalMeshComponent* Comp = NewObject<USkeletalMeshComponent>(this, FName(*CompName));
			if (!Comp)
			{
				continue;
			}
			Comp->SetSkeletalMeshAsset(Mesh);
			Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Comp->SetGenerateOverlapEvents(false);
			Comp->RegisterComponent();
			Comp->AttachToComponent(RiderRoot, FAttachmentTransformRules::KeepRelativeTransform);
			Comp->SetRelativeTransform(FTransform::Identity);
			AddInstanceComponent(Comp);
			RiderComps.Add(Comp);
		}
	}

	// ---------------- rider clips
	FARFilter AnimFilter;
	AnimFilter.bRecursivePaths = true;
	AnimFilter.PackagePaths.Add(kRiderPath);
	AnimFilter.ClassPaths.Add(UAnimSequence::StaticClass()->GetClassPathName());
	TArray<FAssetData> AnimAssets;
	AR.GetAssets(AnimFilter, AnimAssets);
	for (const FAssetData& AD : AnimAssets)
	{
		const FString N = AD.AssetName.ToString();
		if (N.Contains(TEXT("Pedal")))
		{
			PedalAnim = Cast<UAnimSequence>(AD.GetAsset());
		}
		else if (N.Contains(TEXT("Idle")))
		{
			IdleAnim = Cast<UAnimSequence>(AD.GetAsset());
		}
	}
	UE_LOG(LogTemp, Display, TEXT("[SignatureBikePawn] bike comps=%d rider comps=%d pedal=%s idle=%s crank=%d pedals=%d/%d wheels=%d/%d cog=%d"), BikeComps.Num(), RiderComps.Num(),
		PedalAnim ? *PedalAnim->GetName() : TEXT("none"), IdleAnim ? *IdleAnim->GetName() : TEXT("none"),
		CompCrankset ? 1 : 0, CompPedalL ? 1 : 0, CompPedalR ? 1 : 0, CompWheelF ? 1 : 0, CompWheelR ? 1 : 0, CompCog ? 1 : 0);
}

void ASignatureBikePawn::SetupEffects()
{
	bFXReady = false;
	UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, kPlaneMeshPath);

	// ---------------- skid / carve marks: world-space instanced quads (one draw call each).
	// Per-instance custom data: [0] = slip intensity, [1] = birth time (s) for the material fade.
	SkidMarkMat = LoadObject<UMaterialInterface>(nullptr, kSkidMarkMatPath);
	if (Plane && SkidMarkMat)
	{
		SkidMarkMID = UMaterialInstanceDynamic::Create(SkidMarkMat, this);
		if (SkidMarkMID)
		{
			SkidMarkMID->SetScalarParameterValue(TEXT("FadeRate"), 1.f / FMath::Max(SkidMarkFadeSeconds, 0.5f));
			SkidMarkMID->SetScalarParameterValue(TEXT("Opacity"), SkidMarkOpacity);
		}
		auto MakeMarkComp = [this, Plane](const TCHAR* Name) -> UInstancedStaticMeshComponent*
		{
			UInstancedStaticMeshComponent* Comp = NewObject<UInstancedStaticMeshComponent>(this, Name);
			if (!Comp)
			{
				return nullptr;
			}
			Comp->SetMobility(EComponentMobility::Movable);
			Comp->SetStaticMesh(Plane);
			Comp->SetMaterial(0, SkidMarkMID ? static_cast<UMaterialInterface*>(SkidMarkMID.Get()) : SkidMarkMat.Get());
			Comp->NumCustomDataFloats = 2;
			Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Comp->SetGenerateOverlapEvents(false);
			Comp->SetCastShadow(false);
			Comp->bAffectDynamicIndirectLighting = false;
			Comp->bAffectDistanceFieldLighting = false;
			Comp->bReceivesDecals = false;
			Comp->SetCanEverAffectNavigation(false);
			Comp->SetupAttachment(RootComponent);
			Comp->SetAbsolute(true, true, true);
			Comp->RegisterComponent();
			Comp->SetWorldTransform(FTransform::Identity);
			Comp->ClearInstances();
			return Comp;
		};
		SkidMarkComp = MakeMarkComp(TEXT("SkidMarks"));
		CarveMarkComp = MakeMarkComp(TEXT("CarveMarks"));
		SkidMarkCount = 0;
		SkidMarkWrite = 0;
		CarveMarkCount = 0;
		CarveMarkWrite = 0;
	}

	// ---------------- dust: pool of camera-facing quads, each with its own MID
	DustMat = LoadObject<UMaterialInterface>(nullptr, kDustMatPath);
	const int32 PoolCount = FMath::Clamp(DustPoolSize, 0, 64);
	if (Plane && DustMat && PoolCount > 0)
	{
		DustComps.Reserve(PoolCount);
		DustMIDs.Reserve(PoolCount);
		DustPuffs.SetNum(PoolCount);
		for (int32 i = 0; i < PoolCount; ++i)
		{
			UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(this, *FString::Printf(TEXT("DustPuff_%02d"), i));
			if (!Comp)
			{
				continue;
			}
			Comp->SetMobility(EComponentMobility::Movable);
			Comp->SetStaticMesh(Plane);
			Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Comp->SetGenerateOverlapEvents(false);
			Comp->SetCastShadow(false);
			Comp->bAffectDynamicIndirectLighting = false;
			Comp->bAffectDistanceFieldLighting = false;
			Comp->bReceivesDecals = false;
			Comp->SetCanEverAffectNavigation(false);
			Comp->SetComponentTickEnabled(false);
			UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(DustMat, this);
			if (MID)
			{
				MID->SetVectorParameterValue(TEXT("Color"), DustColor);
				MID->SetScalarParameterValue(TEXT("Opacity"), 0.f);
				Comp->SetMaterial(0, MID);
			}
			Comp->SetupAttachment(RootComponent);
			Comp->SetAbsolute(true, true, true);
			Comp->RegisterComponent();
			Comp->SetWorldTransform(FTransform::Identity);
			Comp->SetVisibility(false);
			DustComps.Add(Comp);
			DustMIDs.Add(MID);
		}
		DustPuffs.SetNum(DustComps.Num());
	}

	// ---------------- speed lines overlay: one camera-facing translucent quad placed just in front of the lens
	SpeedLinesMat = LoadObject<UMaterialInterface>(nullptr, kSpeedLinesMatPath);
	if (Plane && SpeedLinesMat)
	{
		SpeedLinesComp = NewObject<UStaticMeshComponent>(this, TEXT("SpeedLines"));
		if (SpeedLinesComp)
		{
			SpeedLinesComp->SetMobility(EComponentMobility::Movable);
			SpeedLinesComp->SetStaticMesh(Plane);
			SpeedLinesComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			SpeedLinesComp->SetGenerateOverlapEvents(false);
			SpeedLinesComp->SetCastShadow(false);
			SpeedLinesComp->bAffectDynamicIndirectLighting = false;
			SpeedLinesComp->bAffectDistanceFieldLighting = false;
			SpeedLinesComp->bReceivesDecals = false;
			SpeedLinesComp->SetCanEverAffectNavigation(false);
			SpeedLinesComp->SetComponentTickEnabled(false);
			SpeedLinesMID = UMaterialInstanceDynamic::Create(SpeedLinesMat, this);
			if (SpeedLinesMID)
			{
				SpeedLinesMID->SetVectorParameterValue(TEXT("Color"), SpeedLinesColor);
				SpeedLinesMID->SetScalarParameterValue(TEXT("Intensity"), 0.f);
				SpeedLinesComp->SetMaterial(0, SpeedLinesMID);
			}
			SpeedLinesComp->SetupAttachment(RootComponent);
			SpeedLinesComp->SetAbsolute(true, true, true);
			SpeedLinesComp->RegisterComponent();
			SpeedLinesComp->SetWorldTransform(FTransform::Identity);
			SpeedLinesComp->SetVisibility(false);
			SpeedLinesComp->SetTranslucentSortPriority(100);
		}
	}

	// ---------------- audio: looping 2D beds (volume/pitch driven per frame) + one-shots
	SkidSound = LoadObject<USoundWave>(nullptr, kSkidSoundPath);
	WindSound = LoadObject<USoundWave>(nullptr, kWindSoundPath);
	ChainWhirSound = LoadObject<USoundWave>(nullptr, kChainWhirPath);
	SkidChirpSound = LoadObject<USoundWave>(nullptr, kSkidChirpPath);
	ExitWhooshSound = LoadObject<USoundWave>(nullptr, kExitWhooshPath);
	if (SkidSound)
	{
		SkidAudio = UGameplayStatics::CreateSound2D(this, SkidSound, 0.f, 1.f, 0.f, nullptr, false, false);
		if (SkidAudio)
		{
			SkidAudio->Play();
		}
	}
	if (WindSound)
	{
		WindAudio = UGameplayStatics::CreateSound2D(this, WindSound, 0.f, 1.f, 0.f, nullptr, false, false);
		if (WindAudio)
		{
			WindAudio->Play();
		}
	}
	if (ChainWhirSound)
	{
		ChainAudio = UGameplayStatics::CreateSound2D(this, ChainWhirSound, 0.f, 1.f, 0.f, nullptr, false, false);
		if (ChainAudio)
		{
			ChainAudio->Play();
		}
	}

	bFXReady = true;
	UE_LOG(LogTemp, Display, TEXT("[SignatureBikePawn] FX: skidMarks=%d carve=%d speedLines=%d dust=%d skidAudio=%d windAudio=%d chainAudio=%d chirp=%d whoosh=%d"),
		SkidMarkComp ? 1 : 0, CarveMarkComp ? 1 : 0, SpeedLinesComp ? 1 : 0, DustComps.Num(), SkidAudio ? 1 : 0, WindAudio ? 1 : 0, ChainAudio ? 1 : 0,
		SkidChirpSound ? 1 : 0, ExitWhooshSound ? 1 : 0);
}

void ASignatureBikePawn::InitBikePose()
{
	bPoseInited = false;
	auto Grab = [](UPoseableMeshComponent* Comp, const FName& Bone, FTransform& Out) -> bool
	{
		if (!Comp)
		{
			return false;
		}
		Out = Comp->GetBoneTransformByName(Bone, EBoneSpaces::ComponentSpace);
		return true;
	};
	bool ok = true;
	ok &= Grab(CompCrankset, TEXT("Crank"), RestCrank);
	ok &= Grab(CompPedalL, TEXT("Pedal_L"), RestPedalL);
	ok &= Grab(CompPedalR, TEXT("Pedal_R"), RestPedalR);
	ok &= Grab(CompWheelF, TEXT("Wheel_F"), RestWheelF);
	ok &= Grab(CompWheelR, TEXT("Wheel_R"), RestWheelR);
	ok &= Grab(CompFork, TEXT("Steer"), RestSteer);
	bPoseInited = ok;
	// wheel bone Y (bike local, +Y = nose) maps to pawn-local X after the -90 deg visual yaw.
	RearAxleLocalX = RestWheelR.GetLocation().Y;
	FrontAxleLocalX = RestWheelF.GetLocation().Y;
	UE_LOG(LogTemp, Display, TEXT("[SignatureBikePawn] bike pose init=%d crankLoc=%s pedalL=%s wheelF=%s wheelR=%s rearAxleX=%.1f frontAxleX=%.1f"), ok ? 1 : 0,
		*RestCrank.GetLocation().ToString(), *RestPedalL.GetLocation().ToString(), *RestWheelF.GetLocation().ToString(), *RestWheelR.GetLocation().ToString(), RearAxleLocalX, FrontAxleLocalX);
}

// ============================================================================ per-frame updates

void ASignatureBikePawn::UpdateVisuals(float Dt, bool bBrakeHeld, float Throttle)
{
	// Bike + rider point further into the slide / pivot than the actual heading.
	const float TargetVisualYaw = State.SkidBlend * State.SteerSmoothed * Tuning.SkidVisualYawDeg
		+ State.PivotBlend * State.PivotYawSign * PivotVisualYawDeg;
	VisualYawOffsetSmoothed = FMath::FInterpTo(VisualYawOffsetSmoothed, TargetVisualYaw, Dt, Tuning.SkidVisualYawResponse);

	// Small weight-shift pitch cues only; the big motion is the sideways lean.
	float TargetPitch = 0.f;
	if (State.bAirborne)
	{
		// nose up while rising, nose down while falling
		TargetPitch = FMath::Clamp(VerticalVel / FMath::Max(Tuning.HopSpeed, 1.f), -1.f, 1.f) * AirPitchDeg;
	}
	else if (State.bSkidding)
	{
		TargetPitch = SkidPitchDeg;
	}
	else if (State.bPivoting)
	{
		TargetPitch = SkidPitchDeg * 0.5f;
	}
	else if (bBrakeHeld && State.Speed > 60.f)
	{
		TargetPitch = BrakePitchDeg;
	}
	else if (Throttle > 0.f && State.Speed > 30.f)
	{
		TargetPitch = AccelPitchDeg;
	}
	PitchSmoothed = FMath::FInterpTo(PitchSmoothed, TargetPitch, Dt, PitchResponse);

	// Skid wobble: a fast little yaw/roll judder while the bike fights the slide, faded by SkidBlend.
	const float SpeedT = FMath::Clamp(FMath::Abs(State.Speed) / FMath::Max(Tuning.MaxSpeed, 1.f), 0.f, 1.f);
	WobbleTime += Dt * SkidWobbleRate * (0.55f + 0.75f * SpeedT);
	const float WobbleAmp = State.SkidBlend * (0.55f + 0.45f * FMath::Clamp(FMath::Abs(State.SlipAngleDeg) / 35.f, 0.f, 1.f));
	const float WobbleYaw = FMath::Sin(WobbleTime) * SkidWobbleYawDeg * WobbleAmp;
	const float WobbleRoll = FMath::Sin(WobbleTime * 1.31f + 0.7f) * SkidWobbleRollDeg * WobbleAmp;

	if (VisualRoot)
	{
		// Compose in PAWN space (this is the fix for the old nose-dive bug): yaw the bike nose
		// (+Y local) onto pawn forward (+X) first, then lean about pawn forward (X), then a
		// small pitch about pawn right (Y).
		//  + angle about X lifts the right side -> lean left, so negate LeanDeg (positive = lean right).
		//  + angle about Y dips the nose -> negate PitchSmoothed (positive = nose up).
		const FQuat QYaw(FVector::UpVector, FMath::DegreesToRadians(kVisualYaw + VisualYawOffsetSmoothed + WobbleYaw));
		const FQuat QLean(FVector::ForwardVector, FMath::DegreesToRadians(-(State.LeanDeg + WobbleRoll)));
		const FQuat QPitch(FVector::RightVector, FMath::DegreesToRadians(-PitchSmoothed));
		VisualRoot->SetRelativeRotation(QPitch * QLean * QYaw);
	}
}

void ASignatureBikePawn::UpdateBikePose(float Dt)
{
	if (!bPoseInited)
	{
		return;
	}
	// --- crank phase follows the rider's pedal clip so the pedals move with the feet
	float Phase = 0.f;
	if (bPedalPlaying && PedalAnim && RiderComps.Num() > 0 && RiderComps[0])
	{
		const float Len = PedalAnim->GetPlayLength();
		if (Len > 0.01f)
		{
			Phase = FMath::Fmod(RiderComps[0]->GetPosition() / Len, 1.f);
			if (Phase < 0.f)
			{
				Phase += 1.f;
			}
		}
		CrankAngleDeg = -Phase * 360.f; // negative = forward pedalling about local +X
	}
	else
	{
		CrankAngleDeg = 0.f;
	}
	const FQuat QC(kAxleAxis, FMath::DegreesToRadians(CrankAngleDeg));
	const FVector CrankHead = RestCrank.GetLocation();
	// front-end steering on the head-tube axis (fork + cockpit; front wheel composed below)
	const float SteerDeg = State.SteerSmoothed * SteerVisualDeg * FMath::Lerp(1.f, SkidSteerVisualMult, State.SkidBlend);
	const FQuat QSteer(kSteerAxisLocal, FMath::DegreesToRadians(SteerDeg));
	const FVector SteerHead = RestSteer.GetLocation();
	if (CompFork)
	{
		CompFork->SetBoneTransformByName(TEXT("Steer"), FTransform(QSteer * RestSteer.GetRotation(), SteerHead, RestSteer.GetScale3D()), EBoneSpaces::ComponentSpace);
	}
	if (CompCockpit)
	{
		CompCockpit->SetBoneTransformByName(TEXT("Steer"), FTransform(QSteer * RestSteer.GetRotation(), SteerHead, RestSteer.GetScale3D()), EBoneSpaces::ComponentSpace);
	}
	if (CompCrankset)
	{
		CompCrankset->SetBoneTransformByName(TEXT("Crank"),
			FTransform(QC * RestCrank.GetRotation(), CrankHead, RestCrank.GetScale3D()), EBoneSpaces::ComponentSpace);
	}
	// pedals orbit the BB but stay level (feet stay planted on the platforms)
	if (CompPedalL)
	{
		const FVector P = CrankHead + QC.RotateVector(RestPedalL.GetLocation() - CrankHead);
		CompPedalL->SetBoneTransformByName(TEXT("Pedal_L"), FTransform(RestPedalL.GetRotation(), P, RestPedalL.GetScale3D()), EBoneSpaces::ComponentSpace);
	}
	if (CompPedalR)
	{
		const FVector P = CrankHead + QC.RotateVector(RestPedalR.GetLocation() - CrankHead);
		CompPedalR->SetBoneTransformByName(TEXT("Pedal_R"), FTransform(RestPedalR.GetRotation(), P, RestPedalR.GetScale3D()), EBoneSpaces::ComponentSpace);
	}

	// --- wheels roll with ground speed; the rear wheel (and cog) locks while skidding
	const float FrontSpeed = State.Speed;
	const float RearSpeed = State.bSkidding ? 0.f : State.Speed;
	FrontWheelAngleDeg -= FMath::RadiansToDegrees((FrontSpeed * Dt) / FMath::Max(WheelRadiusCm, 1.f));
	RearWheelAngleDeg -= FMath::RadiansToDegrees((RearSpeed * Dt) / FMath::Max(WheelRadiusCm, 1.f));
	const FQuat QWF(kAxleAxis, FMath::DegreesToRadians(FrontWheelAngleDeg));
	const FQuat QWR(kAxleAxis, FMath::DegreesToRadians(RearWheelAngleDeg));
	if (CompWheelF)
	{
		// front wheel spins on its axle AND follows the steering rotation about the head-tube axis
		const FVector WheelPos = SteerHead + QSteer.RotateVector(RestWheelF.GetLocation() - SteerHead);
		const FQuat WheelRot = QSteer * QWF * RestWheelF.GetRotation();
		CompWheelF->SetBoneTransformByName(TEXT("Wheel_F"), FTransform(WheelRot, WheelPos, RestWheelF.GetScale3D()), EBoneSpaces::ComponentSpace);
	}
	if (CompWheelR)
	{
		CompWheelR->SetBoneTransformByName(TEXT("Wheel_R"), FTransform(QWR * RestWheelR.GetRotation(), RestWheelR.GetLocation(), RestWheelR.GetScale3D()), EBoneSpaces::ComponentSpace);
	}
	if (CompCog)
	{
		CompCog->SetBoneTransformByName(TEXT("Wheel_R"), FTransform(QWR * RestWheelR.GetRotation(), RestWheelR.GetLocation(), RestWheelR.GetScale3D()), EBoneSpaces::ComponentSpace);
	}
}

void ASignatureBikePawn::UpdateRiderAnim(float Dt)
{
	const bool bMoving = FMath::Abs(State.Speed) > 30.f;
	if (bMoving && !bPedalPlaying && PedalAnim)
	{
		for (USkeletalMeshComponent* Comp : RiderComps)
		{
			if (Comp)
			{
				Comp->SetAnimationMode(EAnimationMode::AnimationSingleNode);
				Comp->PlayAnimation(PedalAnim, true);
			}
		}
		bPedalPlaying = true;
		bIdlePlaying = false;
		LastPedalDir = 0;
	}
	else if (!bMoving && !bIdlePlaying && IdleAnim)
	{
		for (USkeletalMeshComponent* Comp : RiderComps)
		{
			if (Comp)
			{
				Comp->SetAnimationMode(EAnimationMode::AnimationSingleNode);
				Comp->PlayAnimation(IdleAnim, false);
				Comp->SetPosition(0.f, false);
			}
		}
		bIdlePlaying = true;
		bPedalPlaying = false;
		LastPedalDir = 0;
	}
	if (bPedalPlaying && PedalAnim)
	{
		if (State.bSkidding)
		{
			// fixed gear is locked to the rear wheel: legs freeze with the pedals
			for (USkeletalMeshComponent* Comp : RiderComps)
			{
				if (Comp)
				{
					Comp->SetPlayRate(0.f);
				}
			}
		}
		else
		{
			const int32 Dir = (State.Speed < 0.f) ? -1 : 1;
			const float Rate = FMath::Clamp(FMath::Abs(State.Speed) / 1400.f, 0.35f, 1.9f);
			if (Dir != LastPedalDir)
			{
				const float Len = PedalAnim->GetPlayLength();
				for (USkeletalMeshComponent* Comp : RiderComps)
				{
					if (Comp)
					{
						Comp->SetPosition(Dir < 0 ? Len * 0.999f : 0.f, false);
					}
				}
				LastPedalDir = Dir;
			}
			for (USkeletalMeshComponent* Comp : RiderComps)
			{
				if (Comp)
				{
					Comp->SetPlayRate(Dir * Rate);
				}
			}
		}
	}
}

void ASignatureBikePawn::UpdateCamera(float Dt)
{
	ShakeTime += Dt;
	ShakeTrauma = FMath::Max(0.f, ShakeTrauma - ShakeDecay * Dt);
	FovPop = (Dt > 0.f) ? FMath::FInterpTo(FovPop, 0.f, Dt, FovPopResponse) : 0.f;
	if (!Camera)
	{
		return;
	}

	// ---- intro camera timing: hold the front hero view, then blend into the chase view
	if (bIntroActive)
	{
		IntroTime += Dt;
		IntroFrontPoseT = (IntroFrontDuration > 0.01f) ? FMath::Clamp(IntroTime / IntroFrontDuration, 0.f, 1.f) : 1.f;
		if (IntroFrontDuration <= 0.01f || IntroTime >= IntroFrontDuration)
		{
			bIntroActive = false;
		}
	}
	else if (IntroBlend < 1.f)
	{
		IntroBlend = (IntroFrontBlendTime > 0.001f && Dt > 0.f) ? FMath::Min(1.f, IntroBlend + Dt / IntroFrontBlendTime) : 1.f;
	}
	const bool bInIntro = bIntroActive || IntroBlend < 1.f;

	// Chase camera only partially follows the hop height, so the bike visibly lifts off the ground;
	// on landing the hold eases back out for a soft settle.
	const float HopHoldTarget = HopOffset * (1.f - FMath::Clamp(CamHopFollow, 0.f, 1.f));
	CamHopHold = (Dt > 0.f) ? FMath::FInterpTo(CamHopHold, HopHoldTarget, Dt, CamHopLagResponse) : HopHoldTarget;

	// The camera trails the heading while skidding/pivoting so the bike is SEEN turning into the slide.
	const float LagTime = State.bPivoting ? CamPivotLagTime : (State.bSkidding ? CamSkidLagTime : CamNormalLagTime);
	const float LagTarget = FMath::Clamp(-State.YawRateDeg * LagTime, -CamLagMaxDeg, CamLagMaxDeg);
	CamYawLag = (Dt > 0.f) ? FMath::FInterpTo(CamYawLag, LagTarget, Dt, CamLagResponse) : 0.f;
	const float RollTarget = State.LeanDeg * CamRollFraction;
	CamRollRight = (Dt > 0.f) ? FMath::FInterpTo(CamRollRight, RollTarget, Dt, 9.f) : 0.f;

	const float SpeedT = FMath::Clamp(State.Speed / FMath::Max(Tuning.MaxSpeed, 1.f), 0.f, 1.2f);
	const float TargetFov = BaseFov + SpeedT * SpeedT * FovSpeedBoost + State.SkidBlend * FovSkidBoost + FovPop;
	CamFov = (Dt > 0.f) ? FMath::FInterpTo(CamFov, TargetFov, Dt, FovResponse) : TargetFov;

	const float Shake = ShakeTrauma * ShakeTrauma;
	const float N1 = FMath::Sin(ShakeTime * 27.3f);
	const float N2 = FMath::Sin(ShakeTime * 33.1f + 1.7f);
	const float N3 = FMath::Sin(ShakeTime * 21.7f + 0.6f);
	const float ShakePitch = N1 * Shake * ShakeAmpDeg;
	const float ShakeYaw = N2 * Shake * ShakeAmpDeg;
	const float ShakeRoll = N3 * Shake * ShakeAmpDeg * 0.8f;
	const FVector ShakeLoc(0.f, N2 * Shake * ShakeAmpLoc, N1 * Shake * ShakeAmpLoc);

	// ---- standard chase camera pose (back view, or first person)
	FVector ChaseLoc;
	FRotator ChaseRot;
	if (bFirstPerson)
	{
		ChaseLoc = FVector(10.f, 0.f, 128.f) + ShakeLoc * 0.5f;
		ChaseRot = FRotator(-3.f + ShakePitch, CamYawLag * 0.5f + ShakeYaw, -CamRollRight + ShakeRoll);
	}
	else
	{
		FVector Rel(-340.f, 0.f, 140.f);
		if (bCameraCollision && GetWorld())
		{
			// spring-arm style probe: sweep a small sphere from the rider's chest to the desired camera spot
			const FVector Loc = GetActorLocation();
			const FVector Pivot = Loc + FVector(0.f, 0.f, 70.f);
			const FVector Fwd = GetActorForwardVector();
			const FVector Right = GetActorRightVector();
			const FVector DesiredWorld = Loc + Fwd * Rel.X + Right * Rel.Y + FVector::UpVector * Rel.Z;
			FVector Dir = DesiredWorld - Pivot;
			const float MaxDist = Dir.Size();
			if (MaxDist > 1.f)
			{
				Dir /= MaxDist;
				FHitResult Hit;
				FCollisionQueryParams Params(SCENE_QUERY_STAT(BikeCamCollision), false, this);
				const FCollisionShape Probe = FCollisionShape::MakeSphere(FMath::Max(1.f, CamCollisionRadius));
				if (GetWorld()->SweepSingleByChannel(Hit, Pivot, Pivot + Dir * MaxDist, FQuat::Identity, ECC_WorldStatic, Probe, Params))
				{
					const float Dist = FMath::Clamp(Hit.Distance - CamCollisionPadding, CamMinDistance, MaxDist);
					const FVector CamWorld = Pivot + Dir * Dist;
					Rel = FRotator(0.f, -GetActorRotation().Yaw, 0.f).RotateVector(CamWorld - Loc);
				}
			}
		}
		ChaseLoc = Rel + ShakeLoc;
		ChaseLoc.Z -= CamHopHold;
		ChaseRot = FRotator(-14.f + ShakePitch, CamYawLag + ShakeYaw, -CamRollRight + ShakeRoll);
	}

	// ---- start-of-game front hero view, blended into the chase view after the intro or on first input
	if (bInIntro)
	{
		const float T = FMath::Clamp(IntroFrontPoseT, 0.f, 1.f);
		const float EaseT = T * T * (3.f - 2.f * T);
		// pawn-local offsets: +X is ahead of the bike, +Y is its right. Slow push-in from further out/higher.
		const FVector FrontLocal(
			FMath::Lerp(IntroFrontDistance * 1.25f, IntroFrontDistance, EaseT),
			FMath::Lerp(IntroFrontSide * 1.55f, IntroFrontSide, EaseT),
			FMath::Lerp(IntroFrontHeight + 18.f, IntroFrontHeight, EaseT));
		const FVector TargetLocal(6.f, 0.f, IntroFrontTargetHeight);
		const FRotator FrontRot = (TargetLocal - FrontLocal).Rotation();
		const float BlendLinear = bIntroActive ? 0.f : FMath::Clamp(IntroBlend, 0.f, 1.f);
		const float Blend = BlendLinear * BlendLinear * (3.f - 2.f * BlendLinear);
		if (Blend <= 0.f)
		{
			Camera->SetRelativeLocation(FrontLocal);
			Camera->SetRelativeRotation(FrontRot);
			Camera->SetFieldOfView(IntroFrontFov);
		}
		else
		{
			Camera->SetRelativeLocation(FMath::Lerp(FrontLocal, ChaseLoc, Blend));
			Camera->SetRelativeRotation(FQuat::Slerp(FQuat(FrontRot), FQuat(ChaseRot), Blend).Rotator());
			Camera->SetFieldOfView(FMath::Lerp(IntroFrontFov, CamFov, Blend));
		}
		return;
	}

	Camera->SetRelativeLocation(ChaseLoc);
	Camera->SetRelativeRotation(ChaseRot);
	Camera->SetFieldOfView(CamFov);
}

void ASignatureBikePawn::LayMarkSegment(UInstancedStaticMeshComponent* Comp, int32& Count, int32& Write, int32 MaxSeg, bool& bHasPrev, FVector& PrevPos, const FVector& Cur, const FVector& Normal, float Width, float Intensity)
{
	if (!Comp)
	{
		bHasPrev = false;
		return;
	}
	if (!bHasPrev)
	{
		PrevPos = Cur;
		bHasPrev = true;
		return;
	}
	FVector Delta = Cur - PrevPos;
	Delta.Z = 0.f;
	const float Len = Delta.Size();
	if (Len < SkidMarkMinStep)
	{
		return; // wait for enough travel so segments are long and few
	}
	if (Len > 260.f)
	{
		// teleported / reset: restart the strip instead of drawing a huge quad
		PrevPos = Cur;
		return;
	}
	const FVector SegNormal = Normal.GetSafeNormal(1.f, FVector::UpVector);
	const FVector Dir = Delta / Len;
	FVector SegDir = (Dir - SegNormal * FVector::DotProduct(Dir, SegNormal)).GetSafeNormal();
	if (SegDir.IsNearlyZero())
	{
		PrevPos = Cur;
		return;
	}
	const FQuat Rot = FRotationMatrix::MakeFromXZ(SegDir, SegNormal).ToQuat();
	const FVector Center = (PrevPos + Cur) * 0.5f + SegNormal * SkidMarkHeight;
	const FTransform Xf(Rot, Center, FVector((Len + 1.2f) / kSkidMarkSide, Width / kSkidMarkSide, 1.f));
	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	const int32 SafeMax = FMath::Max(1, MaxSeg);
	if (Count < SafeMax)
	{
		const int32 Idx = Comp->AddInstance(Xf, false);
		if (Idx >= 0)
		{
			Comp->SetCustomDataValue(Idx, 0, Intensity, false);
			Comp->SetCustomDataValue(Idx, 1, Now, false);
			Comp->MarkRenderStateDirty();
			Count = FMath::Clamp(FMath::Max(Count + 1, Idx + 1), 1, SafeMax);
		}
	}
	else
	{
		Comp->UpdateInstanceTransform(Write, Xf, false, false, true);
		Comp->SetCustomDataValue(Write, 0, Intensity, false);
		Comp->SetCustomDataValue(Write, 1, Now, false);
		Comp->MarkRenderStateDirty();
		Write = (Write + 1) % SafeMax;
	}
	PrevPos = Cur;
}

void ASignatureBikePawn::UpdateSkidMarks(float Dt)
{
	const float AbsSlip = FMath::Abs(State.SlipAngleDeg);

	// rear tyre: dark mark while the locked wheel slides, medium mark while pivoting
	const bool bSkidSliding = State.bSkidding && State.Speed > 80.f;
	const bool bPivoting = State.bPivoting && State.PivotBlend > 0.15f;
	if (SkidMarkComp && (bSkidSliding || bPivoting))
	{
		FVector Normal;
		const FVector Cur = GetRearContactPoint(&Normal);
		const float Width = SkidMarkWidth * (bSkidSliding ? 1.f : PivotMarkWidthScale);
		const float Intensity = bSkidSliding
			? FMath::Clamp(0.35f + 0.65f * FMath::Clamp((AbsSlip - 8.f) / 35.f, 0.f, 1.f), 0.35f, 1.f)
			: 0.6f;
		LayMarkSegment(SkidMarkComp, SkidMarkCount, SkidMarkWrite, FMath::Max(1, SkidMarkMaxSegments), bSkidMarkHasPrev, SkidMarkPrev, Cur, Normal, Width, Intensity);
	}
	else
	{
		bSkidMarkHasPrev = false;
	}

	// front tyre: thin, lighter scrub line laid during hard rolling carves (not while skidding/pivoting)
	const bool bCarving = !State.bSkidding && !State.bPivoting
		&& FMath::Abs(State.Speed) > CarveMarkMinSpeed && AbsSlip >= CarveSlipMinDeg;
	if (CarveMarkComp && bCarving)
	{
		FVector Normal;
		const FVector Cur = GetContactPoint(FrontAxleLocalX, &Normal);
		const float CarveIntensity = CarveMarkIntensity * FMath::Clamp((AbsSlip - CarveSlipMinDeg + 4.f) / 12.f, 0.4f, 1.f);
		LayMarkSegment(CarveMarkComp, CarveMarkCount, CarveMarkWrite, FMath::Max(1, CarveMarkMaxSegments), bCarveMarkHasPrev, CarveMarkPrev, Cur, Normal, CarveMarkWidth, CarveIntensity);
	}
	else
	{
		bCarveMarkHasPrev = false;
	}
}

void ASignatureBikePawn::UpdateSpeedLines(float Dt)
{
	if (!SpeedLinesComp)
	{
		return;
	}
	// Intensity comes from overspeed above MaxSpeed plus a short burst triggered on drift exits.
	const float OverspeedRange = FMath::Max(Tuning.MaxSpeed * (FMath::Max(1.f, Tuning.MaxOverspeedFactor) - 1.f), 1.f);
	const float OverspeedT = FMath::Clamp((State.Speed - Tuning.MaxSpeed) / OverspeedRange, 0.f, 1.f);
	SpeedLineBurst = (Dt > 0.f) ? FMath::FInterpTo(SpeedLineBurst, 0.f, Dt, FMath::Max(SpeedLineBurstDecay, 0.1f)) : 0.f;
	const float Target = FMath::Clamp(FMath::Max(OverspeedT, SpeedLineBurst), 0.f, 1.3f) * SpeedLinesOpacity;
	CurSpeedLineIntensity = (Dt > 0.f) ? FMath::FInterpTo(CurSpeedLineIntensity, Target, Dt, 12.f) : Target;
	if (CurSpeedLineIntensity < 0.015f || !Camera)
	{
		if (SpeedLinesComp->IsVisible())
		{
			SpeedLinesComp->SetVisibility(false);
		}
		return;
	}

	const float Dist = 9.f;
	const FVector CamLoc = Camera->GetComponentLocation();
	const FVector CamFwd = Camera->GetForwardVector();
	const FVector CamRight = Camera->GetRightVector();
	float Aspect = 16.f / 9.f;
	if (GEngine && GEngine->GameViewport)
	{
		FVector2D Size(0.f, 0.f);
		GEngine->GameViewport->GetViewportSize(Size);
		if (Size.Y > 1.f)
		{
			Aspect = Size.X / Size.Y;
		}
	}
	// fill the frustum at Dist plus a margin so shake/roll never reveals the quad edge
	const float HalfTan = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(CamFov, 30.f, 140.f)) * 0.5f);
	const float Height = 2.f * Dist * HalfTan / Aspect * 1.3f;
	const float Width = 2.f * Dist * HalfTan * 1.3f;
	// slow roll wobble so the streaks shimmer
	const float Roll = FMath::Sin(ShakeTime * 13.7f) * 1.6f + FMath::Sin(ShakeTime * 7.1f) * 1.0f;
	const FQuat BaseRot = FRotationMatrix::MakeFromXZ(CamRight, -CamFwd).ToQuat();
	const FQuat Rot = BaseRot * FQuat(FVector::UpVector, FMath::DegreesToRadians(Roll));
	const FVector Center = CamLoc + CamFwd * Dist;
	SpeedLinesComp->SetWorldTransform(FTransform(Rot, Center, FVector(Width / 100.f, Height / 100.f, 1.f)));
	if (SpeedLinesMID)
	{
		SpeedLinesMID->SetScalarParameterValue(TEXT("Intensity"), FMath::Clamp(CurSpeedLineIntensity, 0.f, 1.3f));
	}
	if (!SpeedLinesComp->IsVisible())
	{
		SpeedLinesComp->SetVisibility(true);
	}
}

void ASignatureBikePawn::PlayOneShot(USoundWave* Sound, float Volume, float Pitch)
{
	if (Sound && Volume > 0.001f)
	{
		UGameplayStatics::PlaySound2D(this, Sound, Volume, FMath::Clamp(Pitch, 0.3f, 3.f));
	}
}

void ASignatureBikePawn::SpawnDustPuff(const FVector& At, const FVector& ExtraVel, float SizeScale, const FLinearColor& Color)
{
	if (DustPuffs.Num() == 0)
	{
		return;
	}
	int32 Best = INDEX_NONE;
	float Oldest = -1.f;
	for (int32 i = 0; i < DustPuffs.Num(); ++i)
	{
		if (!DustPuffs[i].bActive)
		{
			Best = i;
			break;
		}
		const float T = DustPuffs[i].Age / FMath::Max(DustPuffs[i].Life, 0.01f);
		if (T > Oldest)
		{
			Oldest = T;
			Best = i;
		}
	}
	if (Best == INDEX_NONE || !DustComps.IsValidIndex(Best))
	{
		return;
	}
	FSignatureDustPuff& P = DustPuffs[Best];
	P.bActive = true;
	P.Pos = At;
	P.Age = 0.f;
	P.Life = FMath::FRandRange(FMath::Min(DustLifeMin, DustLifeMax), FMath::Max(DustLifeMin, DustLifeMax));
	P.StartSize = DustSizeStart * SizeScale * FMath::FRandRange(0.8f, 1.25f);
	P.EndSize = DustSizeEnd * SizeScale * FMath::FRandRange(0.8f, 1.25f);
	P.Angle = FMath::FRandRange(0.f, 360.f);
	P.Spin = FMath::FRandRange(-90.f, 90.f);
	const FVector Rand2D(FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f), 0.f);
	P.Vel = ExtraVel + Rand2D * FMath::FRandRange(20.f, 70.f) + FVector(0.f, 0.f, FMath::FRandRange(0.5f, 1.f) * DustRise);
	if (DustMIDs.IsValidIndex(Best) && DustMIDs[Best])
	{
		DustMIDs[Best]->SetVectorParameterValue(TEXT("Color"), Color);
	}
}

void ASignatureBikePawn::SpawnRearDustBurst(int32 Count, float SizeScale, const FLinearColor& Color, float ExtraVelScale)
{
	if (Count <= 0)
	{
		return;
	}
	FVector Normal;
	const FVector Rear = GetRearContactPoint(&Normal);
	const FVector ExtraVel = State.Velocity * ExtraVelScale;
	for (int32 i = 0; i < Count; ++i)
	{
		const FVector Jitter(FMath::FRandRange(-12.f, 12.f), FMath::FRandRange(-12.f, 12.f), 0.f);
		SpawnDustPuff(Rear + Normal * FMath::FRandRange(6.f, 18.f) + Jitter, ExtraVel, SizeScale, Color);
	}
}

void ASignatureBikePawn::UpdateDust(float Dt)
{
	if (!bFXReady || DustPuffs.Num() == 0 || DustComps.Num() != DustPuffs.Num())
	{
		return;
	}

	// emit while the locked rear tyre is sliding and while pivoting on the spot
	const bool bSkidSliding = State.bSkidding && State.Speed > 120.f;
	const bool bPivotSliding = State.bPivoting;
	if (bSkidSliding || bPivotSliding)
	{
		FVector Normal;
		const FVector Rear = GetRearContactPoint(&Normal);
		float Rate = 0.f;
		FVector ExtraVel = State.Velocity * 0.10f;
		if (bSkidSliding)
		{
			const float SlipT = FMath::Clamp(FMath::Abs(State.SlipAngleDeg) / 35.f, 0.25f, 1.5f);
			const float SpeedT = FMath::Clamp(State.Speed / 1300.f, 0.3f, 1.2f);
			Rate = DustRate * SlipT * SpeedT;
		}
		if (bPivotSliding)
		{
			Rate = FMath::Max(Rate, DustRate * 0.5f * State.PivotBlend);
			ExtraVel = State.Velocity * 0.08f;
		}
		DustSpawnAccum += Rate * Dt;
		int32 Guard = 0;
		while (DustSpawnAccum >= 1.f && Guard++ < 8)
		{
			DustSpawnAccum -= 1.f;
			const FVector Jitter(FMath::FRandRange(-8.f, 8.f), FMath::FRandRange(-8.f, 8.f), 0.f);
			const FVector At = Rear + Normal * FMath::FRandRange(4.f, 12.f) + Jitter;
			SpawnDustPuff(At, ExtraVel, 1.f, DustColor);
		}
	}
	else
	{
		DustSpawnAccum = FMath::Min(DustSpawnAccum, 0.9f);
	}

	FVector CamRight = FVector::RightVector;
	FVector CamFwd = FVector::ForwardVector;
	if (Camera)
	{
		CamRight = Camera->GetRightVector();
		CamFwd = Camera->GetForwardVector();
	}
	const FQuat BaseRot = FRotationMatrix::MakeFromXZ(CamRight, -CamFwd).ToQuat();

	for (int32 i = 0; i < DustPuffs.Num(); ++i)
	{
		FSignatureDustPuff& P = DustPuffs[i];
		UStaticMeshComponent* Comp = DustComps[i];
		UMaterialInstanceDynamic* MID = DustMIDs.IsValidIndex(i) ? DustMIDs[i].Get() : nullptr;
		if (!Comp)
		{
			continue;
		}
		if (!P.bActive)
		{
			if (Comp->IsVisible())
			{
				Comp->SetVisibility(false);
			}
			continue;
		}
		P.Age += Dt;
		if (P.Age >= P.Life)
		{
			P.bActive = false;
			Comp->SetVisibility(false);
			continue;
		}
		const float T = FMath::Clamp(P.Age / P.Life, 0.f, 1.f);
		P.Vel *= FMath::Exp(-DustDrag * Dt);
		P.Pos += P.Vel * Dt;
		P.Angle += P.Spin * Dt;
		const float Size = FMath::Lerp(P.StartSize, P.EndSize, FMath::Sqrt(T));
		const float Alpha = DustOpacity * FMath::Pow(1.f - T, 1.4f) * FMath::Min(1.f, T * 12.f);
		const FQuat Rot = BaseRot * FQuat(FVector::UpVector, FMath::DegreesToRadians(P.Angle));
		Comp->SetWorldTransform(FTransform(Rot, P.Pos, FVector(Size / kSkidMarkSide)));
		if (MID)
		{
			MID->SetScalarParameterValue(TEXT("Opacity"), Alpha);
		}
		if (!Comp->IsVisible())
		{
			Comp->SetVisibility(true);
		}
	}
}

void ASignatureBikePawn::UpdateAudio(float Dt)
{
	const float SpeedT = FMath::Clamp(FMath::Abs(State.Speed) / FMath::Max(Tuning.MaxSpeed, 1.f), 0.f, 1.f);
	const float PivotSlide = State.PivotBlend * 0.85f;
	const float Slide = FMath::Max(State.SkidBlend, PivotSlide);
	const float SlipT = FMath::Clamp(FMath::Abs(State.SlipAngleDeg) / 45.f, 0.f, 1.f);
	const float Scrub = FMath::Max(SlipT, PivotSlide);
	if (SkidAudio)
	{
		const float Target = Slide * (0.55f + 0.45f * Scrub) * (0.62f + 0.38f * SpeedT) * SkidVolume;
		CurSkidVol = (Dt > 0.f) ? FMath::FInterpTo(CurSkidVol, Target, Dt, 9.f) : Target;
		SkidAudio->SetVolumeMultiplier(CurSkidVol);
		SkidAudio->SetPitchMultiplier(0.86f + 0.20f * SpeedT + 0.10f * Scrub);
	}
	if (WindAudio)
	{
		const float Target = WindVolume * FMath::Pow(SpeedT, 1.6f);
		CurWindVol = (Dt > 0.f) ? FMath::FInterpTo(CurWindVol, Target, Dt, 3.5f) : Target;
		WindAudio->SetVolumeMultiplier(CurWindVol);
		WindAudio->SetPitchMultiplier(0.85f + 0.25f * SpeedT);
	}
	if (ChainAudio)
	{
		// fixed gear: the chain whirs whenever the wheels (and pedals) turn; it stops while the rear is locked / pivoting.
		const float AbsV = FMath::Abs(State.Speed);
		const bool bPedaling = !State.bSkidding && !State.bPivoting && AbsV > 30.f;
		const float Target = bPedaling ? ChainVolume * FMath::Clamp(AbsV / FMath::Max(Tuning.MaxSpeed, 1.f), 0.25f, 1.f) : 0.f;
		CurChainVol = (Dt > 0.f) ? FMath::FInterpTo(CurChainVol, Target, Dt, 8.f) : Target;
		ChainAudio->SetVolumeMultiplier(CurChainVol);
		// pitch follows the pedal cadence (clip rate in UpdateRiderAnim is Abs(Speed)/1400)
		ChainAudio->SetPitchMultiplier(FMath::Clamp(AbsV / 1400.f, 0.35f, 1.9f));
	}
}

void ASignatureBikePawn::RunSelfTestInput(float Dt, float& Throttle, float& SteerInput, bool& bBrake, bool& bSkidKey, bool& bPivotKey)
{
	SelfTestTime += Dt;
	const float PhaseLen = 1.2f;
	const int32 Phase = FMath::Clamp(FMath::FloorToInt(SelfTestTime / PhaseLen), 0, 6);

	auto InjectSpeed = [this](float Speed)
	{
		FVector Fwd = FRotator(0.f, State.HeadingYaw, 0.f).Vector();
		Fwd.Z = 0.f;
		Fwd.Normalize();
		State.Velocity = Fwd * Speed;
		State.Speed = Speed;
	};

	if (Phase != SelfTestPhase)
	{
		if (SelfTestPhase >= 0)
		{
			const FRotator VisRot = VisualRoot ? VisualRoot->GetRelativeRotation() : FRotator::ZeroRotator;
			UE_LOG(LogTemp, Display, TEXT("[BikeSelfTest] END phase %d: speed=%.0f yaw=%.1f yawRate=%.1f slip=%.1f lean=%.1f chain=%d air=%d maxHop=%.1f visRot=(P%.1f Y%.1f R%.1f) maxYawRate=%.1f maxSlip=%.1f maxLean=%.1f marks=%d carve=%d"),
				SelfTestPhase, State.Speed, State.HeadingYaw, State.YawRateDeg, State.SlipAngleDeg, State.LeanDeg, State.SkidChain, State.bAirborne ? 1 : 0, SelfTestMaxHop,
				VisRot.Pitch, VisRot.Yaw, VisRot.Roll, SelfTestMaxYawRate, SelfTestMaxSlip, SelfTestMaxLean, SkidMarkCount, CarveMarkCount);
		}
		SelfTestPhase = Phase;
		SelfTestMaxYawRate = 0.f;
		SelfTestMaxSlip = 0.f;
		SelfTestMaxLean = 0.f;
		SelfTestMaxHop = 0.f;
		SelfTestLogAccum = 0.f;
		ResetRide();
		if (Phase == 0 || Phase == 1)
		{
			InjectSpeed(1800.f);
		}
		else if (Phase == 2)
		{
			InjectSpeed(500.f);
		}
		else if (Phase == 5)
		{
			InjectSpeed(650.f);
			DoHop();
		}
		UE_LOG(LogTemp, Display, TEXT("[BikeSelfTest] BEGIN phase %d at t=%.2f loc=%s"), Phase, SelfTestTime, *GetActorLocation().ToString());
	}

	switch (Phase)
	{
	case 0: Throttle = 1.f; SteerInput = 1.f; bBrake = false; bSkidKey = false; bPivotKey = false; break; // sharp carve
	case 1: // skid + steer, then release in the last 0.3 s to exercise the exit slingshot feedback
		Throttle = 1.f; SteerInput = 1.f; bBrake = false; bPivotKey = false;
		bSkidKey = (SelfTestTime - PhaseLen) < 0.9f;
		break;
	case 2: Throttle = 0.f; SteerInput = 1.f; bBrake = false; bSkidKey = false; bPivotKey = true; break;  // low-speed pivot
	case 3: Throttle = 0.f; SteerInput = 0.f; bBrake = true; bSkidKey = false; bPivotKey = false; break;  // brake -> reverse
	case 5: Throttle = 0.f; SteerInput = 0.f; bBrake = false; bSkidKey = false; bPivotKey = false; break;  // hop (airborne)
	default: Throttle = 0.f; SteerInput = 0.f; bBrake = false; bSkidKey = false; bPivotKey = false; break;
	}

	SelfTestLogAccum += Dt;
	SelfTestMaxHop = FMath::Max(SelfTestMaxHop, HopOffset);
	if (SelfTestLogAccum >= 0.4f)
	{
		SelfTestLogAccum = 0.f;
		SelfTestMaxYawRate = FMath::Max(SelfTestMaxYawRate, FMath::Abs(State.YawRateDeg));
		SelfTestMaxSlip = FMath::Max(SelfTestMaxSlip, FMath::Abs(State.SlipAngleDeg));
		SelfTestMaxLean = FMath::Max(SelfTestMaxLean, FMath::Abs(State.LeanDeg));
		UE_LOG(LogTemp, Display, TEXT("[BikeSelfTest] p%d t=%.2f speed=%.0f yaw=%.1f yawRate=%.1f slip=%.1f lean=%.1f skid=%d pivot=%d rev=%d air=%d hop=%.1f chain=%d perfect=%.2f"), Phase, SelfTestTime, State.Speed, State.HeadingYaw, State.YawRateDeg, State.SlipAngleDeg, State.LeanDeg, State.bSkidding ? 1 : 0, State.bPivoting ? 1 : 0, State.bReversing ? 1 : 0, State.bAirborne ? 1 : 0, HopOffset, State.SkidChain, State.PerfectDriftTime);
	}
	if (SelfTestTime >= 7.45f)
	{
		UE_LOG(LogTemp, Display, TEXT("[BikeSelfTest] DONE"));
		FGenericPlatformMisc::RequestExit(false);
	}
}

void ASignatureBikePawn::UpdateTelemetry(float Dt)
{
	if (!bShowTelemetry || !GEngine)
	{
		return;
	}
	GEngine->AddOnScreenDebugMessage(kTelemetryKey, 0.f, FColor::Yellow, FString::Printf(
		TEXT("Bike  %5.0f cm/s (%4.0f km/h)  yaw %+6.1f deg/s  slip %+5.1f deg  lean %+5.1f deg  chain %d%s  %s%s%s%s"),
		State.Speed, State.Speed * 0.036f, State.YawRateDeg, State.SlipAngleDeg, State.LeanDeg, State.SkidChain,
		State.bPerfectDrift ? TEXT(" PERFECT") : TEXT(""),
		State.bSkidding ? TEXT("SKID ") : TEXT("     "),
		State.bReversing ? TEXT("REV ") : TEXT(""),
		State.bPivoting ? TEXT("PIVOT ") : TEXT(""),
		State.bAirborne ? TEXT("AIR") : TEXT("")));
}

// ============================================================================ lifecycle

void ASignatureBikePawn::BeginPlay()
{
	Super::BeginPlay();
	SetupAssets();
	InitBikePose();
	SetupEffects();
	SetupGameplayActors();
	SpawnLocation = GetActorLocation();
	SpawnYaw = GetActorRotation().Yaw;
	SignatureBike::ResetState(State, SpawnYaw);
	bSelfTest = FParse::Param(FCommandLine::Get(), TEXT("BikeSelfTest"));
	CamFov = BaseFov;
	// start-of-game front view: hold it for IntroFrontDuration, or skip on the first input / C / R
	bIntroActive = bPlayIntroCamera;
	IntroTime = 0.f;
	IntroFrontPoseT = 0.f;
	IntroBlend = bPlayIntroCamera ? 0.f : 1.f;
	// initialise camera/FX independent state before first frame
	UpdateVisuals(0.f, false, 0.f);
	UpdateCamera(0.f);
	// start in the static riding hold
	if (IdleAnim)
	{
		for (USkeletalMeshComponent* Comp : RiderComps)
		{
			if (Comp)
			{
				Comp->SetAnimationMode(EAnimationMode::AnimationSingleNode);
				Comp->PlayAnimation(IdleAnim, false);
				Comp->SetPosition(0.f, false);
			}
		}
		bIdlePlaying = true;
		bPedalPlaying = false;
	}
	SnapToFloor();
}

void ASignatureBikePawn::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (SkidAudio)
	{
		SkidAudio->Stop();
	}
	if (WindAudio)
	{
		WindAudio->Stop();
	}
	if (ChainAudio)
	{
		ChainAudio->Stop();
	}
	Super::EndPlay(EndPlayReason);
}

void ASignatureBikePawn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Dt = FMath::Clamp(DeltaSeconds, 0.f, 0.05f);
	TrafficHitCooldown = FMath::Max(0.f, TrafficHitCooldown - Dt);
	APlayerController* PC = Cast<APlayerController>(GetController());

	float Throttle = 0.f;
	float SteerInput = 0.f;
	bool bBrake = false;
	bool bSkidKey = false;
	bool bPivotKey = false;
	bool bCamKey = false;
	bool bResetKey = false;
	bool bTelemetryKey = false;

	if (bSelfTest)
	{
		RunSelfTestInput(Dt, Throttle, SteerInput, bBrake, bSkidKey, bPivotKey);
	}
	else if (bUseScriptedInput)
	{
		Throttle = ScriptedThrottle;
		SteerInput = ScriptedSteer;
		bBrake = bScriptedBrake;
		bSkidKey = bScriptedSkid;
		bPivotKey = bScriptedPivot;
	}
	else if (PC)
	{
		const bool bW = PC->IsInputKeyDown(EKeys::W) || PC->IsInputKeyDown(EKeys::Up);
		const bool bS = PC->IsInputKeyDown(EKeys::S) || PC->IsInputKeyDown(EKeys::Down);
		const bool bA = PC->IsInputKeyDown(EKeys::A) || PC->IsInputKeyDown(EKeys::Left);
		const bool bD = PC->IsInputKeyDown(EKeys::D) || PC->IsInputKeyDown(EKeys::Right);
		Throttle = bW ? 1.f : 0.f;
		bBrake = bS;
		SteerInput = (bD ? 1.f : 0.f) - (bA ? 1.f : 0.f);
		// Space: double-tap = hop; hold = skid (after a tiny hold delay so a hop tap never flashes a skid)
		const bool bShiftOrMouse = PC->IsInputKeyDown(EKeys::LeftShift) || PC->IsInputKeyDown(EKeys::RightShift)
			|| PC->IsInputKeyDown(EKeys::MiddleMouseButton) || PC->IsInputKeyDown(EKeys::X);
		const bool bSpaceNow = PC->IsInputKeyDown(EKeys::SpaceBar);
		SpaceTapTimer += Dt;
		if (bSpaceNow && !bPrevSpaceKey)
		{
			if (SpaceTapTimer <= HopDoubleTapWindow && !bInAir)
			{
				DoHop();
				bHopConsumeSpace = true;
			}
			SpaceTapTimer = 0.f;
			SpaceHoldTime = 0.f;
		}
		if (bSpaceNow)
		{
			SpaceHoldTime += Dt;
		}
		else
		{
			bHopConsumeSpace = false;
			SpaceHoldTime = 0.f;
		}
		bPrevSpaceKey = bSpaceNow;
		const bool bSpaceSkid = bSpaceNow && !bHopConsumeSpace && SpaceHoldTime >= SpaceSkidHoldDelay;
		bSkidKey = bShiftOrMouse || bSpaceSkid;
		bPivotKey = PC->IsInputKeyDown(EKeys::Q);
		bCamKey = PC->IsInputKeyDown(EKeys::C);
		bResetKey = PC->IsInputKeyDown(EKeys::R);
		bTelemetryKey = PC->IsInputKeyDown(EKeys::T);

		if (bCamKey && !bPrevCamKey)
		{
			bFirstPerson = !bFirstPerson;
			bIntroActive = false;
		}
		bPrevCamKey = bCamKey;
		if (bResetKey && !bPrevResetKey)
		{
			ResetRide();
		}
		bPrevResetKey = bResetKey;
		if (bTelemetryKey && !bPrevTelemetryKey)
		{
			bShowTelemetry = !bShowTelemetry;
		}
		bPrevTelemetryKey = bTelemetryKey;
	}

	// HUD keycap highlight states (reflect the effective controls, works for scripted input too)
	bKeyW = Throttle > 0.1f;
	bKeyS = bBrake;
	bKeyA = SteerInput < -0.1f;
	bKeyD = SteerInput > 0.1f;
	bKeySpace = bSkidKey || (PC && PC->IsInputKeyDown(EKeys::SpaceBar));

	// first movement input skips the front intro camera and starts blending to the chase view
	if (bIntroActive && (Throttle > 0.f || FMath::Abs(SteerInput) > 0.1f || bBrake || bSkidKey || bPivotKey || bInAir))
	{
		bIntroActive = false;
	}

	// ---------------- hop vertical motion (before the handling step so State.bAirborne is current)
	float VerticalDelta = 0.f;
	if (bInAir)
	{
		const float OldOffset = HopOffset;
		HopAirTime += Dt;
		VerticalVel -= Tuning.HopGravity * Dt;
		const float NewOffset = HopOffset + VerticalVel * Dt;
		if (NewOffset <= 0.f && VerticalVel < 0.f)
		{
			// landing
			const float ImpactSpeed = -VerticalVel;
			HopOffset = 0.f;
			VerticalVel = 0.f;
			bInAir = false;
			ShakeTrauma = FMath::Min(1.f, ShakeTrauma + HopLandShake * FMath::Clamp(ImpactSpeed / FMath::Max(Tuning.HopSpeed, 1.f), 0.4f, 1.2f));
			SpawnRearDustBurst(HopLandDustCount, HopLandDustScale, DustColor, 0.16f);
			PlayOneShot(SkidChirpSound, SkidChirpVolume * 0.6f, 0.82f);
			if (bHopScored)
			{
				const float Bank = FMath::RoundToFloat(HopScore + HopAirTime * HopAirTimeBonus);
				Score += Bank;
				HopsLanded++;
				if (bShowDriftPopups)
				{
					PushHudPopup(FString::Printf(TEXT("HOP  +%d"), FMath::RoundToInt(Bank)), FLinearColor(0.92f, 0.94f, 0.96f, 1.f), 0.82f);
				}
			}
			bHopScored = false;
			HopAirTime = 0.f;
			SnapToFloor();
		}
		else
		{
			HopOffset = NewOffset;
		}
		VerticalDelta = HopOffset - OldOffset;
	}
	State.bAirborne = bInAir;

	// ---------------- handling model
	SignatureBike::StepState(State, Tuning, Dt, Throttle, SteerInput, bBrake, bSkidKey, bPivotKey);
	const bool bSkidStarted = State.bSkidding && !bWasSkidding;
	const bool bPivotStarted = State.bPivoting && !bWasPivoting;

	// ---------------- drift scoring: points build while sliding, bank on a clean exit, lost if bailed
	if (bSkidStarted)
	{
		PendingDriftPoints = 0.f;
	}
	if (State.bSkidding && !State.bAirborne)
	{
		const float SpeedFactor = FMath::Clamp(FMath::Abs(State.Speed) / FMath::Max(Tuning.MaxSpeed, 1.f), 0.f, 1.f);
		PendingDriftPoints += FMath::Abs(State.SlipAngleDeg) * (0.35f + 0.65f * SpeedFactor) * DriftPointsPerSecond * Dt;
	}
	else if (bWasSkidding && !State.bSkidding && !State.bExitBoostFired)
	{
		PendingDriftPoints = 0.f; // skid ended without a clean exit: no bank
	}

	if (bSkidStarted)
	{
		ShakeTrauma = FMath::Max(ShakeTrauma, ShakeSkidEntry);
		const float SpeedT = FMath::Clamp(FMath::Abs(State.Speed) / FMath::Max(Tuning.MaxSpeed, 1.f), 0.f, 1.f);
		PlayOneShot(SkidChirpSound, SkidChirpVolume * FMath::Clamp(0.55f + 0.45f * SpeedT, 0.45f, 1.f), 0.90f + 0.10f * SpeedT);
	}
	if (bPivotStarted)
	{
		ShakeTrauma = FMath::Max(ShakeTrauma, ShakePivotEntry);
		FovPop = FMath::Max(FovPop, FovExitPop * 0.55f);
		PlayOneShot(SkidChirpSound, SkidChirpVolume * 0.55f, 1.04f);
	}
	if (State.bSkidEntryFired)
	{
		SpawnRearDustBurst(4, 1.15f, DustColor, 0.15f);
	}
	if (bPivotStarted)
	{
		SpawnRearDustBurst(PivotDustCount, 1.05f, DustColor, 0.08f);
	}
	if (State.bExitBoostFired)
	{
		// Drift exit slingshot feedback: FOV pop + shake + dust burst scale with the boost,
		// and PERFECT / CHAIN exits get the brighter golden burst + popup.
		const float BoostScale = FMath::Clamp(State.LastExitBoost / FMath::Max(Tuning.SkidExitBoost, 1.f), 1.f, 2.6f);
		FovPop = FMath::Max(FovPop, FovExitPop * BoostScale);
		ShakeTrauma = FMath::Min(1.f, ShakeTrauma + ShakeDriftExit * FMath::Min(BoostScale, 2.f));
		SpeedLineBurst = FMath::Max(SpeedLineBurst, State.bPerfectExitFired ? 1.15f : (State.SkidChain >= 2 ? 0.85f : 0.6f));
		PlayOneShot(ExitWhooshSound,
			ExitWhooshVolume * FMath::Clamp(0.85f + 0.15f * (BoostScale - 1.f), 0.85f, 1.25f) * (State.bPerfectExitFired ? 1.08f : 1.f),
			0.96f + 0.04f * (BoostScale - 1.f) + (State.bPerfectExitFired ? 0.04f : 0.f));
		if (State.bPerfectExitFired)
		{
			SpawnRearDustBurst(PerfectDustCount, 1.35f, PerfectDustColor, 0.24f);
		}
		else
		{
			SpawnRearDustBurst(ExitDustCount, 1.15f, ExitDustColor, 0.18f);
		}
		// bank the drift points: chain multiplier + flat PERFECT bonus
		const float ChainMult = 1.f + ChainScoreBonus * FMath::Max(0, State.SkidChain - 1);
		const float Bank = FMath::RoundToFloat(PendingDriftPoints * ChainMult + (State.bPerfectExitFired ? PerfectDriftBonus : 0.f));
		PendingDriftPoints = 0.f;
		Score += Bank;
		if (bShowDriftPopups && Bank >= 10.f)
		{
			FString Msg;
			FLinearColor Col(0.92f, 0.94f, 0.96f, 1.f);
			if (State.bPerfectExitFired)
			{
				Msg = State.SkidChain >= 2 ? FString::Printf(TEXT("PERFECT DRIFT x%d  +%d"), State.SkidChain, FMath::RoundToInt(Bank)) : FString::Printf(TEXT("PERFECT DRIFT  +%d"), FMath::RoundToInt(Bank));
				Col = FLinearColor(1.f, 0.86f, 0.35f, 1.f);
			}
			else if (State.SkidChain >= 2)
			{
				Msg = FString::Printf(TEXT("CHAIN x%d  +%d"), State.SkidChain, FMath::RoundToInt(Bank));
				Col = FLinearColor(0.55f, 0.88f, 1.f, 1.f);
			}
			else
			{
				Msg = FString::Printf(TEXT("DRIFT  +%d"), FMath::RoundToInt(Bank));
			}
			PushHudPopup(Msg, Col, 1.f);
		}
	}
	bWasSkidding = State.bSkidding;
	bWasPivoting = State.bPivoting;

	// ---------------- face the heading, then move + collide
	SetActorRotation(FRotator(0.f, State.HeadingYaw, 0.f));
	FHitResult Hit;
	FVector Velocity = State.Velocity;
	AddActorWorldOffset(Velocity * Dt + FVector(0.f, 0.f, VerticalDelta), true, &Hit);
	if (Hit.bBlockingHit && Hit.ImpactNormal.Z > 0.6f)
	{
		// floor contact (rare here: the hop height is integrated analytically) - make sure we are grounded
		if (bInAir)
		{
			bInAir = false;
			HopOffset = 0.f;
			VerticalVel = 0.f;
			State.bAirborne = false;
		}
	}
	else if (Hit.bBlockingHit && Hit.ImpactNormal.Z < -0.6f)
	{
		// ceiling: stop rising, keep falling
		VerticalVel = FMath::Min(VerticalVel, 0.f);
	}
	else if (Hit.bBlockingHit)
	{
		// low curb / step (<= 24 cm above the current floor): climb onto it instead of bouncing off
		bool bSteppedUp = false;
		const FVector LocNow = GetActorLocation();
		const float GroundZNow = LocNow.Z - kCapsuleHalfHeight;
		if (!bInAir && Hit.ImpactPoint.Z <= GroundZNow + 24.f && Hit.ImpactPoint.Z >= GroundZNow - 5.f && GetWorld())
		{
			FVector Dir2D = Velocity;
			Dir2D.Z = 0.f;
			if (Dir2D.Normalize())
			{
				const FVector Probe(LocNow.X + Dir2D.X * 42.f, LocNow.Y + Dir2D.Y * 42.f, 0.f);
				FHitResult StepHit;
				FCollisionQueryParams StepParams(SCENE_QUERY_STAT(BikeCurbStep), false, this);
				if (GetWorld()->LineTraceSingleByChannel(StepHit, FVector(Probe.X, Probe.Y, LocNow.Z + 30.f),
					FVector(Probe.X, Probe.Y, LocNow.Z - 90.f), ECC_WorldStatic, StepParams))
				{
					const float StepZ = StepHit.ImpactPoint.Z;
					if (StepZ > GroundZNow + 1.f && StepZ <= GroundZNow + 24.f)
					{
						SetActorLocation(FVector(Probe.X, Probe.Y, StepZ + kCapsuleHalfHeight + 0.2f), false, nullptr, ETeleportType::TeleportPhysics);
						bSteppedUp = true;
					}
				}
			}
		}
		if (!bSteppedUp)
		{
			FVector N2D(Hit.ImpactNormal.X, Hit.ImpactNormal.Y, 0.f);
			N2D.Normalize();
			const float Into = FVector::DotProduct(Velocity, N2D);
			const float SpeedBefore = Velocity.Size2D();
			if (Into < 0.f)
			{
				Velocity -= N2D * (Into * 1.04f);
			}
			Velocity *= 0.86f;
			const float V2 = Velocity.Size2D();
			float NewYaw = State.HeadingYaw;
			if (V2 > 40.f)
			{
				// nudge the heading toward the slide direction so you glance off instead of sticking
				const float SlideYaw = Velocity.Rotation().Yaw;
				NewYaw = State.HeadingYaw + FMath::FindDeltaAngleDegrees(State.HeadingYaw, SlideYaw) * 0.5f;
			}
			SignatureBike::SyncAfterCollision(State, NewYaw, Velocity);
			SetActorRotation(FRotator(0.f, State.HeadingYaw, 0.f));
			if (SpeedBefore > 250.f)
			{
				ShakeTrauma = FMath::Min(1.f, ShakeTrauma + ShakeCollisionScale * FMath::Clamp(FMath::Abs(Into) / 1900.f, 0.05f, 0.6f));
			}
			AddActorWorldOffset(N2D * FMath::Max(1.5f, Hit.PenetrationDepth), false, nullptr, ETeleportType::TeleportPhysics);
		}
	}

	// ---------------- ground follow: climb 15 cm curbs / step down from sidewalks smoothly
	if (!bInAir)
	{
		if (UWorld* W = GetWorld())
		{
			const FVector Loc = GetActorLocation();
			const float GroundZ = Loc.Z - kCapsuleHalfHeight;
			FHitResult FloorHit;
			FCollisionQueryParams FloorParams(SCENE_QUERY_STAT(BikeGroundFollow), false, this);
			if (W->LineTraceSingleByChannel(FloorHit, FVector(Loc.X, Loc.Y, GroundZ + 45.f), FVector(Loc.X, Loc.Y, GroundZ - 90.f), ECC_WorldStatic, FloorParams))
			{
				// only ever step UP by a curb (<= 26 cm); never teleport onto a car roof / obstacle top
				const float FloorZ = FloorHit.ImpactPoint.Z;
				if (FloorZ <= GroundZ + 26.f)
				{
					const float TargetZ = FloorZ + kCapsuleHalfHeight + 0.2f;
					const float DeltaZ = TargetZ - Loc.Z;
					if (FMath::Abs(DeltaZ) > 0.25f)
					{
						FVector NewLoc = Loc;
						NewLoc.Z = (DeltaZ > 0.f) ? FMath::FInterpTo(Loc.Z, TargetZ, Dt, 28.f) : TargetZ;
						SetActorLocation(NewLoc, false, nullptr, ETeleportType::TeleportPhysics);
					}
				}
			}
		}
	}

	// ---------------- pickups & pothole hazards
	UpdateGameplayPickups(Dt);

	// ---------------- visuals & feedback
	UpdateVisuals(Dt, bBrake, Throttle);
	UpdateCamera(Dt);
	UpdateSpeedLines(Dt);
	UpdateRiderAnim(Dt);
	UpdateBikePose(Dt);
	UpdateSkidMarks(Dt);
	UpdateDust(Dt);
	UpdateAudio(Dt);
	UpdateTelemetry(Dt);
}
