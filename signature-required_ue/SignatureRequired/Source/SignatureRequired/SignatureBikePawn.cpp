// Copyright (c) dblab. Signature Required.

#include "SignatureBikePawn.h"
#include "SignaturePlayerController.h"

#if PLATFORM_WASM
#include <emscripten/emscripten.h>
#endif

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
#include "SignatureGameMode.h"
#include "SignatureTraffic.h"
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
	// VisualRoot rest offset from the capsule centre: the bike origin sits at tyre-contact height.
	const FVector kVisualBaseLoc(0.f, 0.f, -50.f);
	// Wheelie pose blend rates (smoothing responses, 1/s).
	constexpr float kWheelieBlendIn = 9.f;
	constexpr float kWheelieBlendOut = 4.5f;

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
	const TCHAR* kCanClankPath = TEXT("/Game/SignatureRequired/Bike/FX/Audio/SW_CanClank.SW_CanClank");
	const TCHAR* kTireThumpPath = TEXT("/Game/SignatureRequired/Bike/FX/Audio/SW_TireThump.SW_TireThump");
	const TCHAR* kImpactThudPath = TEXT("/Game/SignatureRequired/Bike/FX/Audio/SW_ImpactThud.SW_ImpactThud");
	const TCHAR* kHaloChimePath = TEXT("/Game/SignatureRequired/Bike/FX/Audio/SW_HaloChime.SW_HaloChime");
	const TCHAR* kSirenPath = TEXT("/Game/SignatureRequired/Bike/FX/Audio/SW_Siren.SW_Siren");
	const TCHAR* kHaloCardMatPath = TEXT("/Game/SignatureRequired/Bike/FX/M_Halo.M_Halo");
	const TCHAR* kHaloCoreMatPath = TEXT("/Game/SignatureRequired/Bike/FX/M_HaloCore.M_HaloCore");
	const TCHAR* kHaloBurstMatPath = TEXT("/Game/SignatureRequired/Bike/FX/M_HaloBurst.M_HaloBurst");
	const TCHAR* kHaloHoopMeshPath = TEXT("/Game/SignatureRequired/Bike/FX/SM_HaloHoop/StaticMeshes/SM_HaloHoop.SM_HaloHoop");
	constexpr float kHaloCardScale = 1.25f; // child halo card only; the actor scale (and trigger radius) never changes
	constexpr int32 kHaloBurstPool = 8;
	const FLinearColor kHaloGold(1.f, 0.61f, 0.13f, 1.f);
	const FLinearColor kHaloHot(1.f, 0.91f, 0.64f, 1.f);

	constexpr float kCapsuleHalfHeight = 50.f;
	constexpr int32 kSkidMarkSide = 100; // /Engine/BasicShapes/Plane is 100 x 100 cm
	constexpr int32 kTelemetryKey = 0x5A1E;
	constexpr int32 kTelemetryKey2 = 0x5A1F;

	/** Wasm -> page analytics bridge (intro.js defines window.__srTrackRunEnd). Non-Wasm builds are a no-op. */
	void TrackRunComplete(int32 OutcomeCode, float Seconds, float RunScore, int32 Rings, int32 RingsGoal, int32 TrickRings, float BestCombo)
	{
#if PLATFORM_WASM
		MAIN_THREAD_EM_ASM({
			if (typeof window !== 'undefined' && typeof window.__srTrackRunEnd === 'function')
			{
				window.__srTrackRunEnd($0, $1, $2, $3, $4, $5, $6);
			}
		}, OutcomeCode, Seconds, RunScore, Rings, RingsGoal, TrickRings, BestCombo);
#else
		(void)OutcomeCode; (void)Seconds; (void)RunScore; (void)Rings; (void)RingsGoal; (void)TrickRings; (void)BestCombo;
#endif
	}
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
	if (bInAir || IsRunOver())
	{
		return;
	}
	EnterAir(Tuning.HopSpeed, true, true);
}

float ASignatureBikePawn::GetGroundSlopeVerticalSpeed() const
{
	const float Nz = FMath::Max(LastGroundNormal.Z, 0.25f);
	return -(LastGroundNormal.X * State.Velocity.X + LastGroundNormal.Y * State.Velocity.Y) / Nz;
}

void ASignatureBikePawn::EnterAir(float UpSpeed, bool bScored, bool bCarrySlopeMomentum)
{
	const FVector Loc = GetActorLocation();
	bInAir = true;
	AirStartZ = Loc.Z;
	HopAirTime = 0.f;
	bHopScored = bScored;
	float LaunchZ = UpSpeed;
	float SlopeVz = 0.f;
	if (bCarrySlopeMomentum)
	{
		SlopeVz = FMath::Clamp(GetGroundSlopeVerticalSpeed(), 0.f, RampLaunchMaxUpSpeed);
		LaunchZ += SlopeVz * FMath::Clamp(RampJumpMomentumScale, 0.f, 1.f);
	}
	bAirFromRamp = bScored && bCarrySlopeMomentum && SlopeVz >= FMath::Max(1.f, RampAirMinSlopeSpeed);
	VerticalVel = LaunchZ;
	HopOffset = 0.f;
	LastAirApex = 0.f;
	State.bAirborne = true;
}

void ASignatureBikePawn::LandOnSurface(const FVector& Normal, float ImpactSpeed)
{
	if (!bInAir)
	{
		return;
	}
	const bool bWasScored = bHopScored;
	const bool bWasRamp = bAirFromRamp;
	const float AirTime = HopAirTime;
	bInAir = false;
	VerticalVel = 0.f;
	HopAirTime = 0.f;
	bHopScored = false;
	bAirFromRamp = false;
	HopOffset = 0.f;
	LastAirImpactSpeed = ImpactSpeed;
	LastGroundNormal = (Normal.Z > 0.5f) ? Normal.GetSafeNormal() : FVector::UpVector;
	State.bAirborne = false;
	bSkidMarkHasPrev = false;
	bCarveMarkHasPrev = false;

	const float SpeedRef = FMath::Max(Tuning.HopSpeed, 1.f);
	ShakeTrauma = FMath::Min(1.f, ShakeTrauma + HopLandShake * FMath::Clamp(ImpactSpeed / SpeedRef, 0.35f, 1.35f));
	SpawnRearDustBurst(HopLandDustCount, HopLandDustScale, bWasRamp ? PerfectDustColor : DustColor, 0.16f);
	// tyre landing: a soft low thump, heavier for a fast/high landing
	const float LandT = FMath::Clamp(ImpactSpeed / SpeedRef, 0.45f, 1.15f);
	PlayOneShot(TireThumpSound, TireThumpVolume * 0.78f * LandT, FMath::Lerp(1.06f, 0.90f, FMath::Clamp((LandT - 0.45f) / 0.70f, 0.f, 1.f)));
	PlayOneShot(SkidChirpSound, SkidChirpVolume * 0.6f, 0.82f);
	if (bWasScored)
	{
		const float BasePts = HopScore + AirTime * HopAirTimeBonus + (bWasRamp ? RampAirBonus : 0.f);
		const float Bank = AwardPoints(BasePts, bWasRamp ? 2 : 1);
		HopsLanded++;
		if (bShowDriftPopups)
		{
			const FLinearColor Col = bWasRamp ? FLinearColor(1.f, 0.86f, 0.35f, 1.f) : FLinearColor(0.92f, 0.94f, 0.96f, 1.f);
			PushHudPopup(FString::Printf(TEXT("%s  +%d"), bWasRamp ? TEXT("RAMP AIR") : TEXT("HOP"), FMath::RoundToInt(Bank)), Col, bWasRamp ? 1.02f : 0.82f);
		}
	}
}

void ASignatureBikePawn::PushHudPopup(const FString& Text, const FLinearColor& Color, float Scale, float Duration)
{
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (ASignatureHUD* HUD = Cast<ASignatureHUD>(PC->GetHUD()))
		{
			HUD->PushPopup(Text, Color, Scale, Duration);
		}
	}
}

void ASignatureBikePawn::SetupGameplayActors()
{
	CanPickups.Reset();
	CanRespawnTimers.Reset();
	CanRuntime.Reset();
	ConeProps.Reset();
	ConeRespawnTimers.Reset();
	ConeRuntime.Reset();
	Potholes.Reset();
	PotholeCooldowns.Reset();
	Halos.Reset();
	HaloKinds.Reset();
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
				A->SetActorEnableCollision(false); // cans are lightweight strike targets, not blockers
				FSignatureLoosePropRuntime R;
				InitLoosePropRuntime(A, R, false);
				CanPickups.Add(A);
				CanRespawnTimers.Add(0.f);
				CanRuntime.Add(R);
			}
			else if (A->ActorHasTag(FName(TEXT("TrafficCone"))))
			{
				A->SetActorEnableCollision(false); // cones are custom loose props, not static blockers
				FSignatureLoosePropRuntime R;
				InitLoosePropRuntime(A, R, true);
				ConeProps.Add(A);
				ConeRespawnTimers.Add(0.f);
				ConeRuntime.Add(R);
			}
			else if (A->ActorHasTag(FName(TEXT("Pothole"))))
			{
				A->SetActorEnableCollision(false); // flat hazard overlays
				Potholes.Add(A);
				PotholeCooldowns.Add(0.f);
			}
			else if (A->ActorHasTag(FName(TEXT("Halo"))))
			{
				A->SetActorEnableCollision(false); // rings are visual-only triggers
				Halos.Add(A);
				uint8 Kind = static_cast<uint8>(ESignatureLoopKind::Street);
				if (A->ActorHasTag(FName(TEXT("HaloAir"))))
				{
					Kind = static_cast<uint8>(ESignatureLoopKind::Air);
				}
				else if (A->ActorHasTag(FName(TEXT("HaloRamp"))))
				{
					Kind = static_cast<uint8>(ESignatureLoopKind::Ramp);
				}
				HaloKinds.Add(Kind);
			}
		}
	}
	HalosTotal = Halos.Num();
	TrickRingsTotal = 0;
	for (uint8 Kind : HaloKinds)
	{
		if (Kind != static_cast<uint8>(ESignatureLoopKind::Street))
		{
			++TrickRingsTotal;
		}
	}
	UE_LOG(LogTemp, Display, TEXT("[SignatureBikePawn] gameplay actors: cans=%d cones=%d potholes=%d halos=%d trick=%d goal=%d"),
		CanPickups.Num(), ConeProps.Num(), Potholes.Num(), Halos.Num(), TrickRingsTotal, GetRingsGoal());
}

void ASignatureBikePawn::SetupRingVisuals()
{
	RingVisuals.Reset();
	HaloBursts.Reset();
	HaloCardMat = LoadObject<UMaterialInterface>(nullptr, kHaloCardMatPath);
	HaloCoreMat = LoadObject<UMaterialInterface>(nullptr, kHaloCoreMatPath);
	HaloBurstMat = LoadObject<UMaterialInterface>(nullptr, kHaloBurstMatPath);
	HaloHoopMesh = LoadObject<UStaticMesh>(nullptr, kHaloHoopMeshPath);
	UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, kPlaneMeshPath);

	const int32 NumRings = Halos.Num();
	RingVisuals.SetNum(NumRings);
	int32 CoreCount = 0;
	for (int32 i = 0; i < NumRings; ++i)
	{
		AActor* A = Halos[i];
		UStaticMeshComponent* Card = A ? A->FindComponentByClass<UStaticMeshComponent>() : nullptr;
		if (!A || !Card)
		{
			continue;
		}
		FSignatureRingVisual& V = RingVisuals[i];
		V.Seed = FMath::Fmod(i * 2.399963f + 0.37f, 6.2831853f);
		V.Phase = FMath::Frac(i * 0.137f);

		// Halo card: a larger child plane (1.25x the actor quad) so glow and the primed three-arc
		// motif sit outside the torus tube. The actor's root plane is switched off for rendering
		// but stays as the transform anchor and trigger-scale carrier (never rescale it).
		if (HaloCardMat && Plane)
		{
			V.HaloMID = UMaterialInstanceDynamic::Create(HaloCardMat, A);
			UStaticMeshComponent* HaloCard = V.HaloMID
				? NewObject<UStaticMeshComponent>(A, *FString::Printf(TEXT("HaloCard_%03d"), i))
				: nullptr;
			if (HaloCard)
			{
				V.HaloMID->SetVectorParameterValue(TEXT("Color"), kHaloGold);
				V.HaloMID->SetVectorParameterValue(TEXT("HotColor"), kHaloHot);
				V.HaloMID->SetScalarParameterValue(TEXT("Intensity"), 1.f);
				V.HaloMID->SetScalarParameterValue(TEXT("Wake"), 0.f);
				V.HaloMID->SetScalarParameterValue(TEXT("Primed"), 0.f);
				V.HaloMID->SetScalarParameterValue(TEXT("Gap"), 1.f);
				V.HaloMID->SetScalarParameterValue(TEXT("Phase"), V.Phase);
				V.HaloMID->SetScalarParameterValue(TEXT("Pulse"), 0.5f);
				V.HaloMID->SetScalarParameterValue(TEXT("Commit"), 0.f);
				HaloCard->SetMobility(EComponentMobility::Movable);
				HaloCard->SetStaticMesh(Plane);
				HaloCard->SetMaterial(0, V.HaloMID);
				HaloCard->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				HaloCard->SetGenerateOverlapEvents(false);
				HaloCard->SetCastShadow(false);
				HaloCard->bAffectDynamicIndirectLighting = false;
				HaloCard->bAffectDistanceFieldLighting = false;
				HaloCard->bReceivesDecals = false;
				HaloCard->SetCanEverAffectNavigation(false);
				HaloCard->SetComponentTickEnabled(false);
				HaloCard->SetTranslucentSortPriority(2);
				HaloCard->SetupAttachment(Card);
				HaloCard->SetRelativeLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
				HaloCard->SetRelativeScale3D(FVector(kHaloCardScale, kHaloCardScale, 1.f));
				HaloCard->RegisterComponent();
				V.HaloCardComp = HaloCard;
				Card->SetRenderInMainPass(false);
				Card->SetRenderInDepthPass(false);
				Card->SetCastShadow(false);
			}
		}

		// Thin 3D hoop: real depth/round tube, attached to the ring actor's plane component. The
		// actor's Z scale is 1 while X/Y are ~3.6, so scale the torus Z by X/Z to keep the tube
		// circular in world space. Never touch the actor scale: UpdateHalos derives the trigger
		// radius from it.
		if (HaloHoopMesh && HaloCoreMat)
		{
			V.CoreMID = UMaterialInstanceDynamic::Create(HaloCoreMat, A);
			if (V.CoreMID)
			{
				V.CoreMID->SetVectorParameterValue(TEXT("Color"), kHaloGold);
				V.CoreMID->SetVectorParameterValue(TEXT("HotColor"), kHaloHot);
				V.CoreMID->SetScalarParameterValue(TEXT("Intensity"), 1.12f);
				V.CoreMID->SetScalarParameterValue(TEXT("Wake"), 0.f);
				V.CoreMID->SetScalarParameterValue(TEXT("Primed"), 0.f);
				V.CoreMID->SetScalarParameterValue(TEXT("Phase"), V.Phase);
				V.CoreMID->SetScalarParameterValue(TEXT("Pulse"), 0.5f);
				V.CoreMID->SetScalarParameterValue(TEXT("Commit"), 0.f);
			}
			UStaticMeshComponent* Core = NewObject<UStaticMeshComponent>(A, *FString::Printf(TEXT("HaloHoop_%03d"), i));
			if (Core)
			{
				Core->SetMobility(EComponentMobility::Movable);
				Core->SetStaticMesh(HaloHoopMesh);
				if (V.CoreMID)
				{
					Core->SetMaterial(0, V.CoreMID);
				}
				Core->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				Core->SetGenerateOverlapEvents(false);
				Core->SetCastShadow(false);
				Core->bAffectDynamicIndirectLighting = false;
				Core->bAffectDistanceFieldLighting = false;
				Core->bReceivesDecals = false;
				Core->SetCanEverAffectNavigation(false);
				Core->SetComponentTickEnabled(false);
				Core->SetupAttachment(Card);
				Core->RegisterComponent();

				const FVector AS = A->GetActorScale3D();
				const float Sxy = FMath::Max(FMath::Abs(AS.X), FMath::Abs(AS.Y));
				V.CoreBaseScale = FVector(
					Sxy / FMath::Max(FMath::Abs(AS.X), KINDA_SMALL_NUMBER),
					Sxy / FMath::Max(FMath::Abs(AS.Y), KINDA_SMALL_NUMBER),
					Sxy / FMath::Max(FMath::Abs(AS.Z), KINDA_SMALL_NUMBER));
				Core->SetRelativeLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
				Core->SetRelativeScale3D(V.CoreBaseScale);
				V.CoreComp = Core;
				++CoreCount;
			}
		}
		V.bInitialized = (V.HaloMID != nullptr || V.CoreComp != nullptr);
	}

	// Pooled ring-break wavefronts: additive camera-friendly quads placed in the world at hit time.
	if (Plane && HaloBurstMat)
	{
		HaloBursts.Reserve(kHaloBurstPool);
		for (int32 i = 0; i < kHaloBurstPool; ++i)
		{
			FSignatureHaloBurst B;
			B.Comp = NewObject<UStaticMeshComponent>(this, *FString::Printf(TEXT("HaloBurst_%02d"), i));
			if (!B.Comp)
			{
				continue;
			}
			B.Comp->SetMobility(EComponentMobility::Movable);
			B.Comp->SetStaticMesh(Plane);
			B.Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			B.Comp->SetGenerateOverlapEvents(false);
			B.Comp->SetCastShadow(false);
			B.Comp->bAffectDynamicIndirectLighting = false;
			B.Comp->bAffectDistanceFieldLighting = false;
			B.Comp->bReceivesDecals = false;
			B.Comp->SetCanEverAffectNavigation(false);
			B.Comp->SetComponentTickEnabled(false);
			B.MID = UMaterialInstanceDynamic::Create(HaloBurstMat, this);
			if (B.MID)
			{
				B.MID->SetVectorParameterValue(TEXT("Color"), kHaloGold);
				B.MID->SetVectorParameterValue(TEXT("HotColor"), kHaloHot);
				B.MID->SetScalarParameterValue(TEXT("Progress"), 0.f);
				B.MID->SetScalarParameterValue(TEXT("Strength"), 1.f);
				B.Comp->SetMaterial(0, B.MID);
			}
			B.Comp->SetupAttachment(RootComponent);
			B.Comp->SetAbsolute(true, true, true);
			B.Comp->RegisterComponent();
			B.Comp->SetWorldTransform(FTransform::Identity);
			B.Comp->SetVisibility(false);
			B.Comp->SetTranslucentSortPriority(30);
			HaloBursts.Add(B);
		}
	}
	UE_LOG(LogTemp, Display, TEXT("[SignatureBikePawn] RingFX: rings=%d visual=%d hoops=%d bursts=%d coreMat=%d burstMat=%d hoopMesh=%d"),
		NumRings, RingVisuals.Num(), CoreCount, HaloBursts.Num(), HaloCoreMat ? 1 : 0, HaloBurstMat ? 1 : 0, HaloHoopMesh ? 1 : 0);
}

void ASignatureBikePawn::UpdateRingVisuals(float Dt)
{
	if (RingVisuals.Num() == 0)
	{
		return;
	}
	RingVisualTime += Dt;
	const FVector BikeLoc = GetActorLocation();
	const FVector Fwd = GetActorForwardVector();
	const float Speed = FMath::Max(FMath::Abs(State.Speed), 450.f);
	const int32 Goal = FMath::Max(1, LoopStreakGoal);
	const bool bChainAlive = LoopStreak > 0 && LoopStreakTimeLeft > 0.f;
	const bool bNextCompletes = bChainAlive && ((LoopStreak % Goal) == Goal - 1) && !IsRunOver();
	const float WakeDistance = FMath::Max(800.f, HaloWakeDistance);
	const float PrimedDistance = FMath::Max(WakeDistance, HaloPrimedDistance);
	const float CommitSeconds = FMath::Max(0.05f, HaloCommitSeconds);

	auto WriteVisual = [this](FSignatureRingVisual& V, float Wake, bool bPrimed, float Gap, float Pulse, float Commit)
	{
		const float HaloIntensity = (bPrimed ? 1.12f : 0.92f) + 0.42f * Wake + 0.50f * Commit + 0.06f * (Pulse - 0.5f) * Wake;
		const float CoreIntensity = 1.12f + 0.22f * Wake + 0.28f * (bPrimed ? 1.f : 0.f) * (0.55f + 0.45f * Pulse) + 0.50f * Commit;
		if (V.HaloMID)
		{
			V.HaloMID->SetScalarParameterValue(TEXT("Wake"), Wake);
			V.HaloMID->SetScalarParameterValue(TEXT("Primed"), bPrimed ? 1.f : 0.f);
			V.HaloMID->SetScalarParameterValue(TEXT("Gap"), Gap);
			V.HaloMID->SetScalarParameterValue(TEXT("Phase"), V.Phase);
			V.HaloMID->SetScalarParameterValue(TEXT("Pulse"), Pulse);
			V.HaloMID->SetScalarParameterValue(TEXT("Commit"), Commit);
			V.HaloMID->SetScalarParameterValue(TEXT("Intensity"), HaloIntensity);
		}
		if (V.CoreMID)
		{
			V.CoreMID->SetScalarParameterValue(TEXT("Wake"), Wake);
			V.CoreMID->SetScalarParameterValue(TEXT("Primed"), bPrimed ? 1.f : 0.f);
			V.CoreMID->SetScalarParameterValue(TEXT("Phase"), V.Phase);
			V.CoreMID->SetScalarParameterValue(TEXT("Pulse"), Pulse);
			V.CoreMID->SetScalarParameterValue(TEXT("Commit"), Commit);
			V.CoreMID->SetScalarParameterValue(TEXT("Intensity"), CoreIntensity);
		}
		if (V.CoreComp)
		{
			const float Breath = FMath::Sin(RingVisualTime * 2.2f + V.Seed);
			const float S = FMath::Clamp(1.f + 0.010f * Breath + 0.018f * Wake + (bPrimed ? 0.018f * (1.f - Gap) : 0.f) - 0.032f * Commit, 0.92f, 1.07f);
			V.CoreComp->SetRelativeScale3D(V.CoreBaseScale * S);
		}
	};

	const int32 Count = FMath::Min(RingVisuals.Num(), Halos.Num());
	for (int32 i = 0; i < Count; ++i)
	{
		FSignatureRingVisual& V = RingVisuals[i];
		AActor* A = Halos[i];
		if (!V.bInitialized)
		{
			continue;
		}

		float Wake = 0.f;
		float Commit = 0.f;
		float Gap = 1.f;
		float Pulse = 0.5f;
		float PhaseRate = 0.f;
		bool bPrimed = false;
		bool bAnimate = false;

		if (A && !A->IsHidden())
		{
			const FVector Center = A->GetActorLocation();
			const FVector To = Center - BikeLoc;
			const float Along = FVector::DotProduct(To, Fwd);
			const float Lateral = FVector::Dist2D(Center, BikeLoc + Fwd * Along);
			const FVector AS = A->GetActorScale3D();
			const float Radius = 50.f * FMath::Max(FMath::Abs(AS.X), FMath::Abs(AS.Y));
			const bool bAhead = Along > -80.f && !IsRunOver();
			const bool bCorridor = Lateral < Radius * 1.6f;

			if (bAhead && bCorridor && Along < WakeDistance)
			{
				const float T = 1.f - FMath::Clamp(Along / WakeDistance, 0.f, 1.f);
				Wake = FMath::SmoothStep(0.12f, 1.f, T);
				if (Along < Radius * 6.f)
				{
					const float Eta = Along / Speed;
					Commit = (1.f - FMath::Clamp(Eta / CommitSeconds, 0.f, 1.f)) * Wake;
				}
			}
			bPrimed = bNextCompletes && Along > -100.f && Along < PrimedDistance;

			// Three-arc seam: stays open on the primed ring and closes as the rider bears down on it.
			const float CloseT = FMath::Clamp((Wake - 0.15f) / 0.85f, 0.f, 1.f);
			const float GapOpen = (1.f - FMath::SmoothStep(0.f, 1.f, CloseT)) * (1.f - 0.9f * Commit);
			Gap = bPrimed ? FMath::Clamp(GapOpen, 0.f, 1.f) : 1.f;

			const float Rate = 2.2f + (bPrimed ? 2.2f + 6.5f * Wake + 7.f * Commit : 0.f);
			Pulse = 0.5f + 0.5f * FMath::Sin(RingVisualTime * Rate + V.Seed);
			PhaseRate = 0.18f + 0.42f * Wake + 0.70f * Commit + (bPrimed ? 0.12f + 0.25f * Wake : 0.f);
			bAnimate = Wake > 0.003f || bPrimed;
		}

		if (bAnimate)
		{
			V.Phase = FMath::Frac(V.Phase + Dt * PhaseRate);
			WriteVisual(V, Wake, bPrimed, Gap, Pulse, Commit);
			V.bWasActive = true;
		}
		else if (V.bWasActive)
		{
			// One reset pass after a ring goes dormant (or is collected / the chain drops).
			const float IdlePulse = 0.5f + 0.5f * FMath::Sin(RingVisualTime * 2.2f + V.Seed);
			WriteVisual(V, 0.f, false, 1.f, IdlePulse, 0.f);
			V.bWasActive = false;
		}
	}
}

void ASignatureBikePawn::SpawnHaloBurst(const FVector& Center, const FQuat& Rotation, float BaseScale, float Strength, bool bBig)
{
	if (HaloBursts.Num() == 0)
	{
		return;
	}
	int32 Pick = INDEX_NONE;
	float Oldest = -1.f;
	for (int32 i = 0; i < HaloBursts.Num(); ++i)
	{
		FSignatureHaloBurst& Candidate = HaloBursts[i];
		if (!Candidate.bActive)
		{
			Pick = i;
			break;
		}
		const float AgeFrac = Candidate.Age / FMath::Max(Candidate.Life, 0.01f);
		if (AgeFrac > Oldest)
		{
			Oldest = AgeFrac;
			Pick = i;
		}
	}
	if (Pick == INDEX_NONE)
	{
		return;
	}
	FSignatureHaloBurst& B = HaloBursts[Pick];
	if (!B.Comp)
	{
		return;
	}
	const FVector Normal = Rotation.RotateVector(FVector::UpVector);
	B.Origin = Center;
	B.Rotation = Rotation;
	B.Age = 0.f;
	B.Life = bBig ? 0.52f : 0.36f;
	B.StartScale = BaseScale * (bBig ? 0.46f : 0.40f);
	B.EndScale = BaseScale * (bBig ? 0.98f : 0.82f);
	B.Velocity = State.Velocity * 0.25f + Normal * (bBig ? 260.f : 100.f);
	B.bActive = true;
	if (B.MID)
	{
		B.MID->SetVectorParameterValue(TEXT("Color"), kHaloGold);
		B.MID->SetVectorParameterValue(TEXT("HotColor"), kHaloHot);
		B.MID->SetScalarParameterValue(TEXT("Progress"), 0.f);
		B.MID->SetScalarParameterValue(TEXT("Strength"), FMath::Max(0.2f, Strength));
	}
	B.Comp->SetWorldTransform(FTransform(B.Rotation, B.Origin, FVector(B.StartScale, B.StartScale, 1.f)));
	B.Comp->SetVisibility(true);
}

void ASignatureBikePawn::UpdateHaloBursts(float Dt)
{
	for (FSignatureHaloBurst& B : HaloBursts)
	{
		if (!B.bActive || !B.Comp)
		{
			continue;
		}
		B.Age += Dt;
		const float T = FMath::Clamp(B.Age / FMath::Max(B.Life, 0.01f), 0.f, 1.f);
		if (T >= 1.f)
		{
			B.bActive = false;
			B.Comp->SetVisibility(false);
			continue;
		}
		const float Ease = 1.f - FMath::Pow(1.f - T, 2.2f);
		const float Scale = FMath::Lerp(B.StartScale, B.EndScale, Ease);
		const FVector Loc = B.Origin + B.Velocity * B.Age;
		B.Comp->SetWorldTransform(FTransform(B.Rotation, Loc, FVector(Scale, Scale, 1.f)));
		if (B.MID)
		{
			B.MID->SetScalarParameterValue(TEXT("Progress"), T);
		}
	}
}

void ASignatureBikePawn::ShowPopup(const FString& Text, const FLinearColor& Color, float Scale)
{
	PushHudPopup(Text, Color, Scale);
}

void ASignatureBikePawn::TriggerGameOver(ESignatureGameOverReason Reason)
{
	if (IsRunOver())
	{
		return;
	}
	bGameOver = true;
	GameOverReason = Reason;
	PendingDriftPoints = 0.f;
	VehicleStunTime = 0.f;
	PushHudPopup(TEXT("GAME OVER"), FLinearColor(1.f, 0.28f, 0.22f, 1.f), 1.15f);
	if (Reason == ESignatureGameOverReason::Busted)
	{
		UE_LOG(LogTemp, Display, TEXT("[SignatureBikePawn] GAME OVER busted=%d%% copGrillHits=%d rings=%d/%d score=%.0f time=%.1f"),
			FMath::RoundToInt(BustedMeter * 100.f), CopGrillHits, HalosCollected, GetRingsGoal(), Score, RunTime);
	}
	else if (Reason == ESignatureGameOverReason::Wrecked)
	{
		UE_LOG(LogTemp, Display, TEXT("[SignatureBikePawn] GAME OVER health=0 rings=%d/%d score=%.0f time=%.1f"), HalosCollected, GetRingsGoal(), Score, RunTime);
	}
	else if (Reason == ESignatureGameOverReason::HeadOn)
	{
		UE_LOG(LogTemp, Display, TEXT("[SignatureBikePawn] GAME OVER head-on rings=%d/%d score=%.0f time=%.1f"), HalosCollected, GetRingsGoal(), Score, RunTime);
	}
	if (PreviewScreen.IsEmpty())
	{
		const int32 OutcomeCode = Reason == ESignatureGameOverReason::Busted ? 1
			: (Reason == ESignatureGameOverReason::Wrecked ? 2 : 3);
		TrackRunComplete(OutcomeCode, RunTime, Score, HalosCollected, GetRingsGoal(), GetTrickRingsCollected(), BestComboMult);
	}
}

void ASignatureBikePawn::TriggerWin()
{
	if (IsRunOver())
	{
		return;
	}
	bWon = true;
	PendingDriftPoints = 0.f;
	VehicleStunTime = 0.f;
	bCopChaseActive = false;
	bCopSpotted = false;
	bCopEvading = false;
	CopEvadeProgress = 0.f;
	// Let the bike roll out under the overlay; coast instead of slamming on the brakes.
	PushHudPopup(TEXT("CONTRACT COMPLETE"), FLinearColor(1.f, 0.86f, 0.35f, 1.f), 1.15f, 2.f);
	// Completion sting built from the existing chime: a rising four-note dispatch "sign-off".
	const float BaseVol = HaloChimeVolume * 1.2f;
	QueueChime(0.00f, 1.00f, BaseVol);
	QueueChime(0.09f, 1.26f, BaseVol * 0.92f);
	QueueChime(0.18f, 1.50f, BaseVol * 0.92f);
	QueueChime(0.30f, 2.00f, BaseVol);
	QueueChime(0.46f, 2.52f, BaseVol * 0.85f);
	PlayOneShot(ExitWhooshSound, ExitWhooshVolume * 1.15f, 1.04f);
	DuckMusic(0.35f, 0.9f);
	UE_LOG(LogTemp, Display, TEXT("[SignatureBikePawn] RUN COMPLETE rings=%d/%d total=%d trick=%d score=%.0f time=%.1f"),
		HalosCollected, GetRingsGoal(), HalosTotal, GetTrickRingsCollected(), Score, RunTime);
	if (PreviewScreen.IsEmpty())
	{
		TrackRunComplete(0, RunTime, Score, HalosCollected, GetRingsGoal(), GetTrickRingsCollected(), BestComboMult);
	}
}

bool ASignatureBikePawn::IsHeadOnCollision(const FVector& HitDir, float CarSpeed, const FVector& CarPos2D,
	float HalfWidth, float HalfLength) const
{
	if (IsRunOver() || Health <= 0.f)
	{
		return false;
	}
	FVector V(HitDir.X, HitDir.Y, 0.f);
	if (!V.Normalize())
	{
		return false;
	}
	const FVector R(-V.Y, V.X, 0.f);
	// The bike must actually be riding INTO the vehicle's nose (opposite the vehicle's forward axis).
	// A rear-end (bike moving with the car) has a negative opposing speed and never qualifies.
	const float Opposing = -FVector::DotProduct(State.Velocity, V);
	if (Opposing < FMath::Max(0.f, HeadOnMinBikeSpeed))
	{
		return false;
	}
	const float ClosingSpeed = FMath::Max(0.f, CarSpeed) + Opposing;
	if (ClosingSpeed < FMath::Max(0.f, HeadOnMinClosingSpeed))
	{
		return false;
	}
	const FVector BikeLoc = GetActorLocation();
	const FVector D(BikeLoc.X - CarPos2D.X, BikeLoc.Y - CarPos2D.Y, 0.f);
	const float Along = FVector::DotProduct(D, V);
	const float Lateral = FVector::DotProduct(D, R);
	// Frontal face only: the bike centre sits ahead of the vehicle centre and inside the front-face
	// width. Side/rear scrapes, corner grazes and perpendicular (T-bone) hits fail here.
	if (Along <= 0.f)
	{
		return false;
	}
	if (HalfWidth > 1.f && HalfLength > 1.f)
	{
		if (FMath::Abs(Lateral) > HalfWidth)
		{
			return false;
		}
		if (Along >= HalfLength + 26.f)
		{
			return false; // not actually in frontal contact
		}
	}
	return true;
}

void ASignatureBikePawn::ApplyVehicleImpact(const FVector& HitDir, float CarSpeed, const FVector& CarPos2D,
	float HalfWidth, float HalfLength, float MassScale, bool bPoliceClip, bool bHeadOnFatal)
{
	FVector V(HitDir.X, HitDir.Y, 0.f);
	if (!V.Normalize())
	{
		V = FVector::ForwardVector;
	}
	const FVector R(-V.Y, V.X, 0.f);
	const FVector BikeLoc = GetActorLocation();
	const FVector Bike2D(BikeLoc.X, BikeLoc.Y, 0.f);
	const bool bHasBox = HalfWidth > 1.f && HalfLength > 1.f;
	const float BikeRadius = 26.f;

	// ---- contact normal (points out of the vehicle box toward the bike) + penetration depth
	FVector Normal = -V;
	float Penetration = 0.f;
	if (bHasBox)
	{
		const FVector D = Bike2D - FVector(CarPos2D.X, CarPos2D.Y, 0.f);
		const float Along = FVector::DotProduct(D, V);
		const float Lateral = FVector::DotProduct(D, R);
		const float OverlapLong = HalfLength + BikeRadius - FMath::Abs(Along);
		const float OverlapLat = HalfWidth + BikeRadius - FMath::Abs(Lateral);
		if (OverlapLong <= OverlapLat)
		{
			Normal = V * (Along >= 0.f ? 1.f : -1.f);
			Penetration = FMath::Max(0.f, OverlapLong);
		}
		else
		{
			Normal = R * (Lateral >= 0.f ? 1.f : -1.f);
			Penetration = FMath::Max(0.f, OverlapLat);
		}
	}
	else
	{
		const FVector Away = Bike2D - FVector(CarPos2D.X, CarPos2D.Y, 0.f);
		if (!Away.IsNearlyZero(1.f))
		{
			Normal = Away.GetSafeNormal2D();
		}
		else
		{
			Normal = R;
		}
	}

	// ---- closing speed along the contact normal drives the damage and the knockback
	const FVector CarVel = V * FMath::Max(0.f, CarSpeed);
	const FVector RelVel = State.Velocity - CarVel;
	const float ClosingSpeed = FMath::Max(0.f, -FVector::DotProduct(RelVel, Normal));
	const float ImpactT = FMath::Clamp((ClosingSpeed - FMath::Max(0.f, VehicleDamageMinSpeed))
		/ FMath::Max(1.f, VehicleDamageMaxSpeed - VehicleDamageMinSpeed), 0.f, 1.f);
	const bool bHeadOn = FVector::DotProduct(State.Velocity, V) < -150.f;
	// A chasing cruiser's front-grill ram uses its own damage range (graded by closing speed);
	// ordinary traffic keeps the mass-scaled range. Cop rams cost health as well as BUSTED meter.
	const float RawDamage = bPoliceClip
		? FMath::Lerp(FMath::Max(0.f, CopRamMinDamage), FMath::Max(CopRamMinDamage, CopRamMaxDamage), ImpactT)
		: FMath::Lerp(FMath::Max(0.f, VehicleMinDamage), FMath::Max(VehicleMinDamage, VehicleMaxDamage), ImpactT)
			* FMath::Max(0.25f, MassScale);

	// ---- health: once per hit (invuln grace stops a single overlap draining the bar per frame)
	bool bDamaged = false;
	float AppliedDamage = 0.f;
	if (bHeadOnFatal)
	{
		// Strict head-on collision (IsHeadOnCollision already vouched for the geometry): the run is over
		// instantly, regardless of remaining health or hit invulnerability. The knockback/juice below
		// still plays so the crash reads.
		bDamaged = true;
		AppliedDamage = FMath::Max(0.f, Health);
		Health = 0.f;
		LastDamageTaken = AppliedDamage;
		HealthInvulnLeft = FMath::Max(0.05f, VehicleHitInvulnSeconds);
		PushHudPopup(TEXT("HEAD-ON COLLISION!"), FLinearColor(1.f, 0.26f, 0.18f, 1.f), 1.3f, 1.6f);
		TriggerGameOver(ESignatureGameOverReason::HeadOn);
	}
	else if (HealthInvulnLeft <= 0.f && Health > 0.f && RawDamage > 0.f)
	{
		bDamaged = true;
		AppliedDamage = FMath::Min(Health, RawDamage);
		Health = FMath::Max(0.f, Health - RawDamage);
		LastDamageTaken = RawDamage;
		HealthInvulnLeft = FMath::Max(0.05f, VehicleHitInvulnSeconds);
	}
	if (bDamaged && !bHeadOnFatal)
	{
		if (!bPoliceClip)
		{
			const FLinearColor HitCol = bHeadOn ? FLinearColor(1.f, 0.30f, 0.20f, 1.f) : FLinearColor(1.f, 0.48f, 0.26f, 1.f);
			PushHudPopup(FString::Printf(TEXT("%s  -%d HP"), bHeadOn ? TEXT("HEAD-ON!") : TEXT("HIT!"), FMath::Max(1, FMath::RoundToInt(AppliedDamage))),
				HitCol, bHeadOn ? 1.12f : 0.95f);
		}
		if (Health <= 0.f)
		{
			// A police ram that empties the bar is resolved by OnCopGrillClip as a BUSTED game over.
			if (!bPoliceClip)
			{
				TriggerGameOver(ESignatureGameOverReason::Wrecked);
			}
		}
		else if (Health <= MaxHealth * FMath::Clamp(LowHealthFraction, 0.02f, 1.f) && !bLowHealthWarned)
		{
			bLowHealthWarned = true;
			PushHudPopup(TEXT("LOW HEALTH!"), FLinearColor(1.f, 0.35f, 0.24f, 1.f), 1.02f, 2.2f);
		}
	}

	// ---- knockback: reflect the relative velocity off the vehicle, add a minimum separating shove,
	//      lateral scatter, and an upward pop so the bike visibly bounces off instead of sticking.
	const float Restitution = FMath::Clamp(VehicleKnockbackRestitution, 0.f, 1.f);
	const float Vn = FVector::DotProduct(RelVel, Normal);
	FVector NewRel = RelVel;
	if (Vn < 0.f)
	{
		const FVector Tangential = RelVel - Normal * Vn;
		NewRel = Normal * (-Vn * Restitution) + Tangential * 0.42f;
	}
	else
	{
		NewRel = RelVel * 0.5f + Normal * 160.f;
	}
	const float MinSeparation = 230.f + 420.f * ImpactT + (bHeadOn ? 180.f : 0.f);
	const float NormalSpeed = FVector::DotProduct(NewRel, Normal);
	if (NormalSpeed < MinSeparation)
	{
		NewRel += Normal * (MinSeparation - NormalSpeed);
	}
	const float SideSign = FMath::RandBool() ? 1.f : -1.f;
	NewRel += R * SideSign * (60.f + 130.f * ImpactT);
	FVector NewVel = CarVel + NewRel;
	NewVel.Z = 0.f;
	const float MaxSpd = FMath::Max(300.f, VehicleKnockbackMaxSpeed);
	if (NewVel.SizeSquared2D() > MaxSpd * MaxSpd)
	{
		NewVel = NewVel.GetSafeNormal2D() * MaxSpd;
	}

	// depenetrate: slide the bike just outside the vehicle footprint so it is never swallowed by the mesh
	if (bHasBox && Penetration > 0.f)
	{
		SetActorLocation(BikeLoc + Normal * (Penetration + 8.f), false, nullptr, ETeleportType::TeleportPhysics);
	}

	SignatureBike::CancelManeuvers(State, Tuning);
	BreakStreak();
	PendingDriftPoints = 0.f;
	bSkidMarkHasPrev = false;
	bCarveMarkHasPrev = false;
	bHasPrevRearContact = false;

	// reset any previous flight, apply the knocked-back velocity, then pop up into a scored-nothing air arc
	const float UpPop = FMath::Lerp(FMath::Max(0.f, VehicleKnockbackUpMin), FMath::Max(VehicleKnockbackUpMin, VehicleKnockbackUpMax), ImpactT)
		* (bHeadOn ? 1.15f : 1.f);
	bInAir = false;
	VerticalVel = 0.f;
	HopOffset = 0.f;
	HopAirTime = 0.f;
	bHopScored = false;
	bAirFromRamp = false;
	State.bAirborne = false;
	SignatureBike::SyncAfterCollision(State, State.HeadingYaw, NewVel);
	EnterAir(UpPop, false, false);
	State.bAirborne = true;

	VehicleStunTime = FMath::Max(VehicleStunTime, FMath::Clamp(VehicleStunSeconds, 0.f, 0.8f));

	// impact feedback: shake, FOV punch, sound, dust, music duck
	ShakeTrauma = FMath::Min(1.f, ShakeTrauma + 0.42f + 0.38f * ImpactT);
	FovPop = FMath::Max(FovPop, 1.0f + 2.2f * ImpactT);
	SpeedLineBurst = FMath::Max(SpeedLineBurst, 0.55f + 0.45f * ImpactT);
	PlayOneShot(ImpactThudSound, ImpactVolume * (0.72f + 0.35f * ImpactT), FMath::Lerp(1.04f, 0.78f, ImpactT));
	PlayOneShot(SkidChirpSound, SkidChirpVolume * 0.5f, 0.74f);
	PlayOneShot(ExitWhooshSound, ExitWhooshVolume * (0.55f + 0.35f * ImpactT), 0.86f);
	DuckMusic(0.30f, 0.36f);
	SpawnRearDustBurst(6 + FMath::RoundToInt(6.f * ImpactT), 1.15f + 0.25f * ImpactT, DustColor, 0.28f);

	const TCHAR* ImpactKind = bHeadOnFatal ? TEXT("HEADON")
		: (bPoliceClip ? TEXT("COP") : (bHeadOn ? TEXT("HEADON") : TEXT("HIT")));
	UE_LOG(LogTemp, Display, TEXT("[BikeTraffic] %s damage=%.0f health=%.0f closing=%.0f headon=%d knock=%.0f up=%.0f invuln=%.1f fatal=%d"),
		ImpactKind, RawDamage, Health, ClosingSpeed,
		bHeadOn ? 1 : 0, NewVel.Size2D(), UpPop, HealthInvulnLeft, bHeadOnFatal ? 1 : 0);
}

void ASignatureBikePawn::OnTrafficHit(const FVector& HitDir, float CarSpeed, const FVector& CarPos2D,
	float VehicleHalfWidth, float VehicleHalfLength, float VehicleMassScale)
{
	if (IsRunOver())
	{
		return;
	}
	// Head-on is decisive and checked before the shove cooldown so a stray scrape can never absorb it.
	if (IsHeadOnCollision(HitDir, CarSpeed, CarPos2D, VehicleHalfWidth, VehicleHalfLength))
	{
		TrafficHitCooldown = 0.9f;
		ApplyVehicleImpact(HitDir, CarSpeed, CarPos2D, VehicleHalfWidth, VehicleHalfLength, VehicleMassScale, false, true);
		return;
	}
	if (TrafficHitCooldown > 0.f)
	{
		return;
	}
	TrafficHitCooldown = 0.9f;
	ApplyVehicleImpact(HitDir, CarSpeed, CarPos2D, VehicleHalfWidth, VehicleHalfLength, VehicleMassScale, false);
}

void ASignatureBikePawn::OnTrafficWeave(float CorridorCm)
{
	if (IsRunOver())
	{
		return;
	}
	const float Hold = FMath::Max(0.2f, Tuning.TrafficWeaveDuration);
	const float Kick = FMath::Max(0.f, Tuning.TrafficWeaveBoost);
	if (Kick > 0.f)
	{
		// Same ramped push channel as the halo boost, but the raised cap is held by TrafficWeaveTime
		// (16% vs the halo's 10%), so a weave is the strongest short surge in the run.
		State.HaloBoostPending += Kick;
		State.HaloBoostRate = State.HaloBoostPending / FMath::Max(0.06f, Tuning.HaloBoostDuration);
		State.HaloBoostTime = FMath::Max(State.HaloBoostTime, Hold);
	}
	State.TrafficWeaveTime = FMath::Max(State.TrafficWeaveTime, Hold);

	const float Bank = AwardPoints(FMath::Max(0.f, TrafficWeaveScore), 2);
	++TrafficWeaves;
	FovPop = FMath::Max(FovPop, 2.6f);
	SpeedLineBurst = FMath::Max(SpeedLineBurst, 0.9f);
	ShakeTrauma = FMath::Min(1.f, ShakeTrauma + 0.08f);
	SpawnRearDustBurst(8, 1.3f, PerfectDustColor, 0.22f);
	PlayOneShot(ExitWhooshSound, ExitWhooshVolume * 1.25f, 1.14f);
	const float BaseVol = HaloChimeVolume * 1.05f;
	QueueChime(0.00f, 1.50f, BaseVol);
	QueueChime(0.07f, 2.00f, BaseVol * 0.85f);
	DuckMusic(0.20f, 0.25f);
	if (bShowDriftPopups)
	{
		PushHudPopup(FString::Printf(TEXT("THREAD THE GAP!  +%d"), FMath::RoundToInt(Bank)),
			FLinearColor(1.f, 0.86f, 0.35f, 1.f), 1.08f, 1.8f);
	}
	UE_LOG(LogTemp, Display, TEXT("[SignatureBikePawn] WEAVE corridor=%.0fcm bonus=%.0f speed=%.0f boost=%.1fs weaves=%d"),
		CorridorCm, Bank, State.Speed, Hold, TrafficWeaves);
}

void ASignatureBikePawn::OnCopGrillClip(const FVector& HitDir, float CarSpeed, const FVector& CarPos2D,
	float VehicleHalfWidth, float VehicleHalfLength)
{
	if (IsRunOver())
	{
		return;
	}
	// Riding head-on into the police car's nose is a head-on collision (instant game over), not a
	// chase ram: only a bike travelling toward the cruiser qualifies.
	if (IsHeadOnCollision(HitDir, CarSpeed, CarPos2D, VehicleHalfWidth, VehicleHalfLength))
	{
		TrafficHitCooldown = 0.9f;
		ApplyVehicleImpact(HitDir, CarSpeed, CarPos2D, VehicleHalfWidth, VehicleHalfLength, 1.15f, true, true);
		return;
	}
	CopGrillHits++;
	// Every distinct front-grill ram: shoves the bike (cooldown-guarded), costs health (graded by
	// closing speed, one hit per VehicleHitInvulnSeconds) and fills the draining BUSTED meter.
	const float HealthBefore = Health;
	const bool bShoveReady = TrafficHitCooldown <= 0.f;
	if (bShoveReady)
	{
		TrafficHitCooldown = 0.9f;
		ApplyVehicleImpact(HitDir, CarSpeed, CarPos2D, VehicleHalfWidth, VehicleHalfLength, 1.15f, true);
	}
	else
	{
		ShakeTrauma = FMath::Min(1.f, ShakeTrauma + 0.35f);
	}
	const float AppliedDamage = FMath::Max(0.f, HealthBefore - Health);
	BustedClearTime = 0.f;
	BustedMeter = FMath::Clamp(BustedMeter + FMath::Max(0.f, BustedClipFill), 0.f, 1.f);
	DuckMusic(0.34f, 0.42f);

	if (Health <= 0.f || BustedMeter >= 0.999f)
	{
		TriggerGameOver(ESignatureGameOverReason::Busted);
	}
	else if (AppliedDamage >= 0.5f)
	{
		PushHudPopup(FString::Printf(TEXT("COP RAM!  -%d HP   BUSTED %d%%"),
			FMath::Max(1, FMath::RoundToInt(AppliedDamage)), FMath::RoundToInt(BustedMeter * 100.f)),
			FLinearColor(1.f, 0.36f, 0.22f, 1.f), 1.06f);
	}
	else
	{
		PushHudPopup(FString::Printf(TEXT("COP BUMP  BUSTED %d%%"), FMath::RoundToInt(BustedMeter * 100.f)),
			FLinearColor(1.f, 0.42f, 0.26f, 1.f), 1.0f);
	}
	UE_LOG(LogTemp, Display, TEXT("[SignatureBikePawn] cop front-grill clip hits=%d busted=%d%% health=%.0f damage=%.0f gameover=%d speed=%.0f"),
		CopGrillHits, FMath::RoundToInt(BustedMeter * 100.f), Health, AppliedDamage, bGameOver ? 1 : 0, CarSpeed);
}

void ASignatureBikePawn::UpdateCopBusted(float Dt, bool bInContact)
{
	if (IsRunOver() || Dt <= 0.f)
	{
		return;
	}
	if (bInContact)
	{
		BustedClearTime = 0.f;
		BustedMeter = FMath::Clamp(BustedMeter + FMath::Max(0.f, BustedContactFillPerSecond) * Dt, 0.f, 1.f);
		if (BustedMeter >= 0.999f)
		{
			TriggerGameOver(ESignatureGameOverReason::Busted);
		}
	}
	else
	{
		BustedClearTime += Dt;
		if (BustedClearTime >= FMath::Max(0.f, BustedClearDelay))
		{
			BustedMeter = FMath::Clamp(BustedMeter - FMath::Max(0.f, BustedDrainPerSecond) * Dt, 0.f, 1.f);
		}
	}
}

void ASignatureBikePawn::AddAdrenaline(float Amount)
{
	if (Amount <= 0.f || IsRunOver() || bAdrenalineRush)
	{
		return;
	}
	const float MaxAdr = FMath::Max(1.f, AdrenalineMax);
	Adrenaline = FMath::Clamp(Adrenaline + Amount, 0.f, MaxAdr);
	if (Adrenaline >= MaxAdr)
	{
		bAdrenalineRush = true;
		AdrenalineRushTimeLeft = FMath::Max(0.1f, AdrenalineRushDuration);
		Adrenaline = MaxAdr;
		FovPop = FMath::Max(FovPop, 2.6f);
		SpeedLineBurst = FMath::Max(SpeedLineBurst, 1.35f);
		PlayOneShot(ExitWhooshSound, ExitWhooshVolume * 1.1f, 1.12f);
		DuckMusic(0.22f, 0.30f);
		PushHudPopup(TEXT("ADRENALINE RUSH!"), FLinearColor(1.f, 0.62f, 0.22f, 1.f), 1.18f);
		UE_LOG(LogTemp, Display, TEXT("[SignatureBikePawn] RUSH start factor=%.2f mult=%.2f time=%.1fs"),
			Tuning.AdrenalineRushSpeedFactor, Tuning.AdrenalineRushScoreMult, AdrenalineRushTimeLeft);
	}
}

void ASignatureBikePawn::OnPoliceEscapeReward(int32 PressureLevel)
{
	const int32 Level = FMath::Clamp(PressureLevel, 1, 3);
	const float Base = FMath::Max(0.f, PursuitEscapeBaseScore) * static_cast<float>(Level);
	const float Bank = AwardPoints(Base, 0);
	PushHudPopup(FString::Printf(TEXT("LOST THEM!  +%d"), FMath::RoundToInt(Bank)),
		FLinearColor(0.62f, 0.92f, 0.62f, 1.f), 1.05f);
	AddAdrenaline(20.f);
	UE_LOG(LogTemp, Display, TEXT("[SignatureBikePawn] police escaped pressure=%d bonus=%.0f score=%.0f"), Level, Bank, Score);
}

void ASignatureBikePawn::UpdateAdrenalineRush(float Dt)
{
	if (bAdrenalineRush)
	{
		AdrenalineRushTimeLeft = FMath::Max(0.f, AdrenalineRushTimeLeft - Dt);
		if (AdrenalineRushTimeLeft <= 0.f)
		{
			bAdrenalineRush = false;
			Adrenaline = 0.f;
			PushHudPopup(TEXT("RUSH OVER"), FLinearColor(0.92f, 0.72f, 0.38f, 0.92f), 0.86f);
		}
	}
	else if (Adrenaline > 0.f && !bCopChaseActive)
	{
		Adrenaline = FMath::Max(0.f, Adrenaline - FMath::Max(0.f, AdrenalineDecayPerSecond) * Dt);
	}
	State.AdrenalineRushFactor = bAdrenalineRush ? FMath::Max(1.f, Tuning.AdrenalineRushSpeedFactor) : 1.f;
}

bool ASignatureBikePawn::InitLoosePropRuntime(AActor* Prop, FSignatureLoosePropRuntime& R, bool bCone) const
{
	if (!Prop)
	{
		return false;
	}
	R = FSignatureLoosePropRuntime();
	R.bIsCone = bCone;
	R.HomeLoc = Prop->GetActorLocation();
	R.HomeRot = Prop->GetActorRotation();
	if (bCone)
	{
		// New citykit cone: base-origin mesh, ~0.62 m tall, 0.34 m base.
		R.CenterLocalOffset = FVector(0.f, 0.f, 31.f);
		R.HalfExtents = FVector(17.f, 17.f, 31.f);
		R.WallRadius = 12.f;
	}
	else
	{
		// Arizona can (placed at scale 2.3): origin sits near the body centre.
		R.CenterLocalOffset = FVector::ZeroVector;
		R.HalfExtents = FVector(11.f, 11.f, 21.3f);
		R.WallRadius = 11.f;
	}
	R.Orientation = R.HomeRot.Quaternion();
	R.Center = R.HomeLoc + R.HomeRot.RotateVector(R.CenterLocalOffset);
	R.HomeFloorZ = R.HomeLoc.Z - R.HalfExtents.Z;
	if (UWorld* W = GetWorld())
	{
		FHitResult FloorHit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(BikePropHomeFloor), false, Prop);
		const FVector Start = R.Center + FVector(0.f, 0.f, R.HalfExtents.Z + 45.f);
		const FVector End = R.Center - FVector(0.f, 0.f, R.HalfExtents.Z + 300.f);
		if (W->LineTraceSingleByChannel(FloorHit, Start, End, ECC_WorldStatic, Params))
		{
			R.HomeFloorZ = FloorHit.ImpactPoint.Z;
		}
	}
	return true;
}

void ASignatureBikePawn::WriteLoosePropToActor(AActor* Prop, const FSignatureLoosePropRuntime& R) const
{
	if (!Prop)
	{
		return;
	}
	const FVector ActorLoc = R.Center - R.Orientation.RotateVector(R.CenterLocalOffset);
	Prop->SetActorLocationAndRotation(ActorLoc, R.Orientation, false, nullptr, ETeleportType::TeleportPhysics);
}

float ASignatureBikePawn::GetLoosePropSupport(const FSignatureLoosePropRuntime& R, const FQuat& Q) const
{
	const FVector X = Q.GetAxisX();
	const FVector Y = Q.GetAxisY();
	const FVector Z = Q.GetAxisZ();
	// Half-extent projection onto world up: exact for the upright/lying box approximation and cheap.
	return FMath::Abs(X.Z) * R.HalfExtents.X + FMath::Abs(Y.Z) * R.HalfExtents.Y + FMath::Abs(Z.Z) * R.HalfExtents.Z;
}

void ASignatureBikePawn::StepLooseProp(AActor* Prop, FSignatureLoosePropRuntime& R, float Dt)
{
	if (!Prop || Dt <= 0.f || R.bResting || !R.bLoose)
	{
		return;
	}
	UWorld* W = GetWorld();
	R.Age += Dt;
	R.ChainCooldown = FMath::Max(0.f, R.ChainCooldown - Dt);

	FVector Center = R.Center;
	FQuat Q = R.Orientation;
	FVector V = R.Velocity;
	const float Gravity = FMath::Max(CanGravity, 0.f);
	const float Restitution = R.bIsCone ? 0.28f : FMath::Clamp(CanBounceRestitution, 0.f, 0.8f);
	const int32 NumSub = FMath::Clamp(FMath::CeilToInt(V.Size() * Dt / FMath::Max(9.f, R.WallRadius * 0.75f)), 1, 10);
	const float SubDt = Dt / static_cast<float>(NumSub);
	bool bGrounded = false;

	auto TraceFloor = [W, Prop, &R](const FVector& At, float& OutFloorZ) -> bool
	{
		if (!W)
		{
			OutFloorZ = R.HomeFloorZ;
			return false;
		}
		FHitResult FloorHit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(BikePropFloor), false, Prop);
		const FVector Start(At.X, At.Y, At.Z + R.HalfExtents.Z + 90.f);
		const FVector End(At.X, At.Y, At.Z - R.HalfExtents.Z - 600.f);
		if (W->LineTraceSingleByChannel(FloorHit, Start, End, ECC_WorldStatic, Params))
		{
			OutFloorZ = FloorHit.ImpactPoint.Z;
			return true;
		}
		OutFloorZ = R.HomeFloorZ;
		return false;
	};

	for (int32 Sub = 0; Sub < NumSub; ++Sub)
	{
		V.Z -= Gravity * SubDt;

		// ---- horizontal travel: swept sphere bounces softly off walls/kerbs
		const FVector Delta2D(V.X * SubDt, V.Y * SubDt, 0.f);
		if (!Delta2D.IsNearlyZero(0.01f))
		{
			bool bHitWall = false;
			if (W)
			{
				FHitResult Hit;
				FCollisionQueryParams Params(SCENE_QUERY_STAT(BikePropWall), false, Prop);
				const FCollisionShape Shape = FCollisionShape::MakeSphere(R.WallRadius);
				if (W->SweepSingleByChannel(Hit, Center, Center + Delta2D, FQuat::Identity, ECC_WorldStatic, Shape, Params)
					&& FMath::Abs(Hit.ImpactNormal.Z) < 0.72f)
				{
					const FVector N = Hit.ImpactNormal;
					Center = Hit.Location + N * (R.WallRadius + 0.5f);
					FVector V2D(V.X, V.Y, 0.f);
					const float Vn = FVector::DotProduct(V2D, N);
					if (Vn < 0.f)
					{
						V2D -= N * Vn * 1.32f;
					}
					V2D *= 0.78f;
					V.X = V2D.X;
					V.Y = V2D.Y;
					V.Z *= 0.94f;
					R.SpinRateDeg *= 0.76f;
					bHitWall = true;
				}
			}
			if (!bHitWall)
			{
				Center += Delta2D;
			}
		}

		// ---- gravity + floor contact
		Center.Z += V.Z * SubDt;
		bGrounded = false;
		float FloorZ = R.HomeFloorZ;
		if (TraceFloor(Center, FloorZ))
		{
			const float Support = GetLoosePropSupport(R, Q);
			if (Center.Z - Support <= FloorZ && V.Z <= 0.f)
			{
				Center.Z = FloorZ + Support;
				if (R.Age < 4.f && -V.Z > 110.f)
				{
					// first bounces: lose energy and pop back up a little
					V.Z = -V.Z * Restitution;
					V.X *= 0.82f;
					V.Y *= 0.82f;
					R.SpinRateDeg *= 0.80f;
				}
				else
				{
					V.Z = 0.f;
					bGrounded = true;
					const float HMag = FVector(V.X, V.Y, 0.f).Size2D();
					const float NewMag = FMath::Max(0.f, HMag - FMath::Max(CanGroundFriction, 0.f) * SubDt);
					if (HMag > 1.f)
					{
						const float K = NewMag / HMag;
						V.X *= K;
						V.Y *= K;
					}
					else
					{
						V.X = 0.f;
						V.Y = 0.f;
					}
				}
			}
		}
	}

	// ---- 3D tumble in flight; on the ground tip into a stable rest pose and sleep
	const float HorizontalSpeed = FVector(V.X, V.Y, 0.f).Size2D();
	if (R.SpinRateDeg > 0.5f)
	{
		const FVector Axis = R.SpinAxis.IsNearlyZero() ? FVector::UpVector : R.SpinAxis.GetSafeNormal();
		const FQuat Dq(Axis, FMath::DegreesToRadians(R.SpinRateDeg * Dt));
		Q = (Dq * Q).GetNormalized();
	}
	auto RestQuat = [&R](const FQuat& InQ) -> FQuat
	{
		const FQuat YawQ = FRotator(0.f, InQ.Rotator().Yaw, 0.f).Quaternion();
		if (R.bIsCone)
		{
			// Knocked cones settle lying on their side.
			return (YawQ * FQuat(FVector(1.f, 0.f, 0.f), FMath::DegreesToRadians(90.f))).GetNormalized();
		}
		// Cans settle back upright, preserving whichever way round they landed.
		return YawQ;
	};

	if (bGrounded)
	{
		R.SpinRateDeg = FMath::FInterpTo(R.SpinRateDeg, 0.f, Dt, 3.4f);
		const FQuat TargetQ = RestQuat(Q);
		const float Settle = FMath::Clamp(HorizontalSpeed / 450.f, 0.f, 1.f);
		const float OrientRate = FMath::Lerp(6.5f, 1.9f, Settle);
		Q = FQuat::Slerp(Q, TargetQ, 1.f - FMath::Exp(-OrientRate * Dt)).GetNormalized();
		float FloorZ = R.HomeFloorZ;
		if (TraceFloor(Center, FloorZ))
		{
			Center.Z = FloorZ + GetLoosePropSupport(R, Q);
		}
		if (HorizontalSpeed < 26.f && FMath::Abs(V.Z) < 20.f && R.SpinRateDeg < 36.f)
		{
			R.bResting = true;
			V = FVector::ZeroVector;
			R.SpinRateDeg = 0.f;
			Q = TargetQ;
			if (TraceFloor(Center, FloorZ))
			{
				Center.Z = FloorZ + GetLoosePropSupport(R, Q);
			}
		}
	}
	else
	{
		// Light air drag on spin so a tumble stays readable instead of accelerating forever.
		R.SpinRateDeg *= FMath::Exp(-0.22f * Dt);
		if (V.SizeSquared() < 4.f && R.SpinRateDeg < 8.f)
		{
			R.bResting = true;
			V = FVector::ZeroVector;
			R.SpinRateDeg = 0.f;
		}
	}

	R.Center = Center;
	R.Orientation = Q;
	R.Velocity = V;
	WriteLoosePropToActor(Prop, R);
}

void ASignatureBikePawn::ResolveLoosePropPairs(float Dt)
{
	struct FEntry
	{
		AActor* Actor = nullptr;
		FSignatureLoosePropRuntime* R = nullptr;
		bool bCone = false;
		int32 Index = 0;
	};
	TArray<FEntry> All;
	All.Reserve(CanRuntime.Num() + ConeRuntime.Num());
	for (int32 i = 0; i < CanRuntime.Num(); ++i)
	{
		All.Add({ CanPickups.IsValidIndex(i) ? CanPickups[i].Get() : nullptr, &CanRuntime[i], false, i });
	}
	for (int32 i = 0; i < ConeRuntime.Num(); ++i)
	{
		All.Add({ ConeProps.IsValidIndex(i) ? ConeProps[i].Get() : nullptr, &ConeRuntime[i], true, i });
	}
	bool bAnyLoose = false;
	for (const FEntry& E : All)
	{
		if (E.Actor && E.R->bLoose && !E.R->bResting)
		{
			bAnyLoose = true;
			break;
		}
	}
	if (!bAnyLoose)
	{
		return;
	}

	const float MinClosing = FMath::Max(40.f, PropChainMinSpeed);
	for (int32 i = 0; i < All.Num(); ++i)
	{
		FEntry& A = All[i];
		if (!A.Actor || !A.R->bLoose || A.R->bResting || A.R->ChainCooldown > 0.f)
		{
			continue;
		}
		const FVector AVel2D(A.R->Velocity.X, A.R->Velocity.Y, 0.f);
		if (AVel2D.SizeSquared() < MinClosing * MinClosing)
		{
			continue;
		}
		for (int32 j = 0; j < All.Num(); ++j)
		{
			if (i == j)
			{
				continue;
			}
			FEntry& B = All[j];
			if (!B.Actor || B.R->ChainCooldown > 0.f)
			{
				continue;
			}
			FVector D = B.R->Center - A.R->Center;
			if (FMath::Abs(D.Z) > A.R->HalfExtents.Z + B.R->HalfExtents.Z + 25.f)
			{
				continue;
			}
			D.Z = 0.f;
			const float SumR = A.R->WallRadius + B.R->WallRadius + 3.f;
			const float DistSq = D.SizeSquared();
			if (DistSq > SumR * SumR || DistSq < 0.01f)
			{
				continue;
			}
			const float Dist = FMath::Sqrt(DistSq);
			const FVector N = D / Dist;
			const FVector BVel2D(B.R->Velocity.X, B.R->Velocity.Y, 0.f);
			const float Closing = FVector::DotProduct(AVel2D - BVel2D, N);
			if (Closing < MinClosing)
			{
				continue;
			}

			// Wake the neighbour from its home pose if needed, then pass it a share of the closing speed.
			if (!B.R->bLoose)
			{
				const FVector Loc = B.Actor->GetActorLocation();
				const FRotator Rot = B.Actor->GetActorRotation();
				B.R->Center = Loc + Rot.RotateVector(B.R->CenterLocalOffset);
				B.R->Orientation = Rot.Quaternion();
			}
			const float Transfer = FMath::Clamp(PropChainTransfer, 0.1f, 0.95f);
			const float Impulse = Closing * Transfer;
			B.R->bLoose = true;
			B.R->bResting = false;
			B.R->bScored = false;
			B.R->Age = 0.f;
			B.R->ChainCooldown = 0.10f;
			B.R->Velocity.X += N.X * Impulse;
			B.R->Velocity.Y += N.Y * Impulse;
			B.R->Velocity.Z = FMath::Max(B.R->Velocity.Z, FMath::Lerp(105.f, 330.f, FMath::Clamp(Impulse / 950.f, 0.f, 1.f)));
			const FVector Side = FVector::CrossProduct(FVector::UpVector, N).GetSafeNormal();
			B.R->SpinAxis = (Side + FVector(0.f, 0.f, 0.30f)).GetSafeNormal();
			B.R->SpinRateDeg = FMath::Clamp(Impulse * 1.25f, 280.f, 1050.f);
			B.R->Center += N * ((SumR - Dist) * 0.6f + 0.5f);
			if (B.bCone && ConeRespawnTimers.IsValidIndex(B.Index))
			{
				ConeRespawnTimers[B.Index] = FMath::Max(ConeRespawnTimers[B.Index], ConeRespawnSeconds);
			}
			else if (!B.bCone && CanRespawnTimers.IsValidIndex(B.Index))
			{
				CanRespawnTimers[B.Index] = FMath::Max(CanRespawnTimers[B.Index], CanRespawnSeconds);
			}
			WriteLoosePropToActor(B.Actor, *B.R);

			// Reaction on the incoming prop.
			A.R->Velocity.X -= N.X * Impulse * 0.55f;
			A.R->Velocity.Y -= N.Y * Impulse * 0.55f;
			A.R->SpinRateDeg *= 0.85f;
			A.R->ChainCooldown = 0.10f;
			break;
		}
	}
	(void)Dt;
}

void ASignatureBikePawn::UpdateGameplayPickups(float Dt)
{
	if (IsRunOver())
	{
		return;
	}
	const FVector BikeLoc = GetActorLocation();

	// ---- loose props (Arizona cans + construction cones): only a rear-wheel skid strike scores cans;
	// cones and cans both launch, tumble and scatter, while a non-skid roll-over just nudges them aside.
	{
		const FVector RearContact = GetRearContactPoint();
		const FVector RearPrev = bHasPrevRearContact ? PrevRearContact : RearContact;
		FVector SlideDir = State.Velocity;
		SlideDir.Z = 0.f;
		if (!SlideDir.Normalize())
		{
			SlideDir = FRotator(0.f, State.HeadingYaw, 0.f).Vector();
		}
		const FVector SlideSide(-SlideDir.Y, SlideDir.X, 0.f);
		const FVector RearSeg = RearContact - RearPrev;
		const float RearSegLen = RearSeg.Size2D();

		auto WakeProp = [this](AActor* A, FSignatureLoosePropRuntime& R, const FVector& InVelocity, const FVector& InSpinAxis, float InSpinRate, bool bInScored)
		{
			// Anchor the runtime centre/orientation to wherever the actor currently is (home or lying).
			const FVector Loc = A->GetActorLocation();
			const FRotator Rot = A->GetActorRotation();
			R.Center = Loc + Rot.RotateVector(R.CenterLocalOffset);
			R.Orientation = Rot.Quaternion();
			R.bLoose = true;
			R.bResting = false;
			R.bScored = bInScored;
			R.Age = 0.f;
			R.ChainCooldown = 0.f;
			R.Velocity = InVelocity;
			R.SpinAxis = InSpinAxis;
			R.SpinRateDeg = InSpinRate;
		};

		auto UpdatePropGroup = [&](TArray<TObjectPtr<AActor>>& Props, TArray<float>& Timers, TArray<FSignatureLoosePropRuntime>& Runtimes, bool bCone)
		{
			for (int32 i = 0; i < Props.Num(); ++i)
			{
				AActor* A = Props[i];
				if (!A || !Runtimes.IsValidIndex(i))
				{
					continue;
				}
				FSignatureLoosePropRuntime& R = Runtimes[i];
				if (!Timers.IsValidIndex(i))
				{
					Timers.Add(0.f);
				}
				const bool bCooling = Timers[i] > 0.f;
				if (bCooling)
				{
					Timers[i] = FMath::Max(0.f, Timers[i] - Dt);
				}

				if (R.bLoose)
				{
					StepLooseProp(A, R, Dt);
					if (bCooling && Timers[i] <= 0.f)
					{
						// Back on its home mark for another run at it.
						FSignatureLoosePropRuntime Fresh;
						InitLoosePropRuntime(A, Fresh, bCone);
						R = Fresh;
						A->SetActorEnableCollision(false);
						A->SetActorLocationAndRotation(R.HomeLoc, R.HomeRot, false, nullptr, ETeleportType::TeleportPhysics);
					}
					continue;
				}
				if (bCooling || bInAir)
				{
					continue;
				}

				const FVector PropCenter = R.Center;
				if (FMath::Abs(PropCenter.Z - BikeLoc.Z) > 175.f)
				{
					continue;
				}

				if (State.bSkidding)
				{
					// ---- scoring strike: the REAR tyre sweeps across the prop while sliding.
					// Test against this frame's rear-contact segment so raw frame rate does not change the hit.
					const float AlongEnd = FVector::DotProduct(FVector(PropCenter.X - RearContact.X, PropCenter.Y - RearContact.Y, 0.f), SlideDir);
					if (AlongEnd > 8.f)
					{
						continue;
					}
					float T = 1.f;
					if (RearSegLen > 0.5f)
					{
						T = FMath::Clamp(FVector::DotProduct(FVector(PropCenter.X - RearPrev.X, PropCenter.Y - RearPrev.Y, 0.f), RearSeg) / (RearSegLen * RearSegLen), 0.f, 1.f);
					}
					const FVector Closest(RearPrev.X + RearSeg.X * T, RearPrev.Y + RearSeg.Y * T, PropCenter.Z);
					FVector DR = PropCenter - Closest;
					DR.Z = 0.f;
					const float HitR = FMath::Max(bCone ? ConeRearHitRadius : CanRearHitRadius, 30.f);
					const float Dist = DR.Size2D();
					if (Dist > HitR)
					{
						continue;
					}
					const float Centrality = FMath::Clamp(1.f - Dist / HitR, 0.f, 1.f);
					const float SlipT = FMath::Clamp(FMath::Abs(State.SlipAngleDeg) / 30.f, 0.25f, 1.f);
					const float SpeedT = FMath::Clamp(FMath::Abs(State.Speed) / FMath::Max(Tuning.MaxSpeed, 1.f), 0.3f, 1.f);
					// centre pass + deep slide + speed = direct hit; outer-edge clip or shallow slide = light tap
					const float Power = FMath::Clamp(Centrality * (0.60f + 0.40f * SlipT) * (0.70f + 0.30f * SpeedT), 0.06f, 1.f);

					// Dead-centre hits fly along the slide; edge clips deflect off the side of the tyre.
					const float SignedLat = FVector::DotProduct(DR, SlideSide);
					const float LatFrac = FMath::Clamp(FMath::Abs(SignedLat) / HitR, 0.f, 1.f);
					const float Deflect = bCone ? 1.15f : 0.9f;
					FVector Launch2D = SlideDir + SlideSide * (FMath::Sign(SignedLat) * LatFrac * Deflect);
					if (!Launch2D.Normalize())
					{
						Launch2D = SlideDir;
					}
					const float MinH = bCone ? ConeMinLaunchSpeed : CanMinLaunchSpeed;
					const float MaxH = bCone ? ConeMaxLaunchSpeed : CanMaxLaunchSpeed;
					const float MinUp = bCone ? ConeMinLaunchUp : CanMinLaunchUp;
					const float MaxUp = bCone ? ConeMaxLaunchUp : CanMaxLaunchUp;
					const float H = FMath::Lerp(MinH, MaxH, Power)
						+ FMath::Clamp(FMath::Abs(State.Speed) * 0.12f, 0.f, 210.f) * Power;
					const float Up = FMath::Lerp(MinUp, MaxUp, Power);
					const FVector SideAxis = FVector::CrossProduct(FVector::UpVector, Launch2D).GetSafeNormal();
					const FVector SpinAxis = (SideAxis + FVector(0.f, 0.f, 0.32f)).GetSafeNormal();
					const float SpinRate = bCone ? FMath::Lerp(ConeMinSpinDeg, ConeMaxSpinDeg, Power) : FMath::Lerp(420.f, 1150.f, Power);

					WakeProp(A, R, FVector(Launch2D.X * H, Launch2D.Y * H, Up), SpinAxis, SpinRate, !bCone);
					Timers[i] = bCone ? ConeRespawnSeconds : CanRespawnSeconds;

					int32 Points = 0;
					if (!bCone)
					{
						const float BasePts = CanScore * FMath::Lerp(CanMinScoreFraction, CanMaxScoreMult, Power);
						Points = FMath::Max(1, FMath::RoundToInt(AwardPoints(BasePts, 1)));
						ArizonaCansCollected++;
					}
					const bool bDirect = Power >= CanDirectPowerThreshold;
					const bool bTap = Power <= CanTapPowerThreshold;
					const TCHAR* Kind = bCone ? TEXT("CONE") : (bDirect ? TEXT("DIRECT") : (bTap ? TEXT("TAP") : TEXT("HIT")));
					if (!bCone && bShowDriftPopups)
					{
						const FLinearColor Col = bDirect ? FLinearColor(1.f, 0.86f, 0.35f, 1.f)
							: (bTap ? FLinearColor(0.70f, 0.82f, 0.92f, 1.f) : FLinearColor(0.62f, 0.92f, 0.62f, 1.f));
						PushHudPopup(FString::Printf(TEXT("CAN %s  +%d"), Kind, Points), Col, 0.95f);
					}
					ShakeTrauma = FMath::Min(1.f, ShakeTrauma + FMath::Lerp(0.025f, 0.13f, Power));
					PlayOneShot(SkidChirpSound, FMath::Lerp(0.16f, 0.44f, Power), FMath::Lerp(1.42f, 1.08f, Power));
					PlayOneShot(ExitWhooshSound, FMath::Lerp(0.10f, 0.36f, Power), FMath::Lerp(1.65f, 1.22f, Power));
					const int32 Puffs = bCone ? (bDirect ? 6 : 4) : (bDirect ? 5 : (bTap ? 2 : 3));
					for (int32 p = 0; p < Puffs; ++p)
					{
						SpawnDustPuff(PropCenter + FVector(FMath::FRandRange(-10.f, 10.f), FMath::FRandRange(-10.f, 10.f), 0.f),
							FVector(Launch2D.X, Launch2D.Y, 0.f) * FMath::Lerp(45.f, 170.f, Power), FMath::Lerp(0.6f, 1.15f, Power), DustColor);
					}
					UE_LOG(LogTemp, Display, TEXT("[Bike%s] %s power=%.2f points=%d launch=%.0f up=%.0f latDist=%.0f slip=%.0f speed=%.0f"),
						bCone ? TEXT("Cone") : TEXT("Can"), Kind, Power, Points, H, Up, Dist, State.SlipAngleDeg, State.Speed);
					continue;
				}

				// ---- no skid: rolling into a prop only nudges it aside, with no score or popup
				FVector DB = PropCenter - BikeLoc;
				DB.Z = 0.f;
				const float NudgeR = FMath::Max(PickupRadius, 30.f);
				if (DB.SizeSquared2D() <= NudgeR * NudgeR)
				{
					FVector Dir = DB.GetSafeNormal2D();
					if (Dir.IsNearlyZero())
					{
						Dir = SlideDir;
					}
					const float H = bCone
						? ConeNudgeSpeed + FMath::Clamp(State.Velocity.Size2D() * 0.10f, 0.f, 170.f)
						: CanMinLaunchSpeed * 0.65f + FMath::Clamp(State.Velocity.Size2D() * 0.08f, 0.f, 160.f);
					const float Up = bCone ? 110.f : CanMinLaunchUp * 0.7f;
					const FVector SideAxis = FVector::CrossProduct(FVector::UpVector, Dir).GetSafeNormal();
					WakeProp(A, R, FVector(Dir.X * H, Dir.Y * H, Up), (SideAxis + FVector(0.f, 0.f, 0.3f)).GetSafeNormal(), bCone ? 380.f : 320.f, false);
					Timers[i] = bCone ? ConeRespawnSeconds : CanRespawnSeconds;
					UE_LOG(LogTemp, Display, TEXT("[Bike%s] nudge (no skid) launch=%.0f"), bCone ? TEXT("Cone") : TEXT("Can"), H);
				}
			}
		};

		UpdatePropGroup(CanPickups, CanRespawnTimers, CanRuntime, false);
		UpdatePropGroup(ConeProps, ConeRespawnTimers, ConeRuntime, true);
		ResolveLoosePropPairs(Dt);
		PrevRearContact = RearContact;
		bHasPrevRearContact = true;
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
			// a pothole jolt breaks a live drift and drops the combo / loop streak without paying out a slingshot
			SignatureBike::CancelManeuvers(State, Tuning);
			PendingDriftPoints = 0.f;
			BreakStreak();
			bSkidMarkHasPrev = false;
			bCarveMarkHasPrev = false;
			const FVector NewVel = State.Velocity * FMath::Clamp(PotholeSpeedLoss, 0.1f, 1.f);
			SignatureBike::SyncAfterCollision(State, State.HeadingYaw, NewVel);
			ShakeTrauma = FMath::Min(1.f, ShakeTrauma + PotholeShake);
			PlayOneShot(SkidChirpSound, SkidChirpVolume * 0.8f, 0.75f);
			// small jolt: brief unplanned air so the bike skips/rattles over it (no hop score)
			EnterAir(FMath::Max(140.f, Tuning.HopSpeed * 0.42f), false, false);
			if (bShowDriftPopups)
			{
				PushHudPopup(TEXT("POTHOLE!"), FLinearColor(1.f, 0.55f, 0.4f, 1.f), 0.8f);
			}
		}
	}
}

float ASignatureBikePawn::GetComboMultiplier() const
{
	float Mult = 1.f + FMath::Max(0, ComboSteps) * FMath::Max(0.f, ComboStep);
	if (bPriorityActive)
	{
		Mult = FMath::Max(Mult, PriorityComboFloor);
	}
	return FMath::Clamp(Mult, 1.f, FMath::Max(1.f, ComboMaxMult));
}

float ASignatureBikePawn::GetScoreMultiplier() const
{
	const float PriorityMult = bPriorityActive ? FMath::Max(1.f, PriorityScoreMult) : 1.f;
	const float RushMult = bAdrenalineRush ? FMath::Max(1.f, Tuning.AdrenalineRushScoreMult) : 1.f;
	return GetComboMultiplier() * PriorityMult * RushMult;
}

float ASignatureBikePawn::AwardPoints(float BasePoints, int32 ComboStepsToAdd)
{
	if (BasePoints <= 0.f)
	{
		return 0.f;
	}
	const float Bank = FMath::RoundToFloat(BasePoints * GetScoreMultiplier());
	if (FMath::RoundToInt(Bank) <= 0)
	{
		return 0.f;
	}
	Score += Bank;
	ComboTimeLeft = FMath::Max(ComboTimeLeft, FMath::Max(0.1f, ComboWindow));
	const float StepSize = FMath::Max(0.05f, ComboStep);
	const int32 MaxSteps = FMath::Max(0, FMath::RoundToInt((FMath::Max(1.f, ComboMaxMult) - 1.f) / StepSize));
	ComboSteps = FMath::Clamp(ComboSteps + FMath::Max(0, ComboStepsToAdd), 0, MaxSteps);
	BestComboMult = FMath::Max(BestComboMult, GetComboMultiplier());
	return Bank;
}

void ASignatureBikePawn::QueueChime(float Delay, float Pitch, float Volume)
{
	FSignaturePendingChime C;
	C.Delay = Delay;
	C.Pitch = Pitch;
	C.Volume = Volume;
	PendingChimes.Add(C);
}

void ASignatureBikePawn::BreakStreak()
{
	ComboSteps = 0;
	ComboTimeLeft = 0.f;
	LoopStreak = 0;
	LoopStreakTimeLeft = 0.f;
	bPriorityActive = false;
	PriorityTimeLeft = 0.f;
	PriorityDustAccum = 0.f;
	WheelieRushTimeLeft = 0.f;
	State.bPriorityActive = false;
	State.WheelieFactor = 1.f;
}

void ASignatureBikePawn::EnterPriority()
{
	const bool bWasActive = bPriorityActive;
	const float MaxTime = FMath::Max(PriorityDuration, PriorityMaxDuration);
	bPriorityActive = true;
	State.bPriorityActive = true;
	if (bWasActive)
	{
		PriorityTimeLeft = FMath::Min(PriorityTimeLeft + FMath::Max(0.f, PriorityMilestoneExtend), MaxTime);
	}
	else
	{
		PriorityTimeLeft = FMath::Clamp(PriorityDuration, 0.5f, MaxTime);
	}
	const float StepSize = FMath::Max(0.05f, ComboStep);
	const int32 FloorSteps = FMath::Max(0, FMath::CeilToInt((FMath::Max(1.f, PriorityComboFloor) - 1.f) / StepSize - 0.001f));
	ComboSteps = FMath::Max(ComboSteps, FloorSteps);
	ComboTimeLeft = FMath::Max(ComboTimeLeft, FMath::Max(0.1f, ComboWindow));
	BestComboMult = FMath::Max(BestComboMult, GetComboMultiplier());

	// Milestone juice: FOV pop, speed-line burst, shake, golden dust, A-flat major arpeggio, music duck.
	FovPop = FMath::Max(FovPop, bWasActive ? 2.4f : 3.8f);
	SpeedLineBurst = FMath::Max(SpeedLineBurst, bWasActive ? 0.9f : 1.45f);
	ShakeTrauma = FMath::Min(1.f, ShakeTrauma + (bWasActive ? 0.10f : 0.20f));
	SpawnRearDustBurst(bWasActive ? 10 : 18, bWasActive ? 1.35f : 1.7f, PerfectDustColor, 0.34f);
	PlayOneShot(ExitWhooshSound, ExitWhooshVolume * 1.18f, 1.06f);
	const float BaseVol = HaloChimeVolume * 1.15f;
	QueueChime(0.00f, 1.00f, BaseVol);
	QueueChime(0.08f, 1.26f, BaseVol * 0.92f);
	QueueChime(0.16f, 1.50f, BaseVol * 0.92f);
	QueueChime(0.26f, 2.00f, BaseVol);
	DuckMusic(0.30f, 0.42f);
	// The feed line is pushed by UpdateHalos so the third ring reads as one event:
	// "<style> RING +bank" then "LINK COMPLETE +bonus · OVERDRIVE!".
}

void ASignatureBikePawn::UpdateScoring(float Dt)
{
	// Scheduled one-shots (Priority arpeggio).
	for (int32 i = PendingChimes.Num() - 1; i >= 0; --i)
	{
		PendingChimes[i].Delay -= Dt;
		if (PendingChimes[i].Delay <= 0.f)
		{
			PlayOneShot(HaloChimeSound, PendingChimes[i].Volume, PendingChimes[i].Pitch);
			PendingChimes.RemoveAt(i);
		}
	}
	// Loop streak window.
	if (LoopStreak > 0)
	{
		LoopStreakTimeLeft = FMath::Max(0.f, LoopStreakTimeLeft - Dt);
		if (LoopStreakTimeLeft <= 0.f)
		{
			LoopStreak = 0;
		}
	}
	// Priority countdown.
	if (bPriorityActive)
	{
		PriorityTimeLeft = FMath::Max(0.f, PriorityTimeLeft - Dt);
		if (PriorityTimeLeft <= 0.f)
		{
			bPriorityActive = false;
			PriorityDustAccum = 0.f;
			ComboTimeLeft = FMath::Max(ComboTimeLeft, FMath::Max(0.1f, ComboWindow));
			if (bShowDriftPopups)
			{
				PushHudPopup(TEXT("OVERDRIVE COMPLETE"), FLinearColor(0.86f, 0.80f, 0.55f, 0.95f), 0.9f);
			}
		}
	}
	if (bPriorityActive)
	{
		// Hold the combo floor and freeze the combo timer while the mode runs.
		const float StepSize = FMath::Max(0.05f, ComboStep);
		const int32 FloorSteps = FMath::Max(0, FMath::CeilToInt((FMath::Max(1.f, PriorityComboFloor) - 1.f) / StepSize - 0.001f));
		ComboSteps = FMath::Max(ComboSteps, FloorSteps);
		ComboTimeLeft = FMath::Max(ComboTimeLeft, FMath::Max(0.1f, ComboWindow));
		// Golden tyre-dust trail while moving on the ground.
		if (!State.bAirborne && FMath::Abs(State.Speed) > 300.f)
		{
			PriorityDustAccum += Dt;
			if (PriorityDustAccum >= 0.055f)
			{
				PriorityDustAccum = 0.f;
				FVector Normal;
				const FVector Rear = GetRearContactPoint(&Normal);
				SpawnDustPuff(Rear + FVector(FMath::FRandRange(-8.f, 8.f), FMath::FRandRange(-8.f, 8.f), 0.f),
					State.Velocity * 0.06f + FVector(0.f, 0.f, 26.f), 0.62f, PerfectDustColor);
			}
		}
	}
	else if (ComboTimeLeft > 0.f)
	{
		ComboTimeLeft = FMath::Max(0.f, ComboTimeLeft - Dt);
		if (ComboTimeLeft <= 0.f)
		{
			ComboSteps = 0;
		}
	}
	// Wheelie Rush (3-loop streak): +30% ceiling + long wheelie pose for a few seconds.
	if (WheelieRushTimeLeft > 0.f)
	{
		WheelieRushTimeLeft = FMath::Max(0.f, WheelieRushTimeLeft - Dt);
	}
	State.WheelieFactor = WheelieRushTimeLeft > 0.f ? FMath::Max(1.f, WheelieRushSpeedFactor) : 1.f;

	State.bPriorityActive = bPriorityActive;
	if (ComboSteps > 0 || bPriorityActive)
	{
		BestComboMult = FMath::Max(BestComboMult, GetComboMultiplier());
	}
}

void ASignatureBikePawn::UpdateHalos(float Dt)
{
	if (IsRunOver())
	{
		return;
	}
	const FVector Cur = GetActorLocation();
	if (!bHaloPrevValid)
	{
		HaloPrevLoc = Cur;
		bHaloPrevValid = true;
		return;
	}
	const FVector Prev = HaloPrevLoc;
	HaloPrevLoc = Cur;
	if (Halos.Num() == 0 || FVector::DistSquared2D(Prev, Cur) > FMath::Square(450.f))
	{
		return; // nothing to check / teleport (R reset, scripted move)
	}

	for (int32 i = 0; i < Halos.Num(); ++i)
	{
		AActor* A = Halos[i];
		if (!A || A->IsHidden())
		{
			continue; // loops are finite per run: a collected ring stays gone until a new run
		}
		const ESignatureLoopKind Kind = static_cast<ESignatureLoopKind>(HaloKinds.IsValidIndex(i) ? HaloKinds[i] : 0);

		// ring plane: actor rotation applied to the Plane mesh normal (+Z local), flattened to XY;
		// the crossing height must also pass within the ring radius of its centre (ramp / air rings).
		const FQuat RingQuat = A->GetActorQuat();
		const FVector Normal = RingQuat.RotateVector(FVector::UpVector);
		const FVector Center = A->GetActorLocation();
		const FVector Scale = A->GetActorScale3D();
		const float HalfSize = 50.f * FMath::Max(FMath::Abs(Scale.X), FMath::Abs(Scale.Y));
		const float TriggerRadius = HalfSize * FMath::Clamp(HaloTriggerRadiusFraction, 0.2f, 1.f);
		if (!SignatureBike::TryCrossHalo(Prev, Cur, Center, Normal, TriggerRadius, TriggerRadius))
		{
			continue;
		}
		if (Kind == ESignatureLoopKind::Air && !bInAir)
		{
			continue; // kicker air loops only collect while airborne
		}

		const bool bDrifting = State.bSkidding && !State.bAirborne && FMath::Abs(State.SlipAngleDeg) >= HaloMinSlipDeg;
		const bool bPerfect = bDrifting && State.bPerfectDrift;
		float Base = Kind == ESignatureLoopKind::Air ? LoopAirScore
			: (Kind == ESignatureLoopKind::Ramp ? LoopRampScore : LoopStreetScore);
		if (bDrifting)
		{
			Base *= 1.f + FMath::Max(0.f, LoopDriftBonus) + (bPerfect ? FMath::Max(0.f, LoopPerfectBonus) : 0.f);
		}
		const int32 ComboStepsGain = Kind == ESignatureLoopKind::Street ? 1 : 2;
		const float Bank = AwardPoints(Base, ComboStepsGain);
		A->SetActorHiddenInGame(true);
		HalosCollected++;
		if (Kind == ESignatureLoopKind::Ramp)
		{
			RampLoopsCollected++;
		}
		else if (Kind == ESignatureLoopKind::Air)
		{
			AirLoopsCollected++;
		}

		// Loop streak + 3-loop Priority Delivery / Wheelie Rush milestone.
		LoopStreak = (LoopStreakTimeLeft > 0.f) ? LoopStreak + 1 : 1;
		LoopStreakTimeLeft = FMath::Max(0.5f, LoopStreakWindow);
		const int32 Goal = FMath::Max(1, LoopStreakGoal);
		const bool bWheelieMilestone = (LoopStreak % Goal == 0);
		float LinkBank = 0.f;
		if (bWheelieMilestone)
		{
			EnterPriority();
			LinkBank = FMath::Max(0.f, LinkCompleteBonus);
			Score += FMath::RoundToFloat(LinkBank);
			++LinkChainsCompleted;
		}
		else if (bPriorityActive)
		{
			PriorityTimeLeft = FMath::Min(PriorityTimeLeft + FMath::Max(0.f, PriorityLoopExtend),
				FMath::Max(PriorityDuration, PriorityMaxDuration));
		}

		// Speed boost: deck / air loops push harder, and Overdrive scales every loop boost up.
		const float KindBoost = Kind == ESignatureLoopKind::Air ? LoopAirBoostScale
			: (Kind == ESignatureLoopKind::Ramp ? LoopRampBoostScale : 1.f);
		const float BoostScale = FMath::Max(0.1f, KindBoost) * (bPriorityActive ? FMath::Max(1.f, PriorityBoostScale) : 1.f);
		State.HaloBoostPending = Tuning.HaloBoostSpeed * BoostScale;
		State.HaloBoostRate = State.HaloBoostPending / FMath::Max(Tuning.HaloBoostDuration, 0.02f);
		const float KindCapTime = Kind == ESignatureLoopKind::Air ? 1.4f : (Kind == ESignatureLoopKind::Ramp ? 1.2f : 1.f);
		State.HaloBoostTime = Tuning.HaloBoostOverspeedTime * KindCapTime * (bPriorityActive ? 1.25f : 1.f);

		// 3-loop streak: Overdrive. One timer owns the +30% speed ceiling, the wheelie pose and
		// the x2 score window, and every further link extends all of them together.
		if (bPriorityActive)
		{
			WheelieRushTimeLeft = FMath::Max(WheelieRushTimeLeft, PriorityTimeLeft);
			State.WheelieFactor = FMath::Max(1.f, WheelieRushSpeedFactor);
		}
		if (bWheelieMilestone)
		{
			State.HaloBoostPending += FMath::Max(0.f, WheelieRushKick);
			State.HaloBoostRate = State.HaloBoostPending / FMath::Max(Tuning.HaloBoostDuration, 0.02f);
			State.HaloBoostTime = FMath::Max(State.HaloBoostTime, PriorityTimeLeft);
		}

		// Cosmetic gate breakup: a pooled wavefront + triple flash; the big version resolves a link.
		{
			const float BaseScale = FMath::Max(0.1f, FMath::Max(FMath::Abs(Scale.X), FMath::Abs(Scale.Y)));
			const float BurstStrength = 0.55f + (bPerfect ? 0.08f : 0.f) + (Kind != ESignatureLoopKind::Street ? 0.05f : 0.f)
				+ (bWheelieMilestone ? 0.25f : 0.f) + (bPriorityActive ? 0.04f : 0.f);
			SpawnHaloBurst(Center, RingQuat, BaseScale, BurstStrength, bWheelieMilestone);
		}

		// Feedback scales with streak: louder/chirped chime, bigger FOV pop, more dust, speed lines.
		const float StreakT = FMath::Clamp(static_cast<float>(LoopStreak - 1) / static_cast<float>(Goal), 0.f, 2.5f);
		ShakeTrauma = FMath::Min(1.f, ShakeTrauma + 0.10f + 0.02f * StreakT);
		FovPop = FMath::Max(FovPop, (bPerfect ? 2.4f : 1.9f) + 0.35f * StreakT + (Kind != ESignatureLoopKind::Street ? 0.5f : 0.f));
		SpeedLineBurst = FMath::Max(SpeedLineBurst, (bPerfect ? 1.5f : 1.3f) + 0.15f * LoopStreak);
		const float BasePitch = Kind == ESignatureLoopKind::Air ? 1.12f : (Kind == ESignatureLoopKind::Ramp ? 1.06f : 1.0f);
		const float Pitch = BasePitch + 0.03f * FMath::Min(LoopStreak - 1, 6) + (bPerfect ? 0.045f : 0.f);
		PlayOneShot(HaloChimeSound, HaloChimeVolume * (1.f + 0.05f * FMath::Min(LoopStreak - 1, 4)) * (bPerfect ? 1.08f : 1.0f), Pitch);
		PlayOneShot(ExitWhooshSound, ExitWhooshVolume * 0.95f * BoostScale, 1.20f + 0.03f * StreakT);
		DuckMusic(0.22f + 0.04f * StreakT, 0.28f);
		const FLinearColor DustCol = (bPerfect || bPriorityActive || Kind != ESignatureLoopKind::Street) ? PerfectDustColor : ExitDustColor;
		SpawnRearDustBurst(HaloDustCount + (Kind != ESignatureLoopKind::Street ? 4 : 0) + (bPriorityActive ? 4 : 0),
			1.25f + 0.15f * StreakT, DustCol, 0.22f);
		if (bShowDriftPopups)
		{
			FString Label;
			if (Kind == ESignatureLoopKind::Air)
			{
				Label = bPerfect ? TEXT("PERFECT AIR RING") : (bDrifting ? TEXT("DRIFT AIR RING") : TEXT("AIR RING"));
			}
			else if (Kind == ESignatureLoopKind::Ramp)
			{
				Label = bPerfect ? TEXT("PERFECT RAMP RING") : (bDrifting ? TEXT("DRIFT RAMP RING") : TEXT("RAMP RING"));
			}
			else
			{
				Label = bPerfect ? TEXT("PERFECT RING") : (bDrifting ? TEXT("DRIFT RING") : TEXT("RING"));
			}
			FString Msg = FString::Printf(TEXT("%s  +%d"), *Label, FMath::RoundToInt(Bank));
			if (bPerfect)
			{
				Msg += TEXT("  x2.0");
			}
			else if (bDrifting)
			{
				Msg += TEXT("  x1.5");
			}
			PushHudPopup(Msg, FLinearColor(1.f, 0.86f, 0.35f, 1.f), (bPerfect || Kind == ESignatureLoopKind::Air) ? 1.10f : 1.f);

			if (bWheelieMilestone)
			{
				const FString Done = LinkBank > 0.5f
					? FString::Printf(TEXT("LINK COMPLETE  +%d  ·  OVERDRIVE!"), FMath::RoundToInt(LinkBank))
					: FString(TEXT("OVERDRIVE!"));
				PushHudPopup(Done, FLinearColor(1.f, 0.93f, 0.60f, 1.f), 1.12f, 2.1f);
			}
			else if (Goal > 1 && (LoopStreak % Goal) == (Goal - 1))
			{
				PushHudPopup(bPriorityActive ? TEXT("1 MORE  ·  EXTEND OVERDRIVE") : TEXT("1 MORE RING  ·  OVERDRIVE"),
					FLinearColor(1.f, 0.88f, 0.45f, 1.f), 0.86f, 1.6f);
			}
		}
		const int32 RemainingToGoal = GetRingsRemaining();
		if (bShowDriftPopups && RemainingToGoal == 1)
		{
			PushHudPopup(TEXT("FINAL RING"), FLinearColor(1.f, 0.90f, 0.48f, 1.f), 0.95f, 1.8f);
		}
		else if (bShowDriftPopups && (RemainingToGoal == 10 || RemainingToGoal == 5 || RemainingToGoal == 3))
		{
			PushHudPopup(FString::Printf(TEXT("%d RINGS TO GO"), RemainingToGoal), FLinearColor(1.f, 0.84f, 0.36f, 1.f), 0.92f, 1.6f);
		}
		if (HalosCollected >= GetRingsGoal())
		{
			TriggerWin();
			break;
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
			LastGroundNormal = (Hit.ImpactNormal.Z > 0.5f) ? Hit.ImpactNormal : FVector::UpVector;
		}
	}
	HopOffset = 0.f;
	AirStartZ = GetActorLocation().Z;
}

void ASignatureBikePawn::ResetRunState()
{
	Score = 0.f;
	PendingDriftPoints = 0.f;
	ArizonaCansCollected = 0;
	HopsLanded = 0;
	HalosCollected = 0;
	LinkChainsCompleted = 0;
	RampLoopsCollected = 0;
	AirLoopsCollected = 0;
	BestComboMult = 1.f;
	TrafficWeaves = 0;
	RunTime = 0.f;
	bWon = false;
	Health = FMath::Max(1.f, MaxHealth);
	LastDamageTaken = 0.f;
	HealthInvulnLeft = 0.f;
	VehicleStunTime = 0.f;
	bLowHealthWarned = false;
	GameOverReason = ESignatureGameOverReason::None;
	BustedMeter = 0.f;
	BustedClearTime = 0.f;
	Adrenaline = 0.f;
	bAdrenalineRush = false;
	AdrenalineRushTimeLeft = 0.f;
	State.AdrenalineRushFactor = 1.f;
	PendingChimes.Reset();
	for (FSignatureHaloBurst& B : HaloBursts)
	{
		B.bActive = false;
		if (B.Comp)
		{
			B.Comp->SetVisibility(false);
		}
	}
	BreakStreak();
	// Loops are finite per run: a fresh run restores every ring.
	for (int32 i = 0; i < Halos.Num(); ++i)
	{
		if (Halos.IsValidIndex(i) && Halos[i])
		{
			Halos[i]->SetActorHiddenInGame(false);
		}
	}
}

void ASignatureBikePawn::ResetRide()
{
	ResetRideInternal(false);
}

void ASignatureBikePawn::RestartRun()
{
	ResetRideInternal(true);
	// Consume a held R so the pause menu's restart does not immediately re-trigger the pawn's own R handling.
	bPrevResetKey = true;
}

void ASignatureBikePawn::UnstickRide()
{
	ResetRide();
	bPrevResetKey = true;
}

void ASignatureBikePawn::ApplyPreviewState()
{
	// Visual QA hook only: stage a convincing mid-run snapshot / end screen without playing a full route.
	const bool bWinShot = PreviewScreen.Equals(TEXT("win"), ESearchCase::IgnoreCase);
	const int32 Goal = GetRingsGoal();
	if (Goal <= 0)
	{
		return;
	}
	const bool bHasMode = bWinShot || PreviewScreen.Equals(TEXT("busted"), ESearchCase::IgnoreCase)
		|| PreviewScreen.Equals(TEXT("wrecked"), ESearchCase::IgnoreCase)
		|| PreviewScreen.Equals(TEXT("headon"), ESearchCase::IgnoreCase)
		|| PreviewScreen.Equals(TEXT("pause"), ESearchCase::IgnoreCase);
	const int32 Want = bWinShot ? Goal : FMath::Clamp(PreviewRings > 0 ? PreviewRings : (bHasMode ? 63 : 0), 0, Goal);
	for (int32 i = 0; i < Want && i < Halos.Num(); ++i)
	{
		if (Halos[i])
		{
			Halos[i]->SetActorHiddenInGame(true);
			if (HaloKinds.IsValidIndex(i) && HaloKinds[i] == static_cast<uint8>(ESignatureLoopKind::Ramp))
			{
				++RampLoopsCollected;
			}
			else if (HaloKinds.IsValidIndex(i) && HaloKinds[i] == static_cast<uint8>(ESignatureLoopKind::Air))
			{
				++AirLoopsCollected;
			}
		}
	}
	HalosCollected = Want;
	Score = bWinShot ? 18460.f : 12450.f;
	BestComboMult = 4.5f;
	ComboSteps = 7;
	ComboTimeLeft = 4.f;
	Health = bWinShot ? 82.f : 46.f;
	RunTime = bWinShot ? 402.f : 143.f;
	if (bWinShot)
	{
		RampLoopsCollected = 7;
		AirLoopsCollected = 5;
		TriggerWin();
	}
	else if (PreviewScreen.Equals(TEXT("busted"), ESearchCase::IgnoreCase))
	{
		BustedMeter = 1.f;
		CopGrillHits = 3;
		TriggerGameOver(ESignatureGameOverReason::Busted);
	}
	else if (PreviewScreen.Equals(TEXT("wrecked"), ESearchCase::IgnoreCase))
	{
		Health = 0.f;
		TriggerGameOver(ESignatureGameOverReason::Wrecked);
	}
	else if (PreviewScreen.Equals(TEXT("headon"), ESearchCase::IgnoreCase))
	{
		TriggerGameOver(ESignatureGameOverReason::HeadOn);
	}
	else if (PreviewScreen.Equals(TEXT("pause"), ESearchCase::IgnoreCase))
	{
		if (ASignaturePlayerController* PC = Cast<ASignaturePlayerController>(GetController()))
		{
			PC->OpenPauseMenu();
		}
	}
	else if (PreviewScreen.Equals(TEXT("outer"), ESearchCase::IgnoreCase))
	{
		// Traffic QA camera/ride position: east straight of the outer ring, centre of the road,
		// heading north so CCW traffic is in the right lane and CW traffic approaches on the left.
		SetActorLocation(FVector(17970.f, -6000.f, 160.f), false, nullptr, ETeleportType::TeleportPhysics);
		State.HeadingYaw = 90.f;
		State.Velocity = FVector(0.f, 950.f, 0.f);
		State.Speed = 950.f;
		SetActorRotation(FRotator(0.f, 90.f, 0.f));
		CamYawWorld = 90.f;
		bCamStateInit = false;
		LookBackBlend = 0.f;
		bHaloPrevValid = false;
		SnapToFloor();
	}
}

void ASignatureBikePawn::ResetRideInternal(bool bForceFresh)
{
	// R during a run = unstick/reset position and keep the run's score + collected loops (no farming);
	// R after a win / Game Over (or RestartRun from the pause menu) = start a fresh run.
	const bool bFreshRun = bForceFresh || IsRunOver();
	if (bFreshRun)
	{
		ResetRunState();
	}
	BreakStreak();
	PendingChimes.Reset();
	CopGrillHits = 0;
	BustedMeter = 0.f;
	BustedClearTime = 0.f;
	Adrenaline = 0.f;
	bAdrenalineRush = false;
	AdrenalineRushTimeLeft = 0.f;
	State.AdrenalineRushFactor = 1.f;
	bGameOver = false;
	bWon = false;
	GameOverReason = ESignatureGameOverReason::None;
	VehicleStunTime = 0.f;
	HealthInvulnLeft = 0.f;
	bCopChaseActive = false;
	CopChaseDistance = 0.f;
	bCopSpotted = false;
	CopSpotDistance = 0.f;
	CopEvadeProgress = 0.f;
	bCopEvading = false;
	// R / restart cancels any chase-start siren cue still fading from the previous attempt.
	if (SirenAudio)
	{
		SirenAudio->Stop();
	}
	bPrevCopChaseActive = false;
	bSirenCueActive = false;
	SirenCueAge = 0.f;
	CurSirenVol = 0.f;
	++RideSerial;
	SignatureBike::ResetState(State, SpawnYaw);
	SetActorLocation(SpawnLocation, false, nullptr, ETeleportType::TeleportPhysics);
	SetActorRotation(FRotator(0.f, SpawnYaw, 0.f));
	if (VisualRoot)
	{
		VisualRoot->SetRelativeRotation(FRotator(0.f, kVisualYaw, 0.f));
		VisualRoot->SetRelativeLocation(kVisualBaseLoc);
	}
	VisualYawOffsetSmoothed = 0.f;
	PitchSmoothed = 0.f;
	WobbleTime = 0.f;
	FrontSteerLift = 0.f;
	CamRollRight = 0.f;
	WheelieBlend = 0.f;
	WheelieTime = 0.f;
	CamYawWorld = SpawnYaw;
	CamGroundZ = SpawnLocation.Z;
	CamBoomDist = -1.f;
	bCamStateInit = false;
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
	bAirFromRamp = false;
	HopAirTime = 0.f;
	LastAirImpactSpeed = 0.f;
	LastAirApex = 0.f;
	AirStartZ = SpawnLocation.Z;
	LastGroundNormal = FVector::UpVector;
	LookBackBlend = 0.f;
	PendingDriftPoints = 0.f;
	WallContactAge = 1.f;
	WallFxCooldown = 0.f;
	WallRubCooldown = 0.f;
	bHaloPrevValid = false;
	bHasPrevRearContact = false;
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
	CanClankSound = LoadObject<USoundWave>(nullptr, kCanClankPath);
	TireThumpSound = LoadObject<USoundWave>(nullptr, kTireThumpPath);
	ImpactThudSound = LoadObject<USoundWave>(nullptr, kImpactThudPath);
	HaloChimeSound = LoadObject<USoundWave>(nullptr, kHaloChimePath);
	SirenSound = LoadObject<USoundWave>(nullptr, kSirenPath);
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
	if (SirenSound)
	{
		// Created silent: the siren is a one-shot cue fired from UpdateAudio when a chase starts, then stopped.
		SirenAudio = UGameplayStatics::CreateSound2D(this, SirenSound, 0.f, 1.f, 0.f, nullptr, false, false);
	}

	bFXReady = true;
	UE_LOG(LogTemp, Display, TEXT("[SignatureBikePawn] FX: skidMarks=%d carve=%d speedLines=%d dust=%d skidAudio=%d windAudio=%d chainAudio=%d sirenAudio=%d"),
		SkidMarkComp ? 1 : 0, CarveMarkComp ? 1 : 0, SpeedLinesComp ? 1 : 0, DustComps.Num(), SkidAudio ? 1 : 0, WindAudio ? 1 : 0, ChainAudio ? 1 : 0, SirenAudio ? 1 : 0);
	UE_LOG(LogTemp, Display, TEXT("[SignatureBikePawn] SFX: chirp=%d whoosh=%d canClank=%d tireThump=%d impactThud=%d haloChime=%d siren=%d"),
		SkidChirpSound ? 1 : 0, ExitWhooshSound ? 1 : 0, CanClankSound ? 1 : 0, TireThumpSound ? 1 : 0, ImpactThudSound ? 1 : 0, HaloChimeSound ? 1 : 0, SirenSound ? 1 : 0);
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
	if (ok)
	{
		// distance from the bike origin back to the rear tyre contact patch (wheelie pivot)
		RearPivotDist = FMath::Clamp(FMath::Abs(RearAxleLocalX), 35.f, 75.f);
	}
	RestFrontClearance = RestWheelF.GetLocation().Z - WheelRadiusCm;
	UE_LOG(LogTemp, Display, TEXT("[SignatureBikePawn] bike pose init=%d crankLoc=%s pedalL=%s wheelF=%s wheelR=%s rearAxleX=%.1f frontAxleX=%.1f"),
		ok ? 1 : 0, *RestCrank.GetLocation().ToString(), *RestPedalL.GetLocation().ToString(), *RestWheelF.GetLocation().ToString(), *RestWheelR.GetLocation().ToString(), RearAxleLocalX, FrontAxleLocalX);
}

// ============================================================================ per-frame updates

float ASignatureBikePawn::ComputeFrontWheelLift(const FQuat& VisualQuat) const
{
	if (!bPoseInited)
	{
		return 0.f;
	}
	// Work in VisualRoot (bike) space: gravity "down" is the inverse visual rotation of world up.
	// The steered wheel is a disc of radius WheelRadiusCm whose axle is the steered lateral axis.
	// Its lowest point along the ground normal is: N.C - R * sqrt(1 - (N.A)^2).
	// Lean, pitch, visual yaw and steering all live in VisualQuat/Center/Axle, so the clearance is exact.
	const FVector GroundNormal = VisualQuat.Inverse().RotateVector(FVector::UpVector);
	const float SteerDeg = State.SteerSmoothed * SteerVisualDeg * FMath::Lerp(1.f, SkidSteerVisualMult, State.SkidBlend);
	const FQuat QSteer(kSteerAxisLocal, FMath::DegreesToRadians(SteerDeg));
	const FVector SteerHead = RestSteer.GetLocation();
	const FVector WheelCenter = SteerHead + QSteer.RotateVector(RestWheelF.GetLocation() - SteerHead);
	const FVector Axle = QSteer.RotateVector(kAxleAxis);
	const float NdotA = FMath::Clamp(FVector::DotProduct(GroundNormal, Axle), -1.f, 1.f);
	const float Support = FMath::Sqrt(FMath::Max(0.f, 1.f - NdotA * NdotA));
	const float Clearance = FVector::DotProduct(GroundNormal, WheelCenter) - WheelRadiusCm * Support;
	// Only remove a deficit relative to the resting pose; never lift the wheel off the ground for a gain.
	const float Deficit = RestFrontClearance - Clearance;
	return (Deficit > 0.01f) ? FMath::Min(Deficit + 0.05f, 8.f) : 0.f;
}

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

	// Wheelie Rush: lift the front wheel about the rear tyre contact patch while the rush is live
	// (suppressed in the air, at walking pace, while pivoting, or on the game-over screen).
	const bool bWheelieActive = WheelieRushTimeLeft > 0.f && !State.bAirborne && FMath::Abs(State.Speed) > 250.f
		&& !State.bPivoting && !IsRunOver();
	WheelieBlend = FMath::FInterpTo(WheelieBlend, bWheelieActive ? 1.f : 0.f, Dt, bWheelieActive ? kWheelieBlendIn : kWheelieBlendOut);
	WheelieBlend = FMath::Clamp(WheelieBlend, 0.f, 1.f);
	WheelieTime += Dt;
	const float WheelieAngle = WheelieBlend * (FMath::Max(0.f, WheeliePitchDeg)
		+ FMath::Sin(WheelieTime * WheelieWobbleRate) * WheelieWobbleDeg);
	const float TotalPitch = PitchSmoothed + WheelieAngle;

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
		const FQuat QPitch(FVector::RightVector, FMath::DegreesToRadians(-TotalPitch));
		const FQuat VisualQuat = QPitch * QLean * QYaw;
		VisualRoot->SetRelativeRotation(VisualQuat);

		// Wheelie: pivot about the rear tyre contact patch so the rear wheel stays planted on the
		// road while the front lifts, instead of the whole bike spinning about its middle.
		if (WheelieBlend > 0.001f)
		{
			const FQuat RestYaw(FVector::UpVector, FMath::DegreesToRadians(kVisualYaw));
			const FVector RearInRoot = RestYaw.Inverse().RotateVector(FVector(-RearPivotDist, 0.f, 0.f));
			const FVector PivotCapsule(-RearPivotDist, 0.f, kVisualBaseLoc.Z);
			const FVector PivotLoc = PivotCapsule - VisualQuat.RotateVector(RearInRoot);
			VisualRoot->SetRelativeLocation(FMath::Lerp(kVisualBaseLoc, PivotLoc, WheelieBlend));
		}
		else
		{
			VisualRoot->SetRelativeLocation(kVisualBaseLoc);
		}

		// Skid lean + nose-down skid pitch + fork steer can push the front tyre a few cm under the road.
		// Lift the steering assembly along ground normal immediately when needed, ease it back down.
		const float TargetLift = ComputeFrontWheelLift(VisualQuat);
		const float EasedLift = (Dt > 0.f) ? FMath::FInterpTo(FrontSteerLift, TargetLift, Dt, 14.f) : FrontSteerLift;
		FrontSteerLift = FMath::Max(TargetLift, EasedLift);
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
	// Lift fork + cockpit + front wheel together along the ground normal in bike space; this keeps the
	// front contact patch on the road during skid lean/pitch/steer without floating the whole bike.
	FVector GroundNormal(0.f, 0.f, 1.f);
	if (VisualRoot)
	{
		GroundNormal = VisualRoot->GetRelativeTransform().GetRotation().Inverse().RotateVector(FVector::UpVector);
	}
	const FVector FrontLiftVec = GroundNormal * FrontSteerLift;
	if (CompFork)
	{
		CompFork->SetBoneTransformByName(TEXT("Steer"), FTransform(QSteer * RestSteer.GetRotation(), SteerHead + FrontLiftVec, RestSteer.GetScale3D()), EBoneSpaces::ComponentSpace);
	}
	if (CompCockpit)
	{
		CompCockpit->SetBoneTransformByName(TEXT("Steer"), FTransform(QSteer * RestSteer.GetRotation(), SteerHead + FrontLiftVec, RestSteer.GetScale3D()), EBoneSpaces::ComponentSpace);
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
		const FVector WheelPos = SteerHead + QSteer.RotateVector(RestWheelF.GetLocation() - SteerHead) + FrontLiftVec;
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

	// ---- hold-Q look back: swing over the rider to a rear view, release to return to the chase
	{
		const bool bWantsLookBack = bLookBackHeld && !bInIntro;
		const float LookTarget = bWantsLookBack ? 1.f : 0.f;
		const float LookResp = FMath::Max((LookTarget > LookBackBlend) ? LookBackEnterResponse : LookBackExitResponse, 0.1f);
		LookBackBlend = (Dt > 0.f) ? FMath::FInterpTo(LookBackBlend, LookTarget, Dt, LookResp) : LookTarget;
		LookBackBlend = FMath::Clamp(LookBackBlend, 0.f, 1.f);
	}

	const FVector ActorLoc = GetActorLocation();
	const float ActorYaw = GetActorRotation().Yaw;

	// ---- camera state init after spawn / reset
	if (!bCamStateInit)
	{
		CamYawWorld = State.HeadingYaw;
		CamGroundZ = ActorLoc.Z;
		CamBoomDist = -1.f;
		bCamStateInit = true;
	}

	// ---- trailing chase yaw: the view springs toward the heading in world space instead of
	// being bolted 1:1 to the actor. It lags on turn-in and settles gently on exit.
	{
		const bool bFastManeuver = State.bSkidding || State.bPivoting;
		const float YawResp = State.bPivoting ? CamYawResponsePivot : (State.bSkidding ? CamYawResponseSkid : CamYawResponse);
		const float MaxLag = bFastManeuver ? CamLagMaxDeg : CamNormalMaxLagDeg;
		const float HeadingDelta = FMath::FindDeltaAngleDegrees(CamYawWorld, State.HeadingYaw);
		if (Dt > 0.f)
		{
			const float Step = HeadingDelta * (1.f - FMath::Exp(-FMath::Max(YawResp, 0.1f) * Dt));
			const float RemainingLag = FMath::Clamp(HeadingDelta - Step, -FMath::Max(MaxLag, 0.f), FMath::Max(MaxLag, 0.f));
			CamYawWorld = FRotator::NormalizeAxis(State.HeadingYaw - RemainingLag);
		}
		else
		{
			CamYawWorld = State.HeadingYaw;
		}
	}

	// Smooth the vertical follow so curb step-ups, hop arcs and landings read as motion instead of pops.
	CamGroundZ = (Dt > 0.f) ? FMath::FInterpTo(CamGroundZ, ActorLoc.Z, Dt, FMath::Max(CamGroundResponse, 0.1f)) : ActorLoc.Z;

	const float RollTarget = FMath::Clamp(State.LeanDeg * CamRollFraction, -CamRollMaxDeg, CamRollMaxDeg);
	CamRollRight = (Dt > 0.f) ? FMath::FInterpTo(CamRollRight, RollTarget, Dt, FMath::Max(CamRollResponse, 0.1f)) : 0.f;

	// Scale the mild speed FOV against the current pedal ceiling, so sprint speed adds only a subtle widen.
	const float SpeedT = FMath::Clamp(State.Speed / FMath::Max(State.EffectiveMaxSpeed, 1.f), 0.f, 1.12f);
	const float TargetFov = BaseFov + SpeedT * SpeedT * FovSpeedBoost + State.SkidBlend * FovSkidBoost + FovPop + LookBackFovBoost * LookBackBlend + (bPriorityActive ? 1.8f : 0.f);
	CamFov = (Dt > 0.f) ? FMath::FInterpTo(CamFov, TargetFov, Dt, FMath::Max(FovResponse, 0.1f)) : TargetFov;

	const float Shake = ShakeTrauma * ShakeTrauma;
	const float N1 = FMath::Sin(ShakeTime * 27.3f);
	const float N2 = FMath::Sin(ShakeTime * 33.1f + 1.7f);
	const float N3 = FMath::Sin(ShakeTime * 21.7f + 0.6f);
	const float ShakePitch = N1 * Shake * ShakeAmpDeg;
	const float ShakeYaw = N2 * Shake * ShakeAmpDeg;
	const float ShakeRoll = N3 * Shake * ShakeAmpDeg * 0.8f;
	const FVector ShakeLoc(0.f, N2 * Shake * ShakeAmpLoc, N1 * Shake * ShakeAmpLoc);

	// ---- chase camera pose, relative to the actor (so the intro blend can still use local space)
	FVector ChaseLoc;
	FRotator ChaseRot;
	if (bFirstPerson)
	{
		// first person keeps the capsule-local eye; only a fraction of the trailing yaw
		const float RelativeLag = FMath::FindDeltaAngleDegrees(State.HeadingYaw, CamYawWorld);
		ChaseLoc = FVector(10.f, 0.f, 128.f) + ShakeLoc * 0.5f;
		ChaseRot = FRotator(-3.f + ShakePitch, RelativeLag * CamFirstPersonLagFraction + 180.f * LookBackBlend + ShakeYaw, -CamRollRight + ShakeRoll);
	}
	else
	{
		// Look back orbits the boom around the rider: 0 = behind, 1 = ahead of the bike looking rearward.
		const float BaseYawRad = FMath::DegreesToRadians(CamYawWorld);
		const FVector BaseFwd2D(FMath::Cos(BaseYawRad), FMath::Sin(BaseYawRad), 0.f);
		const FVector BaseRight2D(-BaseFwd2D.Y, BaseFwd2D.X, 0.f);
		const float OrbitYawRad = FMath::DegreesToRadians(CamYawWorld + 180.f * LookBackBlend);
		const FVector OrbitFwd2D(FMath::Cos(OrbitYawRad), FMath::Sin(OrbitYawRad), 0.f);
		const FVector SideShift = BaseRight2D * (LookBackSideOffset * LookBackBlend);
		const FVector Pivot = FVector(ActorLoc.X, ActorLoc.Y, CamGroundZ + CamPivotHeight + LookBackHeightOffset * 0.45f * LookBackBlend) + SideShift * 0.35f;
		const FVector Desired = FVector(
			ActorLoc.X - OrbitFwd2D.X * CamDistance,
			ActorLoc.Y - OrbitFwd2D.Y * CamDistance,
			CamGroundZ + CamHeight + LookBackHeightOffset * LookBackBlend) + SideShift;

		FVector BoomDir = Desired - Pivot;
		const float MaxDist = BoomDir.Size();
		float TargetDist = MaxDist;
		if (MaxDist > 1.f)
		{
			BoomDir /= MaxDist;
			if (bCameraCollision && GetWorld())
			{
				// spring-arm probe from the rider's chest to the desired camera spot; static and
				// dynamic blockers (moving traffic, parked cars) both count
				FHitResult Hit;
				FCollisionQueryParams Params(SCENE_QUERY_STAT(BikeCamCollision), false, this);
				// Traffic cars (especially a cop tailgating the rider) must not pull the chase boom into the rider.
				for (TActorIterator<ASignatureTraffic> TrafficIt(GetWorld()); TrafficIt; ++TrafficIt)
				{
					Params.AddIgnoredActor(*TrafficIt);
				}
				FCollisionObjectQueryParams ObjParams;
				ObjParams.AddObjectTypesToQuery(ECC_WorldStatic);
				ObjParams.AddObjectTypesToQuery(ECC_WorldDynamic);
				const FCollisionShape Probe = FCollisionShape::MakeSphere(FMath::Max(1.f, CamCollisionRadius));
				if (GetWorld()->SweepSingleByObjectType(Hit, Pivot, Pivot + BoomDir * MaxDist, FQuat::Identity, ObjParams, Probe, Params))
				{
					TargetDist = FMath::Clamp(Hit.Distance - CamCollisionPadding, CamMinDistance, MaxDist);
				}
			}
		}
		if (Dt <= 0.f || CamBoomDist < 0.f)
		{
			CamBoomDist = TargetDist;
		}
		else
		{
			// pull in promptly when blocked, ease back out slowly so corners do not snap the view
			const float BoomResp = (TargetDist < CamBoomDist) ? CamBoomInResponse : CamBoomOutResponse;
			CamBoomDist = FMath::FInterpTo(CamBoomDist, TargetDist, Dt, FMath::Max(BoomResp, 0.1f));
		}
		CamBoomDist = FMath::Clamp(CamBoomDist, FMath::Min(CamMinDistance, MaxDist), MaxDist);

		const FVector ShakeWorld = FRotator(0.f, ActorYaw, 0.f).RotateVector(ShakeLoc);
		const FVector CamWorldPos = Pivot + BoomDir * CamBoomDist + ShakeWorld;
		// Chase aims at the rider's chest; look-back aims further down the road behind so the rider
		// sits off-centre and pursuing traffic stays visible.
		const FVector LookAt = FVector(ActorLoc.X, ActorLoc.Y, CamGroundZ + CamLookAtHeight - 10.f * LookBackBlend) - BaseFwd2D * (LookBackAimDistance * LookBackBlend);
		FRotator WorldRot = (LookAt - CamWorldPos).Rotation();
		WorldRot.Pitch += ShakePitch;
		WorldRot.Yaw = FRotator::NormalizeAxis(WorldRot.Yaw + ShakeYaw);
		WorldRot.Roll = -CamRollRight + ShakeRoll;

		const FQuat ActorQuat = FRotator(0.f, ActorYaw, 0.f).Quaternion();
		ChaseLoc = ActorQuat.UnrotateVector(CamWorldPos - ActorLoc);
		ChaseRot = FRotator(WorldRot.Pitch, FRotator::NormalizeAxis(WorldRot.Yaw - ActorYaw), WorldRot.Roll);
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

	if (bLookBackTest)
	{
		if (!bLookBackMidLogged && LookBackTestTime >= 1.40f)
		{
			bLookBackMidLogged = true;
			const FRotator CamWorldRot(ChaseRot.Pitch, FRotator::NormalizeAxis(ActorYaw + ChaseRot.Yaw), ChaseRot.Roll);
			FVector CamFwd = CamWorldRot.Vector(); CamFwd.Z = 0.f; CamFwd.Normalize();
			const FVector BikeFwd = FRotator(0.f, State.HeadingYaw, 0.f).Vector();
			LookBackMidDot = FVector::DotProduct(CamFwd, BikeFwd);
			UE_LOG(LogTemp, Display, TEXT("[BikeLookBack] LOOK blend=%.2f dot=%.2f camLocal=(%.0f,%.0f,%.0f)"),
				LookBackBlend, LookBackMidDot, ChaseLoc.X, ChaseLoc.Y, ChaseLoc.Z);
		}
		if (!bLookBackEndLogged && LookBackTestTime >= 2.45f)
		{
			bLookBackEndLogged = true;
			const FRotator CamWorldRot(ChaseRot.Pitch, FRotator::NormalizeAxis(ActorYaw + ChaseRot.Yaw), ChaseRot.Roll);
			FVector CamFwd = CamWorldRot.Vector(); CamFwd.Z = 0.f; CamFwd.Normalize();
			const FVector BikeFwd = FRotator(0.f, State.HeadingYaw, 0.f).Vector();
			const float Dot = FVector::DotProduct(CamFwd, BikeFwd);
			UE_LOG(LogTemp, Display, TEXT("[BikeLookBack] RELEASE blend=%.2f dot=%.2f camLocal=(%.0f,%.0f,%.0f)"),
				LookBackBlend, Dot, ChaseLoc.X, ChaseLoc.Y, ChaseLoc.Z);
			UE_LOG(LogTemp, Display, TEXT("[BikeLookBack] DONE"));
			FGenericPlatformMisc::RequestExit(false);
		}
	}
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
	// Speed lines are short bursts only: halo pickup (SpeedLineBurst 1.3), PERFECT/chained exits, or speed
	// beyond the halo cap. The normal +10% slingshot / halo hold sits below this line threshold, so the
	// boosted seconds stay clean while the pickup flash lasts just a moment.
	const float Ceiling = FMath::Max(State.EffectiveMaxSpeed, Tuning.MaxSpeed);
	const float LineThreshold = Ceiling * FMath::Max(1.f, Tuning.HaloBoostOverspeedFactor);
	const float OverspeedRange = FMath::Max(Ceiling * (FMath::Max(1.f, Tuning.MaxOverspeedFactor) - 1.f), 1.f);
	const float OverspeedT = FMath::Clamp((State.Speed - LineThreshold) / OverspeedRange, 0.f, 1.f);
	SpeedLineBurst = (Dt > 0.f) ? FMath::FInterpTo(SpeedLineBurst, 0.f, Dt, FMath::Max(SpeedLineBurstDecay, 0.1f)) : 0.f;
	const float PriorityLine = bPriorityActive ? 0.22f : 0.f; // subtle constant streak-light while Priority runs
	const float Target = FMath::Clamp(FMath::Max(OverspeedT, SpeedLineBurst), 0.f, 1.3f) * SpeedLinesOpacity + PriorityLine * SpeedLinesOpacity;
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

void ASignatureBikePawn::DuckMusic(float Strength, float HoldSeconds)
{
	if (UWorld* W = GetWorld())
	{
		if (ASignatureGameMode* GM = Cast<ASignatureGameMode>(W->GetAuthGameMode()))
		{
			GM->DuckMusic(Strength, HoldSeconds);
		}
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
	const float AbsV = FMath::Abs(State.Speed);
	const float CruiseDen = FMath::Max(Tuning.MaxSpeed, 1.f);
	const float SprintDen = FMath::Max(Tuning.MaxSpeed * FMath::Max(1.f, Tuning.PedalTopSpeedFactor), 1.f);
	const float SpeedT = FMath::Clamp(AbsV / CruiseDen, 0.f, 1.f);
	// Wind builds all the way to the pedal-momentum sprint ceiling (and a little past it in a halo boost).
	const float WindT = FMath::Clamp(AbsV / SprintDen, 0.f, 1.12f);
	const float PivotSlide = State.PivotBlend * 0.85f;
	const float Slide = FMath::Max(State.SkidBlend, PivotSlide);
	const float SlipT = FMath::Clamp(FMath::Abs(State.SlipAngleDeg) / 42.f, 0.f, 1.f);
	const float Scrub = FMath::Max(SlipT, PivotSlide);
	if (SkidAudio)
	{
		// fast attack when the rear locks, softer release when grip returns
		const float Target = Slide * (0.50f + 0.50f * Scrub) * (0.58f + 0.42f * SpeedT) * SkidVolume;
		const float Rate = Target > CurSkidVol ? 14.f : 8.f;
		CurSkidVol = (Dt > 0.f) ? FMath::FInterpTo(CurSkidVol, Target, Dt, Rate) : Target;
		SkidAudio->SetVolumeMultiplier(CurSkidVol);
		SkidAudio->SetPitchMultiplier(0.84f + 0.22f * SpeedT + 0.12f * Scrub);
	}
	if (WindAudio)
	{
		// no sub-heavy idle rumble: wind rises with real speed and scales with sprint momentum
		const float Target = WindVolume * FMath::Pow(WindT, 1.4f);
		const float Rate = Target > CurWindVol ? 4.5f : 2.8f;
		CurWindVol = (Dt > 0.f) ? FMath::FInterpTo(CurWindVol, Target, Dt, Rate) : Target;
		WindAudio->SetVolumeMultiplier(CurWindVol);
		WindAudio->SetPitchMultiplier(FMath::Clamp(0.78f + 0.34f * WindT, 0.78f, 1.16f));
	}
	if (ChainAudio)
	{
		// fixed gear: the drivetrain whirs whenever the wheels (and pedals) turn; it stops while the rear is locked / pivoting.
		const bool bPedaling = !State.bSkidding && !State.bPivoting && AbsV > 30.f;
		const float Target = bPedaling ? ChainVolume * FMath::Clamp(AbsV / SprintDen, 0.22f, 1.05f) : 0.f;
		CurChainVol = (Dt > 0.f) ? FMath::FInterpTo(CurChainVol, Target, Dt, bPedaling ? 7.f : 12.f) : Target;
		ChainAudio->SetVolumeMultiplier(CurChainVol);
		// pitch follows the pedal cadence (clip rate in UpdateRiderAnim is Abs(Speed)/1400)
		ChainAudio->SetPitchMultiplier(FMath::Clamp(AbsV / 1400.f, 0.32f, 1.65f));
	}
	if (SirenAudio)
	{
		// Siren = a single chase-start cue only. On the rising edge of the chase it plays one short
		// wail burst, holds briefly, then fades smoothly to silence and stops. It never wails during
		// SPOTTED, never loops as a pursuit bed, and stays silent for the rest of the chase until the
		// next chase is initiated.
		const bool bRunOverNow = bWon || bGameOver;
		if (!bRunOverNow && bCopChaseActive && !bPrevCopChaseActive)
		{
			bSirenCueActive = true;
			SirenCueAge = 0.f;
			CurSirenVol = 0.f;
			SirenAudio->SetPitchMultiplier(1.f);
			SirenAudio->Play(0.f);
			UE_LOG(LogTemp, Display, TEXT("[SignatureBikePawn] siren cue start hold=%.2fs fade=%.2fs"), SirenHoldSeconds, SirenFadeSeconds);
		}
		bPrevCopChaseActive = bCopChaseActive;

		if (bSirenCueActive)
		{
			SirenCueAge += Dt;
			const float Hold = FMath::Max(0.f, SirenHoldSeconds);
			const float Fade = FMath::Max(0.05f, SirenFadeSeconds);
			float Env = 0.f;
			if (bRunOverNow)
			{
				Env = 0.f;
			}
			else if (SirenCueAge < Hold)
			{
				Env = FMath::Clamp(SirenCueAge / 0.05f, 0.f, 1.f); // 50 ms attack
			}
			else
			{
				const float T = FMath::Clamp((SirenCueAge - Hold) / Fade, 0.f, 1.f);
				Env = 1.f - FMath::SmoothStep(0.f, 1.f, T);
			}
			CurSirenVol = SirenVolume * Env;
			SirenAudio->SetVolumeMultiplier(FMath::Max(0.f, CurSirenVol));
			if (bRunOverNow || (SirenCueAge >= Hold + Fade && Env <= 0.001f))
			{
				SirenAudio->Stop();
				UE_LOG(LogTemp, Display, TEXT("[SignatureBikePawn] siren cue end age=%.2fs chase=%d"), SirenCueAge, bCopChaseActive ? 1 : 0);
				bSirenCueActive = false;
				CurSirenVol = 0.f;
			}
		}
	}
}

void ASignatureBikePawn::RunCurbTestInput(float Dt, float& Throttle, float& SteerInput, bool& bBrake, bool& bSkidKey, bool& bPivotKey)
{
	CurbTestStageTime += Dt;
	auto PlaceForCurb = [this](double Xm, double Ym, float Yaw, float Speed)
	{
		const FVector Fwd = FRotator(0.f, Yaw, 0.f).Vector();
		const FVector Loc(Xm * 100.0, Ym * 100.0, kCapsuleHalfHeight + 0.4f);
		SetActorLocation(Loc, false, nullptr, ETeleportType::TeleportPhysics);
		SetActorRotation(FRotator(0.f, Yaw, 0.f));
		SignatureBike::ResetState(State, Yaw);
		State.Velocity = FVector(Fwd.X, Fwd.Y, 0.f) * Speed;
		State.Speed = Speed;
		CurbTestStartX = Loc.X;
		CurbTestStageTime = 0.f;
		CurbStepCount = 0;
		WallHitCount = 0;
		LastWallImpactSpeed = 0.f;
		WallContactAge = 1.f;
		bIntroActive = false;
		IntroBlend = 1.f;
	};
	if (!bCurbTestStarted)
	{
		bCurbTestStarted = true;
		PlaceForCurb(36.0, 0.0, 0.f, 450.f); // straight into the east curb (x=42), sidewalk x=42..46
	}
	else if (CurbTestStage == 0 && CurbTestStageTime >= 1.9f)
	{
		const FVector Loc = GetActorLocation();
		UE_LOG(LogTemp, Display, TEXT("[BikeCurbTest] STRAIGHT dx=%.0fcm x=%.0f steps=%d walls=%d speed=%.0f impact=%.0f z=%.0f"),
			Loc.X - CurbTestStartX, Loc.X, CurbStepCount, WallHitCount, State.Speed, LastWallImpactSpeed, Loc.Z);
		CurbTestStage = 1;
		PlaceForCurb(36.5, 27.2, 0.f, 450.f); // east along the south crosswalk into the SE corner ramp (x~44,y~28)
	}
	else if (CurbTestStage == 1 && CurbTestStageTime >= 2.1f)
	{
		const FVector Loc = GetActorLocation();
		UE_LOG(LogTemp, Display, TEXT("[BikeCurbTest] CORNER dx=%.0fcm x=%.0f y=%.0f steps=%d walls=%d speed=%.0f impact=%.0f z=%.0f"),
			Loc.X - CurbTestStartX, Loc.X, Loc.Y, CurbStepCount, WallHitCount, State.Speed, LastWallImpactSpeed, Loc.Z);
		UE_LOG(LogTemp, Display, TEXT("[BikeCurbTest] DONE"));
		FGenericPlatformMisc::RequestExit(false);
	}
	Throttle = 1.f;
	SteerInput = 0.f;
	bBrake = false;
	bSkidKey = false;
	bPivotKey = false;
}

void ASignatureBikePawn::RunRampTestInput(float Dt, float& Throttle, float& SteerInput, bool& bBrake, bool& bSkidKey, bool& bPivotKey)
{
	RampTestTime += Dt;
	if (!bRampTestStarted)
	{
		bRampTestStarted = true;
		// Construction zone 1 (make_city_map.py build_construction_zones): sidewalk at z=15 cm, ramp foot at
		// x=580 cm on y=-2800 cm, uphill along +X (ramp 580..1000, deck 1000..1400, down ramp 1400..1820).
		const float SideZ = 15.f;
		const float Yaw = 0.f;
		const FVector Fwd = FRotator(0.f, Yaw, 0.f).Vector();
		const FVector Loc(430.f, -2800.f, SideZ + kCapsuleHalfHeight + 0.4f);
		SetActorLocation(Loc, false, nullptr, ETeleportType::TeleportPhysics);
		SetActorRotation(FRotator(0.f, Yaw, 0.f));
		SignatureBike::ResetState(State, Yaw);
		State.Velocity = FVector(Fwd.X, Fwd.Y, 0.f) * 520.f;
		State.Speed = 520.f;
		RampTestStartZ = Loc.Z;
		RampTestMaxZ = Loc.Z;
		RampTestTime = 0.f;
		bIntroActive = false;
		IntroBlend = 1.f;
		Throttle = 1.f; SteerInput = 0.f; bBrake = false; bSkidKey = false; bPivotKey = false;
		return;
	}
	const FVector Loc = GetActorLocation();
	RampTestMaxZ = FMath::Max(RampTestMaxZ, Loc.Z);
	if (FMath::FloorToInt(RampTestTime / 0.3f) != FMath::FloorToInt((RampTestTime - Dt) / 0.3f))
	{
		UE_LOG(LogTemp, Display, TEXT("[BikeRampTest] t=%.2f x=%.0f z=%.0f speed=%.0f walls=%d"), RampTestTime, Loc.X, Loc.Z, State.Speed, WallHitCount);
	}
	if (RampTestTime >= 6.0f)
	{
		UE_LOG(LogTemp, Display, TEXT("[BikeRampTest] RAMP startZ=%.0f maxZ=%.0f endZ=%.0f endX=%.0f dz=%.0f speed=%.0f walls=%d"),
			RampTestStartZ, RampTestMaxZ, Loc.Z, Loc.X, RampTestMaxZ - RampTestStartZ, State.Speed, WallHitCount);
		UE_LOG(LogTemp, Display, TEXT("[BikeRampTest] DONE"));
		FGenericPlatformMisc::RequestExit(false);
	}
	Throttle = 1.f; SteerInput = 0.f; bBrake = false; bSkidKey = false; bPivotKey = false;
}

void ASignatureBikePawn::RunAirTestInput(float Dt, float& Throttle, float& SteerInput, bool& bBrake, bool& bSkidKey, bool& bPivotKey)
{
	AirTestTime += Dt;
	AirTestStageTime += Dt;
	const FVector Loc = GetActorLocation();
	AirTestMinZ = FMath::Min(AirTestMinZ, Loc.Z);
	AirTestMaxZ = FMath::Max(AirTestMaxZ, Loc.Z);
	if (bInAir)
	{
		AirTestSawAir = true;
		AirTestPrevAir = true;
	}
	else
	{
		if (AirTestPrevAir)
		{
			AirTestLanded = true;
			AirTestImpact = LastAirImpactSpeed;
		}
		AirTestPrevAir = false;
	}

	auto BeginStage = [this]()
	{
		AirTestStageTime = 0.f;
		const float Z = GetActorLocation().Z;
		AirTestMinZ = Z;
		AirTestMaxZ = Z;
		AirTestSawAir = bInAir;
		AirTestPrevAir = bInAir;
		AirTestLanded = false;
		AirTestImpact = 0.f;
	};

	Throttle = 0.f; SteerInput = 0.f; bBrake = false; bSkidKey = false; bPivotKey = false;

	if (AirTestStage == 0)
	{
		if (AirTestStageTime <= Dt * 1.5f)
		{
			// Stand on the Zone1 deck near its open side edge and ride straight off it at speed.
			SetActorLocation(FVector(1100.f, -2940.f, 250.f), false, nullptr, ETeleportType::TeleportPhysics);
			SetActorRotation(FRotator(0.f, -90.f, 0.f));
			SignatureBike::ResetState(State, -90.f);
			State.Velocity = FVector(0.f, -360.f, 0.f);
			State.Speed = 360.f;
			SnapToFloor();
			bInAir = false; VerticalVel = 0.f; HopOffset = 0.f; State.bAirborne = false;
			bIntroActive = false; IntroBlend = 1.f;
			AirTestStageStartZ = GetActorLocation().Z;
			AirTestMinZ = AirTestStageStartZ;
			AirTestMaxZ = AirTestStageStartZ;
			AirTestSawAir = false; AirTestLanded = false; AirTestPrevAir = false; AirTestImpact = 0.f;
		}
		if (AirTestStageTime >= 1.00f)
		{
			UE_LOG(LogTemp, Display, TEXT("[BikeAirTest] DROP startZ=%.0f endZ=%.0f drop=%.0f minZ=%.0f air=%d landed=%d impact=%.0f"),
				AirTestStageStartZ, Loc.Z, AirTestStageStartZ - Loc.Z, AirTestMinZ, AirTestSawAir ? 1 : 0, AirTestLanded ? 1 : 0, AirTestImpact);
			AirTestStage = 1;
			BeginStage();
		}
	}
	else if (AirTestStage == 1)
	{
		if (AirTestStageTime <= Dt * 1.5f)
		{
			// Ride up the Zone1 construction ramp and hop on the slope: the hop carries ramp momentum,
			// then real gravity and a capsule landing put the bike back on the surface.
			SetActorLocation(FVector(820.f, -2800.f, 280.f), false, nullptr, ETeleportType::TeleportPhysics);
			SetActorRotation(FRotator(0.f, 0.f, 0.f));
			SignatureBike::ResetState(State, 0.f);
			State.Velocity = FVector(700.f, 0.f, 0.f);
			State.Speed = 700.f;
			SnapToFloor();
			bInAir = false; VerticalVel = 0.f; HopOffset = 0.f; State.bAirborne = false;
			bIntroActive = false; IntroBlend = 1.f;
			AirTestStageStartZ = GetActorLocation().Z;
			AirTestMinZ = AirTestStageStartZ;
			AirTestMaxZ = AirTestStageStartZ;
			AirTestSawAir = false; AirTestLanded = false; AirTestPrevAir = false; AirTestImpact = 0.f;
			AirTestHopFired = false;
		}
		Throttle = 1.f;
		if (AirTestStageTime >= 0.10f && !AirTestHopFired)
		{
			AirTestHopFired = true;
			DoHop();
		}
		if (AirTestStageTime >= 1.35f)
		{
			UE_LOG(LogTemp, Display, TEXT("[BikeAirTest] HOP startZ=%.0f maxZ=%.0f rise=%.0f endZ=%.0f slopeNz=%.2f air=%d landed=%d impact=%.0f"),
				AirTestStageStartZ, AirTestMaxZ, AirTestMaxZ - AirTestStageStartZ, Loc.Z, LastGroundNormal.Z,
				AirTestSawAir ? 1 : 0, AirTestLanded ? 1 : 0, AirTestImpact);
			UE_LOG(LogTemp, Display, TEXT("[BikeAirTest] DONE"));
			FGenericPlatformMisc::RequestExit(false);
		}
	}
}

void ASignatureBikePawn::RunHaloTestInput(float Dt, float& Throttle, float& SteerInput, bool& bBrake, bool& bSkidKey, bool& bPivotKey)
{
	HaloTestTime += Dt;
	if (HaloTestTime <= Dt * 1.5f)
	{
		// L1W0 exit arm: ring Halo_xx sits at (3420,-5040) in the southbound car lane, just past
		// the intersection at (3600,-3600). Start 6 m before it, centred in that lane, heading south.
		SetActorLocation(FVector(3420.f, -4440.f, 250.f), false, nullptr, ETeleportType::TeleportPhysics);
		SetActorRotation(FRotator(0.f, 270.f, 0.f));
		SignatureBike::ResetState(State, 270.f);
		State.Velocity = FVector(0.f, -900.f, 0.f);
		State.Speed = 900.f;
		SnapToFloor();
		bInAir = false; VerticalVel = 0.f; HopOffset = 0.f; State.bAirborne = false;
		bIntroActive = false; IntroBlend = 1.f;
		HaloTestStartHits = HalosCollected;
		HaloTestStartScore = Score;
		HaloTestBoostSeen = false;
		bHasPrevRearContact = false;
	}
	Throttle = 1.f; SteerInput = 0.f; bBrake = false; bSkidKey = false; bPivotKey = false;
	if (State.HaloBoostTime > 0.f)
	{
		HaloTestBoostSeen = true;
	}
	if (HaloTestTime >= 1.35f)
	{
		UE_LOG(LogTemp, Display, TEXT("[BikeHaloTest] HALO hit=%d boost=%d score=%.0f loc=(%.0f,%.0f,%.0f)"),
			HalosCollected - HaloTestStartHits, HaloTestBoostSeen ? 1 : 0, Score - HaloTestStartScore,
			GetActorLocation().X, GetActorLocation().Y, GetActorLocation().Z);
		UE_LOG(LogTemp, Display, TEXT("[BikeHaloTest] DONE"));
		FGenericPlatformMisc::RequestExit(false);
	}
}

void ASignatureBikePawn::RunRingShowcase(float Dt, float& Throttle, float& SteerInput, bool& bBrake, bool& bSkidKey, bool& bPivotKey)
{
	const UWorld* W = GetWorld();
	const double Now = W ? W->GetRealTimeSeconds() : 0.0;
	Throttle = 0.f; SteerInput = 0.f; bBrake = false; bSkidKey = false; bPivotKey = false;

	if (RingShowcaseStage < 0)
	{
		RingShowcaseStage = 0;
		int32 Seen = 0;
		RingShowcaseTarget = INDEX_NONE;
		for (int32 i = 0; i < Halos.Num(); ++i)
		{
			if (Halos[i] && HaloKinds.IsValidIndex(i) && HaloKinds[i] == static_cast<uint8>(ESignatureLoopKind::Street))
			{
				if (Seen == RingShowcaseOrdinal)
				{
					RingShowcaseTarget = i;
					break;
				}
				++Seen;
			}
		}
		if (RingShowcaseTarget == INDEX_NONE || !Halos[RingShowcaseTarget])
		{
			return;
		}
		AActor* A = Halos[RingShowcaseTarget];
		const FVector N = A->GetActorQuat().RotateVector(FVector::UpVector);
		const bool bIdle = RingShowcaseMode == TEXT("idle");
		const bool bPrimed = RingShowcaseMode == TEXT("primed");
		const bool bCommit = RingShowcaseMode == TEXT("commit");
		const float Back = bIdle ? 2600.f : (bPrimed ? 2400.f : 900.f);
		const float Speed = bIdle ? 0.f : (bPrimed ? 1000.f : (bCommit ? 1700.f : 1300.f));
		PlaceScoreTestApproach(A->GetActorLocation(), N, Back, Speed, 0.f);
		LoopStreak = bIdle ? 0 : 2;
		LoopStreakTimeLeft = (LoopStreak > 0) ? 6.f : 0.f;
		Score = 0.f;
		BestComboMult = 1.f;
		bShownLoopHint = true;
		RingShowcaseStartHits = HalosCollected;
		RingShowcaseStartReal = Now;
		RingShowcaseHitReal = -1.0;
		UE_LOG(LogTemp, Display, TEXT("[BikeRingShowcase] SETUP mode=%s target=%d back=%.0f speed=%.0f"), *RingShowcaseMode, RingShowcaseTarget, Back, Speed);
		return;
	}

	// Staging only: a pothole on the scripted lane can drop the chain before the freeze; keep the
	// two-link setup alive until the screenshot frame (real rides never take this path).
	if (HalosCollected == RingShowcaseStartHits && RingShowcaseMode != TEXT("idle") && LoopStreak < 2)
	{
		LoopStreak = 2;
		LoopStreakTimeLeft = 6.f;
	}
	const bool bCommitMode = RingShowcaseMode == TEXT("commit");
	const bool bHitMode = RingShowcaseMode == TEXT("hit");
	const bool bOverdriveMode = RingShowcaseMode == TEXT("overdrive");
	if (bCommitMode)
	{
		Throttle = 0.7f;
		if (Halos.IsValidIndex(RingShowcaseTarget) && Halos[RingShowcaseTarget])
		{
			const float Along = FVector::DotProduct(Halos[RingShowcaseTarget]->GetActorLocation() - GetActorLocation(), GetActorForwardVector());
			if (Along < 360.f && Along > 30.f && CustomTimeDilation > 0.1f)
			{
				CustomTimeDilation = 0.025f;
				UE_LOG(LogTemp, Display, TEXT("[BikeRingShowcase] FREEZE commit along=%.0f haloTime=%.1f"), Along, State.HaloBoostTime);
			}
		}
		return;
	}
	if (bHitMode || bOverdriveMode)
	{
		Throttle = 0.7f;
		if (HalosCollected > RingShowcaseStartHits)
		{
			if (RingShowcaseHitReal < 0.0)
			{
				RingShowcaseHitReal = Now;
			}
			const double Hold = bOverdriveMode ? 0.55 : 0.04;
			if (Now - RingShowcaseHitReal >= Hold && CustomTimeDilation > 0.1f)
			{
				CustomTimeDilation = 0.02f;
				UE_LOG(LogTemp, Display, TEXT("[BikeRingShowcase] FREEZE %s hits=%d score=%.0f priority=%d ptime=%.1f streak=%d"),
					*RingShowcaseMode, HalosCollected, Score, bPriorityActive ? 1 : 0, PriorityTimeLeft, LoopStreak);
			}
		}
		return;
	}

	Throttle = (RingShowcaseMode == TEXT("primed")) ? 0.3f : 0.f;
	if (Now - RingShowcaseStartReal >= 0.72 && CustomTimeDilation > 0.1f)
	{
		CustomTimeDilation = 0.025f;
		UE_LOG(LogTemp, Display, TEXT("[BikeRingShowcase] FREEZE %s streak=%d time=%.1f hits=%d"), *RingShowcaseMode, LoopStreak, LoopStreakTimeLeft, HalosCollected);
	}
}

void ASignatureBikePawn::PlaceScoreTestApproach(const FVector& RingCenter, const FVector& RingNormal, float BackCm, float Speed, float ZOverride)
{
	FVector N(RingNormal.X, RingNormal.Y, 0.f);
	if (!N.Normalize())
	{
		N = FVector::ForwardVector;
	}
	const float Yaw = N.Rotation().Yaw;
	const FVector Start = FVector(RingCenter.X, RingCenter.Y, 0.f) - N * BackCm;
	const float StartZ = (ZOverride > 0.f) ? ZOverride : FMath::Max(50.f, RingCenter.Z - 100.f);
	SetActorLocation(FVector(Start.X, Start.Y, StartZ), false, nullptr, ETeleportType::TeleportPhysics);
	SetActorRotation(FRotator(0.f, Yaw, 0.f));
	SignatureBike::ResetState(State, Yaw);
	bInAir = false; VerticalVel = 0.f; HopOffset = 0.f; State.bAirborne = false;
	bHopScored = false; bAirFromRamp = false;
	SnapToFloor();
	State.HeadingYaw = Yaw;
	State.Velocity = N * Speed;
	State.Speed = Speed;
	State.bAirborne = false;
	bHasPrevRearContact = false;
	bHaloPrevValid = false;
	bIntroActive = false;
	IntroBlend = 1.f;
}

void ASignatureBikePawn::RunScoreTestInput(float Dt, float& Throttle, float& SteerInput, bool& bBrake, bool& bSkidKey, bool& bPivotKey)
{
	ScoreTestTime += Dt;
	Throttle = 0.f; SteerInput = 0.f; bBrake = false; bSkidKey = false; bPivotKey = false;

	auto FindKindOrdinal = [this](ESignatureLoopKind Kind, int32 Ordinal) -> int32
	{
		int32 Seen = 0;
		for (int32 i = 0; i < Halos.Num(); ++i)
		{
			if (HaloKinds.IsValidIndex(i) && HaloKinds[i] == static_cast<uint8>(Kind))
			{
				if (Seen == Ordinal)
				{
					return i;
				}
				++Seen;
			}
		}
		return INDEX_NONE;
	};
	auto LogState = [this](const TCHAR* Tag, int32 N)
	{
		UE_LOG(LogTemp, Display, TEXT("[BikeScoreTest] %s n=%d hits=%d ramp=%d air=%d score=%.0f combo=%.2f streak=%d priority=%d ptime=%.1f links=%d"),
			Tag, N, HalosCollected, RampLoopsCollected, AirLoopsCollected, Score, GetComboMultiplier(), LoopStreak,
			bPriorityActive ? 1 : 0, PriorityTimeLeft, LinkChainsCompleted);
	};

	switch (ScoreTestStep)
	{
	case 0:
	{
		if (Halos.Num() == 0)
		{
			UE_LOG(LogTemp, Display, TEXT("[BikeScoreTest] SUMMARY halos=0"));
			UE_LOG(LogTemp, Display, TEXT("[BikeScoreTest] DONE"));
			FGenericPlatformMisc::RequestExit(false);
			return;
		}
		ScoreTestStartHits = HalosCollected;
		ScoreTestStartScore = Score;
		UE_LOG(LogTemp, Display, TEXT("[BikeScoreTest] SETUP halos=%d total=%d"), Halos.Num(), HalosTotal);
		// ---- 1st street loop
		ScoreTestTarget = FindKindOrdinal(ESignatureLoopKind::Street, 0);
		if (ScoreTestTarget != INDEX_NONE)
		{
			AActor* A = Halos[ScoreTestTarget];
			const FVector N = A->GetActorQuat().RotateVector(FVector::UpVector);
			PlaceScoreTestApproach(A->GetActorLocation(), N, 500.f, 900.f, 0.f);
		}
		ScoreTestTime = 0.f;
		ScoreTestStep = 1;
		break;
	}
	case 1:
		Throttle = 1.f;
		if (HalosCollected - ScoreTestStartHits >= 1 || ScoreTestTime >= 1.6f)
		{
			LogState(TEXT("STREET"), 1);
			// ---- 2nd street loop
			ScoreTestTarget = FindKindOrdinal(ESignatureLoopKind::Street, 1);
			if (ScoreTestTarget != INDEX_NONE)
			{
				AActor* A = Halos[ScoreTestTarget];
				const FVector N = A->GetActorQuat().RotateVector(FVector::UpVector);
				PlaceScoreTestApproach(A->GetActorLocation(), N, 500.f, 900.f, 0.f);
			}
			ScoreTestTime = 0.f;
			ScoreTestStep = 2;
		}
		break;
	case 2:
		Throttle = 1.f;
		if (HalosCollected - ScoreTestStartHits >= 2 || ScoreTestTime >= 1.6f)
		{
			LogState(TEXT("STREET"), 2);
			// ---- 3rd street loop -> Priority Delivery
			ScoreTestTarget = FindKindOrdinal(ESignatureLoopKind::Street, 2);
			if (ScoreTestTarget != INDEX_NONE)
			{
				AActor* A = Halos[ScoreTestTarget];
				const FVector N = A->GetActorQuat().RotateVector(FVector::UpVector);
				PlaceScoreTestApproach(A->GetActorLocation(), N, 500.f, 900.f, 0.f);
			}
			ScoreTestTime = 0.f;
			ScoreTestStep = 3;
		}
		break;
	case 3:
		Throttle = 1.f;
		if (HalosCollected - ScoreTestStartHits >= 3 || ScoreTestTime >= 1.6f)
		{
			LogState(TEXT("STREET"), 3);
			UE_LOG(LogTemp, Display, TEXT("[BikeScoreTest] PRIORITY active=%d mult=%.2f time=%.1f streak=%d"),
				bPriorityActive ? 1 : 0, GetComboMultiplier(), PriorityTimeLeft, LoopStreak);
			const bool bUnifiedTimer = FMath::Abs(PriorityTimeLeft - WheelieRushTimeLeft) < 0.06f;
			UE_LOG(LogTemp, Display, TEXT("[BikeScoreTest] WHEELIE active=%d time=%.1f factor=%.2f haloTime=%.1f unified=%d bonus=%.0f"),
				WheelieRushTimeLeft > 0.f ? 1 : 0, WheelieRushTimeLeft, State.WheelieFactor, State.HaloBoostTime,
				bUnifiedTimer ? 1 : 0, LinkCompleteBonus);
			ScoreTestTime = 0.f;
			ScoreTestStep = 31; // hold so the wheelie pose blends in, then measure it
		}
		break;
	case 31:
		Throttle = 1.f;
		if (ScoreTestTime >= 1.5f)
		{
			// Bike nose (VisualRoot local +Y) lifted above horizontal in pawn space = wheelie angle.
			const FQuat VisQ = VisualRoot ? VisualRoot->GetRelativeTransform().GetRotation() : FQuat::Identity;
			const FVector VisLoc = VisualRoot ? VisualRoot->GetRelativeLocation() : FVector::ZeroVector;
			const FVector NoseInPawn = VisQ.RotateVector(FVector(0.f, 1.f, 0.f));
			const float NoseUpDeg = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(NoseInPawn.Z, -1.f, 1.f)));
			UE_LOG(LogTemp, Display, TEXT("[BikeScoreTest] WHEELIE_POSE noseUp=%.1f locZ=%.1f blend=%.2f speed=%.0f ceiling=%.0f"),
				NoseUpDeg, VisLoc.Z, WheelieBlend, State.Speed, State.EffectiveMaxSpeed);
			// ---- ramp deck loop
			ScoreTestTarget = FindKindOrdinal(ESignatureLoopKind::Ramp, 0);
			if (ScoreTestTarget != INDEX_NONE)
			{
				AActor* A = Halos[ScoreTestTarget];
				const FVector N = A->GetActorQuat().RotateVector(FVector::UpVector);
				PlaceScoreTestApproach(A->GetActorLocation(), N, 170.f, 420.f, A->GetActorLocation().Z - 100.f);
			}
			ScoreTestTime = 0.f;
			ScoreTestStep = 4;
		}
		break;
	case 4:
		Throttle = 1.f;
		if (RampLoopsCollected >= 1 || ScoreTestTime >= 1.4f)
		{
			LogState(TEXT("RAMP"), 1);
			// ---- kicker air loop (placed just before the ring at ring height, airborne)
			ScoreTestTarget = FindKindOrdinal(ESignatureLoopKind::Air, 0);
			if (ScoreTestTarget != INDEX_NONE && Halos[ScoreTestTarget])
			{
				AActor* A = Halos[ScoreTestTarget];
				FVector N = A->GetActorQuat().RotateVector(FVector::UpVector);
				N.Z = 0.f;
				if (!N.Normalize())
				{
					N = FVector::ForwardVector;
				}
				const FVector C = A->GetActorLocation();
				const float Yaw = N.Rotation().Yaw;
				const FVector Start = FVector(C.X, C.Y, 0.f) - N * 160.f;
				SetActorLocation(FVector(Start.X, Start.Y, C.Z), false, nullptr, ETeleportType::TeleportPhysics);
				SetActorRotation(FRotator(0.f, Yaw, 0.f));
				SignatureBike::ResetState(State, Yaw);
				State.HeadingYaw = Yaw;
				State.Velocity = N * 600.f;
				State.Speed = 600.f;
				bInAir = true; State.bAirborne = true; VerticalVel = 140.f; HopAirTime = 0.f;
				AirStartZ = C.Z; bHopScored = false; bAirFromRamp = false;
				bHaloPrevValid = false;
				bIntroActive = false; IntroBlend = 1.f;
			}
			ScoreTestTime = 0.f;
			ScoreTestStep = 5;
		}
		break;
	case 5:
		if (AirLoopsCollected >= 1 || ScoreTestTime >= 1.4f)
		{
			LogState(TEXT("AIR"), 1);
			// ---- finite loop retry: cross the already-collected first street ring again
			ScoreTestStartHits = HalosCollected;
			ScoreTestTarget = FindKindOrdinal(ESignatureLoopKind::Street, 0);
			if (ScoreTestTarget != INDEX_NONE && Halos[ScoreTestTarget])
			{
				AActor* A = Halos[ScoreTestTarget];
				const FVector N = A->GetActorQuat().RotateVector(FVector::UpVector);
				PlaceScoreTestApproach(A->GetActorLocation(), N, 400.f, 900.f, 0.f);
			}
			ScoreTestTime = 0.f;
			ScoreTestStep = 6;
		}
		break;
	case 6:
		Throttle = 1.f;
		if (ScoreTestTime >= 0.9f)
		{
			const bool bHidden = Halos.IsValidIndex(ScoreTestTarget) && Halos[ScoreTestTarget] && Halos[ScoreTestTarget]->IsHidden();
			UE_LOG(LogTemp, Display, TEXT("[BikeScoreTest] FINITE before=%d after=%d hidden=%d"),
				ScoreTestStartHits, HalosCollected, bHidden ? 1 : 0);
			UE_LOG(LogTemp, Display, TEXT("[BikeScoreTest] SUMMARY hits=%d ramp=%d air=%d priority=%d mult=%.2f score=%.0f total=%d"),
				HalosCollected, RampLoopsCollected, AirLoopsCollected, bPriorityActive ? 1 : 0, GetComboMultiplier(), Score, HalosTotal);
			UE_LOG(LogTemp, Display, TEXT("[BikeScoreTest] DONE"));
			FGenericPlatformMisc::RequestExit(false);
			ScoreTestStep = 7;
		}
		break;
	default:
		break;
	}
}

void ASignatureBikePawn::RunWinTestInput(float Dt, float& Throttle, float& SteerInput, bool& bBrake, bool& bSkidKey, bool& bPivotKey)
{
	WinTestTime += Dt;
	Throttle = 0.f; SteerInput = 0.f; bBrake = false; bSkidKey = false; bPivotKey = false;
	if (WinTestStage != 0 || WinTestTime < 0.25f)
	{
		return;
	}
	WinTestStage = 1;

	auto HiddenRingCount = [this]()
	{
		int32 Hidden = 0;
		for (AActor* A : Halos)
		{
			if (A && A->IsHidden())
			{
				++Hidden;
			}
		}
		return Hidden;
	};
	auto CrossNextRing = [this](int32 Index)
	{
		if (!Halos.IsValidIndex(Index) || !Halos[Index])
		{
			return;
		}
		AActor* A = Halos[Index];
		FVector N = A->GetActorQuat().RotateVector(FVector::UpVector);
		N.Z = 0.f;
		if (!N.Normalize())
		{
			N = FVector::ForwardVector;
		}
		const FVector C = A->GetActorLocation();
		// Put the ring plane between two positions 2 x 200 cm apart (< the 450 cm teleport guard),
		// with the bike only "airborne" for kicker rings (the only kind that checks bInAir).
		HaloPrevLoc = C - N * 200.f;
		bHaloPrevValid = true;
		SetActorLocation(C + N * 200.f, false, nullptr, ETeleportType::TeleportPhysics);
		const bool bWasAir = bInAir;
		bInAir = HaloKinds.IsValidIndex(Index) && HaloKinds[Index] == static_cast<uint8>(ESignatureLoopKind::Air);
		UpdateHalos(0.016f);
		bInAir = bWasAir;
	};

	const int32 Goal = GetRingsGoal();
	UE_LOG(LogTemp, Display, TEXT("[BikeWinTest] SETUP total=%d trick=%d goal=%d required=%d hidden=%d"), HalosTotal, TrickRingsTotal, Goal, RingsRequired, HiddenRingCount());
	if (Goal <= 0 || Goal > HalosTotal)
	{
		UE_LOG(LogTemp, Error, TEXT("[BikeWinTest] invalid goal"));
		FGenericPlatformMisc::RequestExit(false);
		return;
	}

	// 79 rings is not a win; a crash at 79 must still end the run, and a fresh run restores every ring.
	for (int32 i = 0; i < Goal - 1; ++i)
	{
		CrossNextRing(i);
	}
	UE_LOG(LogTemp, Display, TEXT("[BikeWinTest] NEAR collected=%d remaining=%d won=%d gameover=%d hidden=%d"),
		HalosCollected, GetRingsRemaining(), IsWon() ? 1 : 0, IsGameOver() ? 1 : 0, HiddenRingCount());
	TriggerGameOver(ESignatureGameOverReason::Wrecked);
	const bool bLostAt79 = IsGameOver() && !IsWon();
	RestartRun();
	const bool bResetAfterLoss = !IsRunOver() && HalosCollected == 0 && HiddenRingCount() == 0 && GetRingsRemaining() == Goal && RunTime <= 0.02f;

	// 80 rings wins; hazards and a forced game over are ignored afterward.
	for (int32 i = 0; i < Goal; ++i)
	{
		CrossNextRing(i);
	}
	const int32 WinCollected = HalosCollected;
	const int32 WinRemaining = GetRingsRemaining();
	const int32 HiddenAtWin = HiddenRingCount();
	const bool bWonAtGoal = IsWon() && !IsGameOver() && WinRemaining == 0 && WinCollected == Goal && HiddenAtWin == Goal;
	TriggerGameOver(ESignatureGameOverReason::Busted);
	UpdateCopBusted(0.5f, true);
	UpdateGameplayPickups(0.016f);
	const bool bWinHeld = IsWon() && !IsGameOver() && HiddenRingCount() == HiddenAtWin;
	RestartRun();
	const bool bResetAfterWin = !IsRunOver() && HalosCollected == 0 && HiddenRingCount() == 0 && GetRingsRemaining() == Goal;

	UE_LOG(LogTemp, Display, TEXT("[BikeWinTest] LOSE79 lost=%d reset=%d"), bLostAt79 ? 1 : 0, bResetAfterLoss ? 1 : 0);
	UE_LOG(LogTemp, Display, TEXT("[BikeWinTest] WIN collected=%d goal=%d remaining=%d hidden=%d"), WinCollected, Goal, WinRemaining, HiddenAtWin);
	UE_LOG(LogTemp, Display, TEXT("[BikeWinTest] RESULT won=%d held=%d reset=%d"), bWonAtGoal ? 1 : 0, bWinHeld ? 1 : 0, bResetAfterWin ? 1 : 0);
	UE_LOG(LogTemp, Display, TEXT("[BikeWinTest] DONE"));
	FGenericPlatformMisc::RequestExit(false);
}

void ASignatureBikePawn::RunHealthTestInput(float Dt, float& Throttle, float& SteerInput, bool& bBrake, bool& bSkidKey, bool& bPivotKey)
{
	HealthTestTime += Dt;
	Throttle = 0.f; SteerInput = 0.f; bBrake = false; bSkidKey = false; bPivotKey = false;

	// The bike rides south (velocity -Y) for every probe unless a probe overrides it.
	auto ResetToStraight = [this]()
	{
		SetActorLocation(FVector(3600.f, 1200.f, 200.f), false, nullptr, ETeleportType::TeleportPhysics);
		SetActorRotation(FRotator(0.f, -90.f, 0.f));
		SignatureBike::ResetState(State, -90.f);
		bInAir = false; VerticalVel = 0.f; HopOffset = 0.f; State.bAirborne = false;
		bHopScored = false; bAirFromRamp = false;
		SnapToFloor();
		State.HeadingYaw = -90.f;
		State.Velocity = FVector(0.f, -1200.f, 0.f);
		State.Speed = 1200.f;
		bHaloPrevValid = false;
		bIntroActive = false; IntroBlend = 1.f;
	};
	auto ResetForProbe = [this, &ResetToStraight]()
	{
		ResetToStraight();
		Health = FMath::Max(1.f, MaxHealth);
		HealthInvulnLeft = 0.f;
		VehicleStunTime = 0.f;
		TrafficHitCooldown = 0.f;
		bGameOver = false;
		GameOverReason = ESignatureGameOverReason::None;
		BustedMeter = 0.f;
		BustedClearTime = 0.f;
		CopGrillHits = 0;
	};

	switch (HealthTestStage)
	{
	case 0:
		ResetForProbe();
		HealthTestTime = 0.f;
		HealthTestStage = 1;
		break;
	case 1:
		if (HealthTestTime >= 0.05f)
		{
			// Same-direction rear-end (car behind, both heading south): ordinary damage + knockback.
			const FVector V(0.f, -1.f, 0.f);
			const FVector BikeLoc = GetActorLocation();
			const FVector CarPos = FVector(BikeLoc.X, BikeLoc.Y, 0.f) - V * 200.f;
			HealthTestPushDir = V;
			HealthTestCarPos = CarPos;
			const float HealthBefore = Health;
			OnTrafficHit(V, 2500.f, CarPos, 110.f, 210.f, 1.0f);
			const float Damage = HealthBefore - Health;
			const float VelAlong = FVector::DotProduct(State.Velocity, V);
			const float PushOut = FVector::DotProduct(FVector(GetActorLocation().X, GetActorLocation().Y, 0.f) - FVector(BikeLoc.X, BikeLoc.Y, 0.f), V);
			const bool bInvulnHeld = HealthInvulnLeft > 0.f;
			const int32 ReasonAfterFirst = static_cast<int32>(GameOverReason);
			const float HealthAfterFirst = Health;
			OnTrafficHit(V, 2500.f, CarPos, 110.f, 210.f, 1.0f);
			const bool bDupBlocked = FMath::IsNearlyEqual(Health, HealthAfterFirst, 0.01f);
			UE_LOG(LogTemp, Display, TEXT("[BikeHealthTest] HIT health=%.0f damage=%.0f invuln=%d dupBlocked=%d knockedAlong=%.0f pushOut=%.0f airborne=%d stun=%d reason=%d"),
				Health, Damage, bInvulnHeld ? 1 : 0, bDupBlocked ? 1 : 0, VelAlong, PushOut,
				bInAir ? 1 : 0, VehicleStunTime > 0.f ? 1 : 0, ReasonAfterFirst);
			HealthTestTime = 0.f;
			HealthTestStage = 2;
		}
		break;
	case 2:
		if (HealthTestTime >= 1.05f)
		{
			// Bus rear-end wipes the remaining bar -> WRECKED (non-head-on death still exists).
			ResetToStraight();
			Health = 30.f;
			HealthInvulnLeft = 0.f;
			TrafficHitCooldown = 0.f;
			bGameOver = false;
			GameOverReason = ESignatureGameOverReason::None;
			const FVector V(0.f, -1.f, 0.f);
			const FVector Loc = GetActorLocation();
			const FVector CarPos = FVector(Loc.X, Loc.Y, 0.f) - V * (450.f + 26.f - 30.f);
			const float HealthBefore = Health;
			OnTrafficHit(V, 2400.f, CarPos, 107.f, 450.f, 1.65f);
			UE_LOG(LogTemp, Display, TEXT("[BikeHealthTest] WRECKED health=%.0f damage=%.0f gameover=%d reason=%d"),
				Health, HealthBefore - Health, IsGameOver() ? 1 : 0, static_cast<int32>(GameOverReason));
			HealthTestTime = 0.f;
			HealthTestStage = 3;
		}
		break;
	case 3:
		if (HealthTestTime >= 0.15f)
		{
			// Real head-on: an oncoming car's nose vs a bike riding into it (car heading north, bike south).
			ResetForProbe();
			const FVector V(0.f, 1.f, 0.f);
			const FVector Loc = GetActorLocation();
			const FVector CarPos = FVector(Loc.X, Loc.Y, 0.f) - V * 200.f;
			OnTrafficHit(V, 900.f, CarPos, 110.f, 210.f, 1.0f);
			UE_LOG(LogTemp, Display, TEXT("[BikeHealthTest] HEADON kind=car gameover=%d reason=%d health=%.0f"),
				IsGameOver() ? 1 : 0, static_cast<int32>(GameOverReason), Health);
			HealthTestTime = 0.f;
			HealthTestStage = 4;
		}
		break;
	case 4:
		if (HealthTestTime >= 0.15f)
		{
			// Head-on into the police cruiser's nose (front-grill path): same fatal rule, not a BUSTED clip.
			ResetForProbe();
			const FVector V(0.f, 1.f, 0.f);
			const FVector Loc = GetActorLocation();
			const FVector CarPos = FVector(Loc.X, Loc.Y, 0.f) - V * 200.f;
			OnCopGrillClip(V, 900.f, CarPos, 100.f, 270.f);
			UE_LOG(LogTemp, Display, TEXT("[BikeHealthTest] HEADON kind=cop gameover=%d reason=%d hits=%d health=%.0f"),
				IsGameOver() ? 1 : 0, static_cast<int32>(GameOverReason), CopGrillHits, Health);
			HealthTestTime = 0.f;
			HealthTestStage = 5;
		}
		break;
	case 5:
		if (HealthTestTime >= 0.15f)
		{
			// ---- negative probes: each looks like a collision but is NOT a frontal head-on ----
			// a) same-direction rear-end at speed (closing 800 cm/s)
			ResetForProbe();
			{
				const FVector V(0.f, -1.f, 0.f);
				const FVector Loc = GetActorLocation();
				OnTrafficHit(V, 2000.f, FVector(Loc.X, Loc.Y, 0.f) - V * 200.f, 110.f, 210.f, 1.0f);
				UE_LOG(LogTemp, Display, TEXT("[BikeHealthTest] NOHEADON rearEnd gameover=%d reason=%d health=%.0f"),
					IsGameOver() ? 1 : 0, static_cast<int32>(GameOverReason), Health);
			}
			// b) opposing side swipe: riding into oncoming traffic alongside the car (outside the front-face width)
			ResetForProbe();
			{
				const FVector V(0.f, 1.f, 0.f);
				const FVector R(-V.Y, V.X, 0.f);
				const FVector Loc = GetActorLocation();
				const FVector CarPos = FVector(Loc.X, Loc.Y, 0.f) - (V * 200.f + R * 120.f);
				OnTrafficHit(V, 900.f, CarPos, 110.f, 210.f, 1.0f);
				UE_LOG(LogTemp, Display, TEXT("[BikeHealthTest] NOHEADON sideswipeOpposing gameover=%d reason=%d health=%.0f"),
					IsGameOver() ? 1 : 0, static_cast<int32>(GameOverReason), Health);
			}
			// c) T-bone: car nose into the bike's side while the bike crosses perpendicular
			ResetForProbe();
			{
				const FVector V(1.f, 0.f, 0.f);
				const FVector Loc = GetActorLocation();
				OnTrafficHit(V, 900.f, FVector(Loc.X, Loc.Y, 0.f) - V * 200.f, 110.f, 210.f, 1.0f);
				UE_LOG(LogTemp, Display, TEXT("[BikeHealthTest] NOHEADON tbone gameover=%d reason=%d health=%.0f"),
					IsGameOver() ? 1 : 0, static_cast<int32>(GameOverReason), Health);
			}
			// d) low-speed frontal bump (bike 180 cm/s into a 300 cm/s oncoming car)
			ResetForProbe();
			{
				State.Velocity = FVector(0.f, -180.f, 0.f);
				State.Speed = 180.f;
				const FVector V(0.f, 1.f, 0.f);
				const FVector Loc = GetActorLocation();
				OnTrafficHit(V, 300.f, FVector(Loc.X, Loc.Y, 0.f) - V * 200.f, 110.f, 210.f, 1.0f);
				UE_LOG(LogTemp, Display, TEXT("[BikeHealthTest] NOHEADON lowSpeed gameover=%d reason=%d health=%.0f"),
					IsGameOver() ? 1 : 0, static_cast<int32>(GameOverReason), Health);
			}
			// e) corner graze: opposing velocity but the contact is at the bumper corner (lateral 125 > half width 110)
			ResetForProbe();
			{
				const FVector V(0.f, 1.f, 0.f);
				const FVector R(-V.Y, V.X, 0.f);
				const FVector Loc = GetActorLocation();
				const FVector CarPos = FVector(Loc.X, Loc.Y, 0.f) - (V * 200.f + R * 125.f);
				OnTrafficHit(V, 900.f, CarPos, 110.f, 210.f, 1.0f);
				UE_LOG(LogTemp, Display, TEXT("[BikeHealthTest] NOHEADON cornerGraze gameover=%d reason=%d health=%.0f"),
					IsGameOver() ? 1 : 0, static_cast<int32>(GameOverReason), Health);
			}
			UE_LOG(LogTemp, Display, TEXT("[BikeHealthTest] DONE"));
			FGenericPlatformMisc::RequestExit(false);
			HealthTestStage = 6;
		}
		break;
	default:
		break;
	}
}

void ASignatureBikePawn::PlacePropStrikeTest(const FVector& TargetCenter, const FVector& TravelDir, float HeadingOffsetDeg, float Speed, float FloorHintZ)
{
	FVector Dir = TravelDir;
	Dir.Z = 0.f;
	if (!Dir.Normalize())
	{
		Dir = FVector::ForwardVector;
	}
	const float TravelYaw = Dir.Rotation().Yaw;
	const float HeadYaw = FRotator::NormalizeAxis(TravelYaw + HeadingOffsetDeg);
	const FVector HeadFwd = FRotator(0.f, HeadYaw, 0.f).Vector();
	// Put the rear tyre contact 170 cm short of the target so the angled rear slide sweeps through it.
	const FVector RearStart = FVector(TargetCenter.X, TargetCenter.Y, 0.f) - Dir * 170.f;
	const FVector ActorXY = RearStart - FVector(HeadFwd.X, HeadFwd.Y, 0.f) * RearAxleLocalX;
	SetActorLocation(FVector(ActorXY.X, ActorXY.Y, FMath::Max(FloorHintZ, 0.f) + kCapsuleHalfHeight + 150.f), false, nullptr, ETeleportType::TeleportPhysics);
	SetActorRotation(FRotator(0.f, HeadYaw, 0.f));
	SignatureBike::ResetState(State, HeadYaw);
	State.Velocity = Dir * Speed;
	State.Speed = Speed;
	SnapToFloor();
	bInAir = false; VerticalVel = 0.f; HopOffset = 0.f; State.bAirborne = false;
	bHasPrevRearContact = false;
	PrevRearContact = GetRearContactPoint();
	bIntroActive = false; IntroBlend = 1.f;
}

void ASignatureBikePawn::RunPropTestInput(float Dt, float& Throttle, float& SteerInput, bool& bBrake, bool& bSkidKey, bool& bPivotKey)
{
	PropTestStageTime += Dt;
	Throttle = 0.f; SteerInput = 0.f; bBrake = false; bSkidKey = true; bPivotKey = false;

	auto TrackPeak = [this](const FSignatureLoosePropRuntime& R)
	{
		if (R.bLoose)
		{
			PropTestPeakZ = FMath::Max(PropTestPeakZ, R.Center.Z);
			PropTestPeakSpeed = FMath::Max(PropTestPeakSpeed, R.Velocity.Size());
		}
	};
	auto ResetTracking = [this](const FVector& Center)
	{
		PropTestStartZ = Center.Z;
		PropTestStartXY = Center;
		PropTestPeakZ = Center.Z;
		PropTestPeakSpeed = 0.f;
		PropTestLoggedHit = false;
		PropTestStageTime = 0.f;
	};

	if (PropTestStage == 0)
	{
		if (!PropTestPlaced)
		{
			PropTestPlaced = true;
			if (ConeRuntime.Num() < 2)
			{
				UE_LOG(LogTemp, Display, TEXT("[BikePropTest] CONE missing cones=%d"), ConeRuntime.Num());
				PropTestStage = 2;
				return;
			}
			// Find one cone cluster, then pick its two extreme cones so the approach runs straight
			// along the road/parking lane instead of diagonally across the curb.
			const int32 Seed = 0;
			int32 FarIdx = INDEX_NONE;
			float FarSq = 0.f;
			for (int32 j = 0; j < ConeRuntime.Num(); ++j)
			{
				if (j == Seed) { continue; }
				const float DSq = FVector::DistSquared2D(ConeRuntime[j].Center, ConeRuntime[Seed].Center);
				if (DSq <= FMath::Square(600.f) && DSq > FarSq) { FarSq = DSq; FarIdx = j; }
			}
			int32 Target = Seed;
			FVector Dir(1.f, 0.f, 0.f);
			if (FarIdx != INDEX_NONE && FarSq > FMath::Square(100.f))
			{
				float BackSq = 0.f;
				for (int32 j = 0; j < ConeRuntime.Num(); ++j)
				{
					if (j == FarIdx) { continue; }
					const float DSq = FVector::DistSquared2D(ConeRuntime[j].Center, ConeRuntime[FarIdx].Center);
					if (DSq <= FMath::Square(600.f) && DSq > BackSq) { BackSq = DSq; Target = j; }
				}
				Dir = ConeRuntime[FarIdx].Center - ConeRuntime[Target].Center;
			}
			PropTestTarget = Target;
			const FVector TargetCenter = ConeRuntime[PropTestTarget].Center;
			const float FloorHint = ConeRuntime[PropTestTarget].HomeFloorZ;
			PlacePropStrikeTest(TargetCenter, Dir, -24.f, 800.f, FloorHint);
			ResetTracking(TargetCenter);
			const FVector PL = GetActorLocation();
			UE_LOG(LogTemp, Display, TEXT("[BikePropTest] CONE_PLACE target=(%.0f,%.0f,%.0f) dir=(%.2f,%.2f) floor=%.0f actor=(%.0f,%.0f,%.0f) stateSpeed=%.0f"),
				TargetCenter.X, TargetCenter.Y, TargetCenter.Z, Dir.X, Dir.Y, FloorHint, PL.X, PL.Y, PL.Z, State.Speed);
		}
		if (ConeRuntime.IsValidIndex(PropTestTarget))
		{
			TrackPeak(ConeRuntime[PropTestTarget]);
			if (!PropTestLoggedHit && PropTestStageTime >= 0.42f)
			{
				PropTestLoggedHit = true;
				int32 Launched = 0;
				for (const FSignatureLoosePropRuntime& C : ConeRuntime) { if (C.bLoose) { Launched++; } }
				const FSignatureLoosePropRuntime& T = ConeRuntime[PropTestTarget];
				UE_LOG(LogTemp, Display, TEXT("[BikePropTest] CONE target=%d loose=%d launched=%d speed=%.0f up=%.0f peakZ=%.0f z=%.0f skidding=%d stateSpeed=%.0f"),
					PropTestTarget, T.bLoose ? 1 : 0, Launched, T.Velocity.Size(), T.Velocity.Z, PropTestPeakZ, T.Center.Z, State.bSkidding ? 1 : 0, State.Speed);
			}
			if (PropTestStageTime >= 2.20f)
			{
				int32 Launched = 0, Resting = 0;
				for (const FSignatureLoosePropRuntime& C : ConeRuntime)
				{
					if (C.bLoose) { Launched++; if (C.bResting) { Resting++; } }
				}
				const FSignatureLoosePropRuntime& T = ConeRuntime[PropTestTarget];
				UE_LOG(LogTemp, Display, TEXT("[BikePropTest] CONE_END launched=%d resting=%d peakZ=%.0f peakSpeed=%.0f disp=%.0f endZ=%.0f targetRest=%d"),
					Launched, Resting, PropTestPeakZ, PropTestPeakSpeed, FVector::Dist2D(T.Center, PropTestStartXY), T.Center.Z, T.bResting ? 1 : 0);
				PropTestStage = 1;
				PropTestStageTime = 0.f;
				PropTestPlaced = false;
			}
		}
	}
	else if (PropTestStage == 1)
	{
		if (!PropTestPlaced)
		{
			PropTestPlaced = true;
			if (CanRuntime.Num() < 1)
			{
				UE_LOG(LogTemp, Display, TEXT("[BikePropTest] CAN missing (skipping can stage)"));
				UE_LOG(LogTemp, Display, TEXT("[BikePropTest] DONE"));
				FGenericPlatformMisc::RequestExit(false);
				PropTestStage = 2;
				return;
			}
			PropTestTarget = 0;
			const FVector TargetCenter = CanRuntime[PropTestTarget].Center;
			const float FloorHint = CanRuntime[PropTestTarget].HomeFloorZ;
			PropTestScoreBefore = Score;
			PlacePropStrikeTest(TargetCenter, FVector(1.f, 0.f, 0.f), -24.f, 850.f, FloorHint);
			ResetTracking(TargetCenter);
		}
		if (CanRuntime.IsValidIndex(PropTestTarget))
		{
			TrackPeak(CanRuntime[PropTestTarget]);
			if (!PropTestLoggedHit && PropTestStageTime >= 0.42f)
			{
				PropTestLoggedHit = true;
				const FSignatureLoosePropRuntime& T = CanRuntime[PropTestTarget];
				UE_LOG(LogTemp, Display, TEXT("[BikePropTest] CAN loose=%d scored=%d scoreDelta=%d speed=%.0f up=%.0f peakZ=%.0f z=%.0f cans=%d skidding=%d"),
					T.bLoose ? 1 : 0, T.bScored ? 1 : 0, FMath::RoundToInt(Score - PropTestScoreBefore), T.Velocity.Size(), T.Velocity.Z,
					PropTestPeakZ, T.Center.Z, ArizonaCansCollected, State.bSkidding ? 1 : 0);
			}
			if (PropTestStageTime >= 2.20f)
			{
				const FSignatureLoosePropRuntime& T = CanRuntime[PropTestTarget];
				UE_LOG(LogTemp, Display, TEXT("[BikePropTest] CAN_END scoreDelta=%d peakZ=%.0f peakSpeed=%.0f disp=%.0f endZ=%.0f rest=%d cans=%d"),
					FMath::RoundToInt(Score - PropTestScoreBefore), PropTestPeakZ, PropTestPeakSpeed, FVector::Dist2D(T.Center, PropTestStartXY), T.Center.Z, T.bResting ? 1 : 0, ArizonaCansCollected);
				UE_LOG(LogTemp, Display, TEXT("[BikePropTest] DONE"));
				FGenericPlatformMisc::RequestExit(false);
			}
		}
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
			UE_LOG(LogTemp, Display, TEXT("[BikeSelfTest] END phase %d: speed=%.0f yaw=%.1f yawRate=%.1f slip=%.1f lean=%.1f chain=%d air=%d maxHop=%.1f visRot=(P%.1f Y%.1f R%.1f) maxYawRate=%.1f maxSlip=%.1f maxLean=%.1f frontLift=%.2f maxFrontLift=%.2f marks=%d carve=%d"),
				SelfTestPhase, State.Speed, State.HeadingYaw, State.YawRateDeg, State.SlipAngleDeg, State.LeanDeg, State.SkidChain, State.bAirborne ? 1 : 0, SelfTestMaxHop,
				VisRot.Pitch, VisRot.Yaw, VisRot.Roll, SelfTestMaxYawRate, SelfTestMaxSlip, SelfTestMaxLean, FrontSteerLift, SelfTestMaxFrontLift, SkidMarkCount, CarveMarkCount);
		}
		SelfTestPhase = Phase;
		SelfTestMaxYawRate = 0.f;
		SelfTestMaxSlip = 0.f;
		SelfTestMaxLean = 0.f;
		SelfTestMaxHop = 0.f;
		SelfTestMaxFrontLift = 0.f;
		SelfTestLogAccum = 0.f;
		ResetRide();
		if (Phase == 0 || Phase == 1)
		{
			// Tuned for the narrower sandbox lane: at this speed the softened turn radius matches the old path.
			InjectSpeed(950.f);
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
	case 0: Throttle = 0.f; SteerInput = 1.f; bBrake = false; bSkidKey = false; bPivotKey = false; break; // carve on injected speed (fits the sandbox without hitting walls)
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
	SelfTestMaxFrontLift = FMath::Max(SelfTestMaxFrontLift, FrontSteerLift);
	if (SelfTestLogAccum >= 0.4f)
	{
		SelfTestLogAccum = 0.f;
		SelfTestMaxYawRate = FMath::Max(SelfTestMaxYawRate, FMath::Abs(State.YawRateDeg));
		SelfTestMaxSlip = FMath::Max(SelfTestMaxSlip, FMath::Abs(State.SlipAngleDeg));
		SelfTestMaxLean = FMath::Max(SelfTestMaxLean, FMath::Abs(State.LeanDeg));
		UE_LOG(LogTemp, Display, TEXT("[BikeSelfTest] p%d t=%.2f speed=%.0f yaw=%.1f yawRate=%.1f slip=%.1f lean=%.1f skid=%d pivot=%d rev=%d air=%d hop=%.1f chain=%d perfect=%.2f cam(trail=%.1f roll=%.1f fov=%.1f boom=%.0f)"),
			Phase, SelfTestTime, State.Speed, State.HeadingYaw, State.YawRateDeg, State.SlipAngleDeg, State.LeanDeg, State.bSkidding ? 1 : 0, State.bPivoting ? 1 : 0, State.bReversing ? 1 : 0, State.bAirborne ? 1 : 0, HopOffset, State.SkidChain, State.PerfectDriftTime,
			FMath::FindDeltaAngleDegrees(State.HeadingYaw, CamYawWorld), CamRollRight, CamFov, CamBoomDist);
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
		TEXT("Bike  %5.0f cm/s (%4.0f km/h)  yaw %+6.1f deg/s  slip %+5.1f deg  lean %+5.1f deg  pedal %3.0f%%  chain %d%s  %s%s%s%s"),
		State.Speed, State.Speed * 0.036f, State.YawRateDeg, State.SlipAngleDeg, State.LeanDeg, State.PedalMomentum * 100.f, State.SkidChain,
		State.bPerfectDrift ? TEXT(" PERFECT") : TEXT(""),
		State.bSkidding ? TEXT("SKID ") : TEXT("     "),
		State.bReversing ? TEXT("REV ") : TEXT(""),
		State.bPivoting ? TEXT("PIVOT ") : TEXT(""),
		State.bAirborne ? TEXT("AIR") : TEXT("")));
	const float CamLagDeg = FMath::FindDeltaAngleDegrees(State.HeadingYaw, CamYawWorld);
	GEngine->AddOnScreenDebugMessage(kTelemetryKey2, 0.f, FColor::Cyan, FString::Printf(
		TEXT("Cam  trail %+5.1f deg  roll %+4.1f deg  fov %4.1f deg  boom %4.0f cm"),
		CamLagDeg, CamRollRight, CamFov, CamBoomDist));
}

// ============================================================================ lifecycle

void ASignatureBikePawn::BeginPlay()
{
	Super::BeginPlay();
	SetupAssets();
	InitBikePose();
	SetupEffects();
	SetupGameplayActors();
	SetupRingVisuals();
	SpawnLocation = GetActorLocation();
	SpawnYaw = GetActorRotation().Yaw;
	SignatureBike::ResetState(State, SpawnYaw);
	Health = FMath::Max(1.f, MaxHealth);
	LastDamageTaken = 0.f;
	HealthInvulnLeft = 0.f;
	VehicleStunTime = 0.f;
	bLowHealthWarned = false;
	GameOverReason = ESignatureGameOverReason::None;
	bSelfTest = FParse::Param(FCommandLine::Get(), TEXT("BikeSelfTest"));
	bCurbTest = FParse::Param(FCommandLine::Get(), TEXT("BikeCurbTest"));
	bRampTest = FParse::Param(FCommandLine::Get(), TEXT("BikeRampTest"));
	bLookBackTest = FParse::Param(FCommandLine::Get(), TEXT("BikeLookBackTest"));
	bAirTest = FParse::Param(FCommandLine::Get(), TEXT("BikeAirTest"));
	bHaloTest = FParse::Param(FCommandLine::Get(), TEXT("BikeHaloTest"));
	bRingShowcase = FParse::Value(FCommandLine::Get(), TEXT("BikeRingShowcase="), RingShowcaseMode) && !RingShowcaseMode.IsEmpty();
	FParse::Value(FCommandLine::Get(), TEXT("BikeRingShowcaseOrdinal="), RingShowcaseOrdinal);
	bPropTest = FParse::Param(FCommandLine::Get(), TEXT("BikePropTest"));
	bScoreTest = FParse::Param(FCommandLine::Get(), TEXT("BikeScoreTest"));
	bHealthTest = FParse::Param(FCommandLine::Get(), TEXT("BikeHealthTest"));
	bWinTest = FParse::Param(FCommandLine::Get(), TEXT("BikeWinTest"));
	PreviewScreen.Reset();
	PreviewRings = 0;
	FParse::Value(FCommandLine::Get(), TEXT("PreviewScreen="), PreviewScreen);
	FParse::Value(FCommandLine::Get(), TEXT("PreviewRings="), PreviewRings);
	bPreviewApplied = false;
	const bool bHasPreview = !PreviewScreen.IsEmpty() || PreviewRings > 0;
	if (bLookBackTest || bAirTest || bHaloTest || bRingShowcase || bPropTest || bScoreTest || bHealthTest || bWinTest || bHasPreview || FParse::Param(FCommandLine::Get(), TEXT("PoliceTest")))
	{
		bPlayIntroCamera = false;
	}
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
	if (SirenAudio)
	{
		SirenAudio->Stop();
	}
	Super::EndPlay(EndPlayReason);
}


// ============================================================================ kinematic collision motor

bool ASignatureBikePawn::SweepBikeCapsule(const FVector& Start, const FVector& End, FHitResult& OutHit, const TCHAR* QueryTag) const
{
	UWorld* W = GetWorld();
	if (!W || !Capsule)
	{
		return false;
	}
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius(), Capsule->GetScaledCapsuleHalfHeight());
	FCollisionQueryParams Params(FName(QueryTag), false, this);
	return W->SweepSingleByChannel(OutHit, Start, End, FQuat::Identity, ECC_Pawn, Shape, Params);
}

bool ASignatureBikePawn::TryStepUp(const FVector& MoveDelta, float GroundZBefore)
{
	if (bInAir || !Capsule || MoveDelta.SizeSquared2D() < 0.04f)
	{
		return false;
	}
	UWorld* W = GetWorld();
	if (!W)
	{
		return false;
	}
	const float Radius = Capsule->GetScaledCapsuleRadius();
	const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	const float Step = FMath::Max(1.f, MaxStepHeight);
	const FVector Start = GetActorLocation();
	FVector Horiz(MoveDelta.X, MoveDelta.Y, 0.f);
	if (Horiz.SizeSquared() < 0.04f)
	{
		return false;
	}

	// 1. There must be headroom to lift the capsule by the step allowance.
	FHitResult UpHit;
	if (SweepBikeCapsule(Start, Start + FVector(0.f, 0.f, Step + 0.6f), UpHit, TEXT("BikeStepLift")))
	{
		return false;
	}
	const FVector Lifted = Start + FVector(0.f, 0.f, Step + 0.6f);

	// 2. The forward sweep at lifted height must be clear: a wall taller than the step is not climbable.
	FHitResult FwdHit;
	if (SweepBikeCapsule(Lifted, Lifted + Horiz, FwdHit, TEXT("BikeStepForward")))
	{
		return false;
	}
	const FVector ForwardEnd = Lifted + Horiz;

	// 3. Settle onto a walkable surface within the step allowance.
	FHitResult DownHit;
	const FVector DownEnd = ForwardEnd - FVector(0.f, 0.f, Step + 2.0f);
	if (!SweepBikeCapsule(ForwardEnd, DownEnd, DownHit, TEXT("BikeStepDown")))
	{
		return false;
	}
	if (DownHit.bStartPenetrating || DownHit.ImpactNormal.Z < 0.65f)
	{
		return false;
	}
	const float FloorZ = DownHit.ImpactPoint.Z;
	const float Rise = FloorZ - GroundZBefore;
	if (Rise < 0.35f || Rise > Step + 0.3f)
	{
		return false;
	}

	const FVector NewLoc(ForwardEnd.X, ForwardEnd.Y, FloorZ + HalfHeight + 0.2f);
	SetActorLocation(NewLoc, false, nullptr, ETeleportType::TeleportPhysics);

	// Climbing a lip costs a little speed and reads as a small bump, never a crash.
	const float Scrub = FMath::Clamp(CurbSpeedScrub, 0.8f, 1.f);
	State.Velocity *= Scrub;
	State.Speed *= Scrub;
	bSkidMarkHasPrev = false;
	bCarveMarkHasPrev = false;
	ShakeTrauma = FMath::Min(1.f, ShakeTrauma + 0.025f);
	CurbStepCount++;
	{
		FVector PuffAt = NewLoc - FVector(0.f, 0.f, HalfHeight - 4.f);
		PuffAt -= Horiz.GetSafeNormal() * Radius;
		SpawnDustPuff(PuffAt, -Horiz.GetSafeNormal() * 35.f, 0.55f, DustColor);
	}
	PlayOneShot(TireThumpSound, TireThumpVolume * 0.45f, 1.12f);
	return true;
}

void ASignatureBikePawn::ResolveWallContact(const FVector& InNormal, float Into, float SpeedBefore, const FVector& ImpactPoint, bool bNewSurface)
{
	FVector Normal = InNormal;
	Normal.Z = 0.f;
	if (!Normal.Normalize())
	{
		return;
	}
	FVector Vel2D(State.Velocity.X, State.Velocity.Y, 0.f);
	const float Closing = FMath::Max(0.f, Into);
	const float Severity = FMath::Clamp(Closing / FMath::Max(WallHardHitSpeed, 1.f), 0.f, 2.f);

	// Remove only the velocity going into the wall (+ a 2% kiss of rebound); keep the tangent.
	const float IntoSigned = FVector::DotProduct(Vel2D, Normal); // negative when moving into the wall
	Vel2D -= Normal * FMath::Min(0.f, IntoSigned) * 1.02f;
	const float LossFrac = FMath::Clamp(WallImpactFriction * Severity + (Closing > 20.f ? 0.003f : 0.f), 0.f, 0.16f);
	Vel2D *= (1.f - LossFrac);
	Vel2D.Z = 0.f;

	// Glance off: ease the heading toward the direction the bike can actually travel.
	float NewYaw = State.HeadingYaw;
	if (Vel2D.SizeSquared2D() > 60.f * 60.f)
	{
		const float SlideYaw = Vel2D.Rotation().Yaw;
		const float Delta = FMath::FindDeltaAngleDegrees(State.HeadingYaw, SlideYaw);
		const float Align = (Closing < WallGrazeSpeed) ? 0.65f : 0.35f;
		NewYaw = State.HeadingYaw + FMath::Clamp(Delta * Align, -30.f, 30.f);
	}
	SignatureBike::SyncAfterCollision(State, NewYaw, Vel2D);
	State.YawRateDeg *= 0.7f;
	WallContactAge = 0.f;

	const bool bHard = Closing >= WallHardHitSpeed && SpeedBefore > WallHardHitSpeed * 0.8f;
	const bool bAudible = Closing >= WallGrazeSpeed;
	FVector PuffAt = ImpactPoint + Normal * 6.f;
	PuffAt.Z = FMath::Max(PuffAt.Z, GetActorLocation().Z - Capsule->GetScaledCapsuleHalfHeight() + 4.f);

	if (bNewSurface)
	{
		LastWallImpactSpeed = Closing;
		if (Closing > 25.f)
		{
			WallHitCount++;
		}
		if (bAudible)
		{
			// Graded feedback: a bump gets a small tick, a hard hit gets the full thump/shake/popup.
			const float Norm = FMath::Clamp(Closing / FMath::Max(WallHardHitSpeed, 1.f), 0.2f, 2.2f);
			ShakeTrauma = FMath::Min(1.f, ShakeTrauma + ShakeCollisionScale * FMath::Clamp(Closing / FMath::Max(Tuning.MaxSpeed * 0.45f, 1.f), 0.08f, 1.35f));
			// graded body impact: a light graze is a soft nudge, a hard wall hit lands with the full thud
			PlayOneShot(ImpactThudSound, ImpactVolume * FMath::Clamp(0.32f + 0.30f * Norm, 0.30f, 0.88f),
				FMath::Clamp(0.96f - 0.085f * Norm, 0.70f, 0.96f));
			DuckMusic(FMath::Clamp(0.08f + 0.10f * Norm, 0.08f, 0.26f), bHard ? 0.28f : 0.18f);
			const int32 Puffs = bHard ? 5 : 2;
			const FVector Bounce = -Normal * (60.f + 90.f * Norm);
			for (int32 i = 0; i < Puffs; ++i)
			{
				SpawnDustPuff(PuffAt + FVector(FMath::FRandRange(-8.f, 8.f), FMath::FRandRange(-8.f, 8.f), 0.f), Bounce, bHard ? 1.05f : 0.7f, DustColor);
			}
			bSkidMarkHasPrev = false;
			bCarveMarkHasPrev = false;
			if (bHard)
			{
				SignatureBike::CancelManeuvers(State, Tuning);
				PendingDriftPoints = 0.f;
				BreakStreak();
				if (bShowDriftPopups && WallFxCooldown <= 0.f)
				{
					PushHudPopup(TEXT("CRASH!"), FLinearColor(1.f, 0.55f, 0.4f, 1.f), 0.8f);
					WallFxCooldown = 0.8f;
				}
			}
		}
	}
	else if (Closing > 25.f && WallRubCooldown <= 0.f)
	{
		// Sustained contact: a small scrape tick and a puff, not another crash every frame.
		WallRubCooldown = 0.13f;
		ShakeTrauma = FMath::Min(1.f, ShakeTrauma + 0.012f + 0.02f * FMath::Min(Severity, 1.f));
		SpawnDustPuff(PuffAt + FVector(FMath::FRandRange(-6.f, 6.f), FMath::FRandRange(-6.f, 6.f), 0.f), -Normal * 35.f, 0.55f, DustColor);
		PlayOneShot(TireThumpSound, TireThumpVolume * 0.26f, 1.24f);
	}
}

void ASignatureBikePawn::MoveGrounded(float Dt)
{
	UWorld* W = GetWorld();
	if (!W)
	{
		AddActorWorldOffset(State.Velocity * Dt, true, nullptr);
		return;
	}
	if (Capsule)
	{
		Capsule->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	}

	const float HalfHeight = kCapsuleHalfHeight;
	const float Speed2D = State.Velocity.Size2D();
	const float Travel = Speed2D * Dt;
	const int32 NumSub = FMath::Clamp(FMath::CeilToInt(Travel / 7.f), 1, 10);
	const float SubDt = Dt / static_cast<float>(NumSub);
	bool bTouchedWallThisFrame = false;

	for (int32 Sub = 0; Sub < NumSub; ++Sub)
	{
		FVector Move = State.Velocity * SubDt;
		int32 Slide = 0;
		while (Slide < 3 && !Move.IsNearlyZero(0.001f))
		{
			FHitResult Hit;
			AddActorWorldOffset(Move, true, &Hit);
			if (!Hit.bBlockingHit)
			{
				break;
			}

			const FVector N = Hit.ImpactNormal;
			if (N.Z > 0.6f)
			{
				if (N.Z < 0.9995f)
				{
					// Grounded on a slope (intersection corner wedges, construction ramps / kickers): the capsule clips
					// the rising surface on the first contact, so project the remaining move along the slope and keep
					// the bike's speed instead of stopping dead on the incline.
					LastGroundNormal = N;
					const float Remaining = FMath::Clamp(1.f - Hit.Time, 0.f, 1.f);
					const FVector Along = Move - N * FVector::DotProduct(Move, N);
					Move = Along * Remaining;
					if (Move.IsNearlyZero(0.01f))
					{
						break;
					}
					++Slide;
					continue;
				}
				break;
			}
			if (N.Z < -0.6f)
			{
				// Ceiling: stop rising, keep sliding horizontally.
				FVector Horiz(Move.X, Move.Y, 0.f);
				Move = Horiz;
				if (Move.IsNearlyZero(0.01f))
				{
					break;
				}
				++Slide;
				continue;
			}

			bTouchedWallThisFrame = true;
			const float GroundZNow = GetActorLocation().Z - HalfHeight;
			if (TryStepUp(Move, GroundZNow))
			{
				break; // the curb/ramp lip was consumed; next substep continues normally
			}

			FVector N2D(N.X, N.Y, 0.f);
			if (!N2D.Normalize())
			{
				break;
			}
			const FVector VelBefore2D(State.Velocity.X, State.Velocity.Y, 0.f);
			const float Closing = FMath::Max(0.f, -FVector::DotProduct(VelBefore2D, N2D));
			const float SpeedBefore = State.Velocity.Size2D();
			const float Remaining = FMath::Clamp(1.f - Hit.Time, 0.f, 1.f);
			if (Closing >= WallHardHitSpeed && WallContactAge > 0.10f)
			{
				const AActor* HitActor = Hit.GetActor();
				UE_LOG(LogTemp, Display, TEXT("[BikeCrash] loc=%s closing=%.0f speed=%.0f actor=%s barrier=%d"),
					*GetActorLocation().ToString(), Closing, SpeedBefore,
					HitActor ? *HitActor->GetName() : TEXT("none"),
					(HitActor && HitActor->ActorHasTag(FName(TEXT("CollisionBarrier")))) ? 1 : 0);
			}
			ResolveWallContact(N2D, Closing, SpeedBefore, Hit.ImpactPoint, WallContactAge > 0.10f);

			// Continue the rest of this substep along the wall with the projected velocity.
			Move = FVector(State.Velocity.X, State.Velocity.Y, 0.f) * (SubDt * Remaining);
			++Slide;
			if (Move.SizeSquared() < 0.01f)
			{
				break;
			}
		}
	}

	if (!bTouchedWallThisFrame)
	{
		WallContactAge += Dt;
	}
}

bool ASignatureBikePawn::MoveAirborne(float Dt)
{
	UWorld* W = GetWorld();
	if (!W)
	{
		VerticalVel = FMath::Max(VerticalVel - Tuning.HopGravity * Dt, -AirMaxFallSpeed);
		AddActorWorldOffset(State.Velocity * Dt + FVector(0.f, 0.f, VerticalVel * Dt), true, nullptr);
		return false;
	}
	if (Capsule)
	{
		Capsule->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	}
	// Symplectic step: gravity acts before the position update.
	VerticalVel = FMath::Max(VerticalVel - Tuning.HopGravity * Dt, -FMath::Max(AirMaxFallSpeed, 100.f));
	const float Speed3D = FVector(State.Velocity.X, State.Velocity.Y, VerticalVel).Size();
	const int32 NumSub = FMath::Clamp(FMath::CeilToInt(Speed3D * Dt / 6.f), 1, 14);
	const float SubDt = Dt / static_cast<float>(NumSub);
	bool bTouchedWall = false;
	bool bLanded = false;

	for (int32 Sub = 0; Sub < NumSub && !bLanded; ++Sub)
	{
		FVector Move(State.Velocity.X * SubDt, State.Velocity.Y * SubDt, VerticalVel * SubDt);
		int32 Slide = 0;
		while (Slide < 4 && !Move.IsNearlyZero(0.001f))
		{
			FHitResult Hit;
			AddActorWorldOffset(Move, true, &Hit);
			if (!Hit.bBlockingHit)
			{
				break;
			}
			const FVector N = Hit.ImpactNormal;
			const float Remaining = FMath::Clamp(1.f - Hit.Time, 0.f, 1.f);

			if (N.Z > 0.6f)
			{
				// Walkable surface. If the bike is descending into it, land; if still rising into a slope,
				// slide the velocity along the slope instead of sticking.
				if (VerticalVel <= 0.f)
				{
					const float ImpactSpeed = -VerticalVel;
					VerticalVel = 0.f;
					HopOffset = 0.f;
					bLanded = true;
					LastGroundNormal = N;
					LandOnSurface(N, ImpactSpeed);
					break;
				}
				FVector V3(State.Velocity.X, State.Velocity.Y, VerticalVel);
				const float Vn = FVector::DotProduct(V3, N);
				if (Vn < 0.f)
				{
					V3 -= N * Vn;
					State.Velocity.X = V3.X;
					State.Velocity.Y = V3.Y;
					VerticalVel = V3.Z;
				}
				Move = (Move - N * FVector::DotProduct(Move, N)) * Remaining;
				++Slide;
				if (Move.IsNearlyZero(0.01f))
				{
					break;
				}
				continue;
			}
			if (N.Z < -0.6f)
			{
				// Ceiling: kill the upward component, keep sliding horizontally.
				VerticalVel = FMath::Min(VerticalVel, 0.f);
				const FVector Along = (Move - N * FVector::DotProduct(Move, N)) * Remaining;
				Move = Along;
				++Slide;
				if (Move.IsNearlyZero(0.01f))
				{
					break;
				}
				continue;
			}

			// Side wall: same slide/impact feedback as grounded, but no step-up while airborne.
			bTouchedWall = true;
			FVector N2D(N.X, N.Y, 0.f);
			if (!N2D.Normalize())
			{
				break;
			}
			const FVector VelBefore2D(State.Velocity.X, State.Velocity.Y, 0.f);
			const float Closing = FMath::Max(0.f, -FVector::DotProduct(VelBefore2D, N2D));
			const float SpeedBefore = State.Velocity.Size2D();
			if (Closing >= WallHardHitSpeed && WallContactAge > 0.10f)
			{
				const AActor* HitActor = Hit.GetActor();
				UE_LOG(LogTemp, Display, TEXT("[BikeCrash] loc=%s closing=%.0f speed=%.0f actor=%s barrier=%d"),
					*GetActorLocation().ToString(), Closing, SpeedBefore,
					HitActor ? *HitActor->GetName() : TEXT("none"),
					(HitActor && HitActor->ActorHasTag(FName(TEXT("CollisionBarrier")))) ? 1 : 0);
			}
			ResolveWallContact(N2D, Closing, SpeedBefore, Hit.ImpactPoint, WallContactAge > 0.10f);
			Move = FVector(State.Velocity.X, State.Velocity.Y, 0.f) * (SubDt * Remaining) + FVector(0.f, 0.f, Move.Z * Remaining);
			++Slide;
			if (Move.SizeSquared() < 0.01f)
			{
				break;
			}
		}
	}

	if (!bTouchedWall)
	{
		WallContactAge += Dt;
	}
	if (!bLanded)
	{
		HopAirTime += Dt;
		HopOffset = FMath::Max(0.f, GetActorLocation().Z - AirStartZ);
		LastAirApex = FMath::Max(LastAirApex, HopOffset);
	}
	State.bAirborne = bInAir;
	return bLanded;
}

void ASignatureBikePawn::UpdateGroundedSupport(float Dt)
{
	if (bInAir || !Capsule)
	{
		return;
	}
	UWorld* W = GetWorld();
	if (!W)
	{
		return;
	}
	const float HalfHeight = kCapsuleHalfHeight;
	const FVector Loc = GetActorLocation();
	const float GroundZ = Loc.Z - HalfHeight;
	const float Rise = FMath::Max(0.5f, GroundFollowRise);
	const float Drop = FMath::Max(4.f, GroundFollowDrop);
	FHitResult FloorHit;
	const FVector Start = Loc + FVector(0.f, 0.f, Rise);
	const FVector End = Loc - FVector(0.f, 0.f, Drop);
	if (!SweepBikeCapsule(Start, End, FloorHit, TEXT("BikeGroundSweep")))
	{
		// The surface dropped away (ramp/deck edge, kicker lip): become truly airborne and carry
		// whatever upward speed the ramp slope had given the bike. Landing banks it as HOP / RAMP AIR.
		EnterAir(0.f, true, true);
		return;
	}
	if (FloorHit.bStartPenetrating || FloorHit.ImpactNormal.Z < 0.6f)
	{
		return;
	}
	LastGroundNormal = FloorHit.ImpactNormal;
	const float FloorZ = FloorHit.ImpactPoint.Z;
	const float FloorRise = FloorZ - GroundZ;
	// Small rises are ramps/slopes. A real step is handled by TryStepUp so we never teleport up a curb/wall.
	if (FloorRise > Rise + 0.6f || FloorRise < -Drop - 1.f)
	{
		return;
	}
	const float TargetZ = FloorZ + HalfHeight + 0.2f;
	const float DeltaZ = TargetZ - Loc.Z;
	if (FMath::Abs(DeltaZ) <= 0.2f)
	{
		return;
	}
	if (FMath::Abs(DeltaZ) > 1.5f)
	{
		bSkidMarkHasPrev = false;
		bCarveMarkHasPrev = false;
	}
	if (DeltaZ < -3.f)
	{
		ShakeTrauma = FMath::Min(1.f, ShakeTrauma + 0.015f);
	}
	const float Response = (DeltaZ > 0.f) ? 30.f : 22.f;
	const float NewZ = FMath::FInterpTo(Loc.Z, TargetZ, Dt, Response);
	SetActorLocation(FVector(Loc.X, Loc.Y, NewZ), false, nullptr, ETeleportType::TeleportPhysics);
}

void ASignatureBikePawn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// Web start gate: hold the rider on the front hero pose until the title card is signed.
	if (const UWorld* GateWorld = GetWorld())
	{
		if (const ASignatureGameMode* GM = Cast<ASignatureGameMode>(GateWorld->GetAuthGameMode()))
		{
			if (!GM->IsRideStarted())
			{
				return;
			}
		}
	}
	const float Dt = FMath::Clamp(DeltaSeconds, 0.f, 0.05f);
	if (!bPreviewApplied && (!PreviewScreen.IsEmpty() || PreviewRings > 0) && RunTime >= 0.35f)
	{
		bPreviewApplied = true;
		ApplyPreviewState();
	}
	TrafficHitCooldown = FMath::Max(0.f, TrafficHitCooldown - Dt);
	WallFxCooldown = FMath::Max(0.f, WallFxCooldown - Dt);
	WallRubCooldown = FMath::Max(0.f, WallRubCooldown - Dt);
	HealthInvulnLeft = FMath::Max(0.f, HealthInvulnLeft - Dt);
	VehicleStunTime = FMath::Max(0.f, VehicleStunTime - Dt);
	if (!IsRunOver())
	{
		RunTime += Dt;
	}
	UpdateAdrenalineRush(Dt);
	UpdateScoring(Dt);
	APlayerController* PC = Cast<APlayerController>(GetController());

	float Throttle = 0.f;
	float SteerInput = 0.f;
	bool bBrake = false;
	bool bSkidKey = false;
	bool bPivotKey = false;
	bool bResetKey = false;
	bool bTelemetryKey = false;
	bool bLookBackInput = false;

	if (bAirTest)
	{
		RunAirTestInput(Dt, Throttle, SteerInput, bBrake, bSkidKey, bPivotKey);
	}
	else if (bScoreTest)
	{
		RunScoreTestInput(Dt, Throttle, SteerInput, bBrake, bSkidKey, bPivotKey);
	}
	else if (bWinTest)
	{
		RunWinTestInput(Dt, Throttle, SteerInput, bBrake, bSkidKey, bPivotKey);
	}
	else if (bHealthTest)
	{
		RunHealthTestInput(Dt, Throttle, SteerInput, bBrake, bSkidKey, bPivotKey);
	}
	else if (bHaloTest)
	{
		RunHaloTestInput(Dt, Throttle, SteerInput, bBrake, bSkidKey, bPivotKey);
	}
	else if (bRingShowcase)
	{
		RunRingShowcase(Dt, Throttle, SteerInput, bBrake, bSkidKey, bPivotKey);
	}
	else if (bPropTest)
	{
		RunPropTestInput(Dt, Throttle, SteerInput, bBrake, bSkidKey, bPivotKey);
	}
	else if (bCurbTest)
	{
		RunCurbTestInput(Dt, Throttle, SteerInput, bBrake, bSkidKey, bPivotKey);
	}
	else if (bRampTest)
	{
		RunRampTestInput(Dt, Throttle, SteerInput, bBrake, bSkidKey, bPivotKey);
	}
	else if (bSelfTest)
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
		// Q: hold to look back over the rider; C camera toggle stays unbound.
		bPivotKey = false;
		bLookBackInput = PC->IsInputKeyDown(EKeys::Q);
		bResetKey = PC->IsInputKeyDown(EKeys::R);
		bTelemetryKey = PC->IsInputKeyDown(EKeys::T);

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

		// ---- mobile layer: auto-pedal + merged virtual controls. Keyboard input above still wins for hybrid devices;
		// scripted / automation input never reaches this branch.
		if (ASignaturePlayerController* SPC = Cast<ASignaturePlayerController>(PC))
		{
			if (SPC->IsTouchUiActive())
			{
				const FSignatureVirtualInput& V = SPC->GetVirtualInput();
				if (V.bBrake)
				{
					bBrake = true;
					Throttle = 0.f;
				}
				else if (!bS)
				{
					// Auto-pedal: a touch player is always pedalling unless they hold BRAKE.
					Throttle = 1.f;
				}
				if (FMath::Abs(SteerInput) < 0.01f)
				{
					SteerInput = V.Steer; // tilt roll when live, otherwise the left-thumb rocker
				}
				if (V.bSkid)
				{
					bSkidKey = true;
				}
				if (V.bLookBack)
				{
					bLookBackInput = true;
				}
				if (V.HopSerial != LastTouchHopSerial)
				{
					LastTouchHopSerial = V.HopSerial;
					if (!bInAir && !IsRunOver() && VehicleStunTime <= 0.f)
					{
						DoHop();
					}
				}
			}
		}
	}

	if (bLookBackTest)
	{
		// -BikeLookBackTest: hold Q from 0.35 s to 1.55 s, then release and verify the camera
		// swings behind the bike and settles forward again (logs are read by run_bike_tests.sh).
		LookBackTestTime += Dt;
		Throttle = 0.35f;
		SteerInput = 0.f;
		bBrake = false;
		bSkidKey = false;
		bPivotKey = false;
		bLookBackInput = (LookBackTestTime >= 0.35f && LookBackTestTime <= 1.55f);
		if (bIntroActive)
		{
			bIntroActive = false;
		}
	}
	// Q look-back input applies in scripted/test input modes too (so captures can peek back).
	if (!bLookBackInput && PC && PC->IsInputKeyDown(EKeys::Q))
	{
		bLookBackInput = true;
	}
	bLookBackHeld = bLookBackInput;

	// A win or game over locks the drivetrain: coast/brake to a stop, ignore throttle/steer/skid.
	// The PC branch above still handles R -> ResetRide(), which starts a fresh run from either end state.
	if (IsRunOver())
	{
		Throttle = 0.f;
		SteerInput = 0.f;
		bSkidKey = false;
		bPivotKey = false;
		bBrake = FMath::Abs(State.Speed) > 20.f;
	}
	else if (VehicleStunTime > 0.f)
	{
		// brief stun after a vehicle impact: let the knockback read before the rider regains control
		Throttle = 0.f;
		SteerInput = 0.f;
		bBrake = false;
		bSkidKey = false;
		bPivotKey = false;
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

	// Airborne state is owned by the real world-space collision motor below; the handling model
	// only needs to know whether grip/skid are suspended this step.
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
		// Keep the white speed-line flash for PERFECT or chained exits only; an ordinary drift exit earns none.
		if (State.bPerfectExitFired)
		{
			SpeedLineBurst = FMath::Max(SpeedLineBurst, 0.6f);
		}
		else if (State.SkidChain >= 2)
		{
			SpeedLineBurst = FMath::Max(SpeedLineBurst, 0.38f);
		}
		PlayOneShot(ExitWhooshSound,
			ExitWhooshVolume * FMath::Clamp(0.85f + 0.15f * (BoostScale - 1.f), 0.85f, 1.25f) * (State.bPerfectExitFired ? 1.08f : 1.f),
			0.96f + 0.04f * (BoostScale - 1.f) + (State.bPerfectExitFired ? 0.04f : 0.f));
		if (State.bPerfectExitFired)
		{
			// small golden bloom on a PERFECT exit; halo pickups use the full chime at normal pitch
			PlayOneShot(HaloChimeSound, HaloChimeVolume * 0.34f, 1.19f);
			DuckMusic(0.10f, 0.18f);
			SpawnRearDustBurst(PerfectDustCount, 1.35f, PerfectDustColor, 0.24f);
		}
		else if (State.SkidChain >= 2)
		{
			PlayOneShot(HaloChimeSound, HaloChimeVolume * 0.20f, 1.12f);
		}
		else
		{
			SpawnRearDustBurst(ExitDustCount, 1.15f, ExitDustColor, 0.18f);
		}
		// bank the drift points through the shared combo multiplier: raw + PERFECT bonus, then
		// extra combo steps for chains / PERFECT exits so the next action is worth more.
		const bool bPerfectExit = State.bPerfectExitFired;
		const int32 DriftChain = State.SkidChain;
		const float BasePts = PendingDriftPoints + (bPerfectExit ? PerfectDriftBonus : 0.f);
		const int32 ComboGain = 1 + (DriftChain >= 2 ? 1 : 0) + (bPerfectExit ? 1 : 0);
		const float Bank = AwardPoints(BasePts, ComboGain);
		PendingDriftPoints = 0.f;
		if (bShowDriftPopups && Bank >= 10.f)
		{
			FString Msg;
			FLinearColor Col(0.92f, 0.94f, 0.96f, 1.f);
			if (bPerfectExit)
			{
				Msg = DriftChain >= 2 ? FString::Printf(TEXT("PERFECT DRIFT x%d  +%d"), DriftChain, FMath::RoundToInt(Bank)) : FString::Printf(TEXT("PERFECT DRIFT  +%d"), FMath::RoundToInt(Bank));
				Col = FLinearColor(1.f, 0.86f, 0.35f, 1.f);
			}
			else if (DriftChain >= 2)
			{
				Msg = FString::Printf(TEXT("CHAIN x%d  +%d"), DriftChain, FMath::RoundToInt(Bank));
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

	// ---------------- face the heading, then move with true vertical collision + ground support
	SetActorRotation(FRotator(0.f, State.HeadingYaw, 0.f));
	if (bInAir)
	{
		const bool bLanded = MoveAirborne(Dt);
		State.bAirborne = bInAir;
		if (bLanded)
		{
			UpdateGroundedSupport(Dt);
		}
	}
	else
	{
		MoveGrounded(Dt);
		UpdateGroundedSupport(Dt);
		State.bAirborne = bInAir;
	}

	// ---------------- golden loops + pickups & pothole hazards
	UpdateHalos(Dt);
	UpdateRingVisuals(Dt);
	UpdateHaloBursts(Dt);
	UpdateGameplayPickups(Dt);

	// one-time teaching beat once the intro camera hands over to the chase view
	if (!bShownLoopHint && !bIntroActive && IntroBlend >= 0.999f)
	{
		bShownLoopHint = true;
		PushHudPopup(TEXT("LINK 3 RINGS IN A ROW  =  OVERDRIVE!"), FLinearColor(1.f, 0.86f, 0.35f, 1.f), 0.86f, 4.5f);
	}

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
