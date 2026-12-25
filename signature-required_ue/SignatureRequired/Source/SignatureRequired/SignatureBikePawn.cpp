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
#include "SignatureGameMode.h"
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
	constexpr int32 kTelemetryKey2 = 0x5A1F;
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
	CanRuntime.Reset();
	Potholes.Reset();
	PotholeCooldowns.Reset();
	Halos.Reset();
	HaloRespawnTimers.Reset();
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
				CanPickups.Add(A);
				CanRespawnTimers.Add(0.f);
				FSignatureCanRuntime R;
				R.HomeLoc = A->GetActorLocation();
				R.HomeRot = A->GetActorRotation();
				R.HomeFloorZ = 0.f;
				if (UWorld* FloorWorld = GetWorld())
				{
					FHitResult FloorHit;
					FCollisionQueryParams FloorParams(SCENE_QUERY_STAT(BikeCanHomeFloor), false, A);
					if (FloorWorld->LineTraceSingleByChannel(FloorHit, R.HomeLoc + FVector(0.f, 0.f, 30.f),
						R.HomeLoc - FVector(0.f, 0.f, 300.f), ECC_WorldStatic, FloorParams))
					{
						R.HomeFloorZ = FloorHit.ImpactPoint.Z;
					}
				}
				R.HeightAboveFloor = FMath::Max(1.f, R.HomeLoc.Z - R.HomeFloorZ);
				CanRuntime.Add(R);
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
				HaloRespawnTimers.Add(0.f);
			}
		}
	}
	UE_LOG(LogTemp, Display, TEXT("[SignatureBikePawn] gameplay actors: cans=%d potholes=%d halos=%d"), CanPickups.Num(), Potholes.Num(), Halos.Num());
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
	// being clipped always puts the wheels back on the ground and kills any live skid / pivot
	bInAir = false;
	HopOffset = 0.f;
	VerticalVel = 0.f;
	bHopScored = false;
	HopAirTime = 0.f;
	State.bAirborne = false;
	SignatureBike::CancelManeuvers(State, Tuning);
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
	bSkidMarkHasPrev = false;
	bCarveMarkHasPrev = false;
	// No text popup for traffic hits: the shove, thud/dust and the visible drop in the speed bar are the feedback.
}

void ASignatureBikePawn::StepLooseCan(AActor* Can, FSignatureCanRuntime& R, float Dt)
{
	if (!Can || R.bResting || Dt <= 0.f)
	{
		return;
	}
	UWorld* W = GetWorld();
	R.Age += Dt;
	const FVector Pos0 = Can->GetActorLocation();
	FVector Pos = Pos0;

	// ---- horizontal travel; bounce off walls / kerbs / barriers with a soft reflection
	const FVector Delta2D(R.Velocity.X * Dt, R.Velocity.Y * Dt, 0.f);
	if (!Delta2D.IsNearlyZero(0.01f))
	{
		bool bHitWall = false;
		if (W)
		{
			FHitResult Hit;
			FCollisionQueryParams Q(SCENE_QUERY_STAT(BikeCanWall), false, Can);
			bHitWall = W->SweepSingleByChannel(Hit, Pos, Pos + Delta2D, FQuat::Identity, ECC_WorldStatic,
				FCollisionShape::MakeSphere(11.f), Q);
			if (bHitWall)
			{
				const FVector N = Hit.ImpactNormal;
				Pos = Hit.Location + N * 12.f;
				FVector V2D(R.Velocity.X, R.Velocity.Y, 0.f);
				const float Vn = FVector::DotProduct(V2D, N);
				if (Vn < 0.f)
				{
					V2D -= N * Vn * 1.35f;
				}
				V2D *= 0.72f;
				R.Velocity.X = V2D.X;
				R.Velocity.Y = V2D.Y;
				R.SpinRateDeg *= 0.75f;
			}
		}
		if (!bHitWall)
		{
			Pos += Delta2D;
		}
	}

	// ---- gravity + floor
	R.Velocity.Z -= FMath::Max(CanGravity, 0.f) * Dt;
	Pos.Z += R.Velocity.Z * Dt;
	float FloorZ = R.HomeFloorZ;
	if (W)
	{
		FHitResult FloorHit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(BikeCanFloor), false, Can);
		if (W->LineTraceSingleByChannel(FloorHit, FVector(Pos.X, Pos.Y, Pos.Z + 40.f),
			FVector(Pos.X, Pos.Y, Pos.Z - 300.f), ECC_WorldStatic, Q))
		{
			FloorZ = FloorHit.ImpactPoint.Z;
		}
	}
	const float RestZ = FloorZ + R.HeightAboveFloor;
	bool bGrounded = false;
	if (Pos.Z <= RestZ)
	{
		Pos.Z = RestZ;
		bGrounded = true;
		if (R.Velocity.Z < -140.f && R.Age < 2.5f)
		{
			// first bounces: lose energy and kick back up a little
			R.Velocity.Z = -R.Velocity.Z * FMath::Clamp(CanBounceRestitution, 0.f, 0.8f);
			R.Velocity.X *= 0.72f;
			R.Velocity.Y *= 0.72f;
			R.SpinRateDeg *= 0.72f;
		}
		else
		{
			R.Velocity.Z = 0.f;
			const float HMag = FVector(R.Velocity.X, R.Velocity.Y, 0.f).Size2D();
			const float NewMag = FMath::Max(0.f, HMag - FMath::Max(CanGroundFriction, 0.f) * Dt);
			if (HMag > 1.f)
			{
				const float K = NewMag / HMag;
				R.Velocity.X *= K;
				R.Velocity.Y *= K;
			}
			else
			{
				R.Velocity.X = 0.f;
				R.Velocity.Y = 0.f;
			}
			if (NewMag < 25.f)
			{
				R.bResting = true;
				R.Velocity = FVector::ZeroVector;
				R.SpinRateDeg = 0.f;
			}
		}
	}

	// ---- tumble in the air, ease upright when it slows on the ground
	FRotator Rot = Can->GetActorRotation();
	if (R.SpinRateDeg > 0.5f && !R.bResting)
	{
		const float GroundSpeed = FVector(R.Velocity.X, R.Velocity.Y, 0.f).Size2D();
		if (bGrounded && R.Age > 0.35f && GroundSpeed < 260.f)
		{
			R.SpinRateDeg = FMath::FInterpTo(R.SpinRateDeg, 0.f, Dt, 10.f);
			Rot = FMath::RInterpTo(Rot, FRotator(0.f, Rot.Yaw, 0.f), Dt, 7.f);
		}
		else
		{
			const FQuat Dq(R.SpinAxis, FMath::DegreesToRadians(R.SpinRateDeg * Dt));
			Rot = (Dq * Rot.Quaternion()).Rotator();
		}
	}
	Can->SetActorLocationAndRotation(Pos, Rot, false, nullptr, ETeleportType::TeleportPhysics);
}

void ASignatureBikePawn::UpdateGameplayPickups(float Dt)
{
	const FVector BikeLoc = GetActorLocation();

	// ---- Arizona cans: only a rear-wheel strike during a skid scores; launch power/distance scale with hit quality.
	// A non-skid roll-over just nudges the can aside (no score), so rolling over cans is no longer a pickup.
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

		for (int32 i = 0; i < CanPickups.Num(); ++i)
		{
			AActor* A = CanPickups[i];
			if (!A || !CanRuntime.IsValidIndex(i))
			{
				continue;
			}
			FSignatureCanRuntime& R = CanRuntime[i];
			const bool bCooling = CanRespawnTimers.IsValidIndex(i) && CanRespawnTimers[i] > 0.f;
			if (bCooling)
			{
				CanRespawnTimers[i] = FMath::Max(0.f, CanRespawnTimers[i] - Dt);
			}

			if (R.bLoose)
			{
				StepLooseCan(A, R, Dt);
				if (bCooling && CanRespawnTimers[i] <= 0.f)
				{
					// back on its home mark for another run at it
					R.bLoose = false;
					R.bResting = false;
					R.bScored = false;
					R.Velocity = FVector::ZeroVector;
					R.SpinRateDeg = 0.f;
					R.Age = 0.f;
					A->SetActorHiddenInGame(false);
					A->SetActorLocationAndRotation(R.HomeLoc, R.HomeRot, false, nullptr, ETeleportType::TeleportPhysics);
				}
				continue;
			}
			if (bCooling || bInAir)
			{
				continue;
			}

			const FVector CanLoc = A->GetActorLocation();
			if (FMath::Abs(CanLoc.Z - BikeLoc.Z) > 170.f)
			{
				continue;
			}

			if (State.bSkidding)
			{
				// ---- scoring strike: the REAR tyre sweeps across the can while sliding.
				// Test the can against this frame's rear-contact segment and resolve once the contact has
				// reached the can (AlongEnd <= 8 cm). Closest approach to that segment gives true centrality,
				// so the result does not depend on frame rate or on when the edge of a circle was grazed.
				const float AlongEnd = FVector::DotProduct(FVector(CanLoc.X - RearContact.X, CanLoc.Y - RearContact.Y, 0.f), SlideDir);
				if (AlongEnd > 8.f)
				{
					continue;
				}
				const FVector Seg = FVector(RearContact.X - RearPrev.X, RearContact.Y - RearPrev.Y, 0.f);
				const float SegLen = Seg.Size2D();
				float T = 1.f;
				if (SegLen > 0.5f)
				{
					T = FMath::Clamp(FVector::DotProduct(FVector(CanLoc.X - RearPrev.X, CanLoc.Y - RearPrev.Y, 0.f), Seg) / (SegLen * SegLen), 0.f, 1.f);
				}
				const FVector Closest(RearPrev.X + Seg.X * T, RearPrev.Y + Seg.Y * T, CanLoc.Z);
				FVector DR = CanLoc - Closest;
				DR.Z = 0.f;
				const float HitR = FMath::Max(CanRearHitRadius, 30.f);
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
				FVector Launch2D = SlideDir + SlideSide * (FMath::Sign(SignedLat) * LatFrac * 0.9f);
				if (!Launch2D.Normalize())
				{
					Launch2D = SlideDir;
				}
				const float H = FMath::Lerp(CanMinLaunchSpeed, CanMaxLaunchSpeed, Power)
					+ FMath::Clamp(FMath::Abs(State.Speed) * 0.12f, 0.f, 190.f) * Power;
				const float Up = FMath::Lerp(CanMinLaunchUp, CanMaxLaunchUp, Power);
				const FVector SideAxis = FVector::CrossProduct(FVector::UpVector, Launch2D).GetSafeNormal();
				const FVector SpinAxis = (SideAxis + FVector(0.f, 0.f, 0.32f)).GetSafeNormal();

				R.bLoose = true;
				R.bResting = false;
				R.bScored = true;
				R.Age = 0.f;
				R.Velocity = FVector(Launch2D.X * H, Launch2D.Y * H, Up);
				R.SpinAxis = SpinAxis.IsNearlyZero() ? FVector::RightVector : SpinAxis;
				R.SpinRateDeg = FMath::Lerp(420.f, 1150.f, Power);
				if (CanRespawnTimers.IsValidIndex(i))
				{
					CanRespawnTimers[i] = CanRespawnSeconds;
				}

				const int32 Points = FMath::Max(1, FMath::RoundToInt(CanScore * FMath::Lerp(CanMinScoreFraction, CanMaxScoreMult, Power)));
				Score += Points;
				ArizonaCansCollected++;
				const bool bDirect = Power >= CanDirectPowerThreshold;
				const bool bTap = Power <= CanTapPowerThreshold;
				const TCHAR* Kind = bDirect ? TEXT("DIRECT") : (bTap ? TEXT("TAP") : TEXT("HIT"));
				if (bShowDriftPopups)
				{
					const FLinearColor Col = bDirect ? FLinearColor(1.f, 0.86f, 0.35f, 1.f)
						: (bTap ? FLinearColor(0.70f, 0.82f, 0.92f, 1.f) : FLinearColor(0.62f, 0.92f, 0.62f, 1.f));
					PushHudPopup(FString::Printf(TEXT("CAN %s  +%d"), Kind, Points), Col, 0.95f);
				}
				ShakeTrauma = FMath::Min(1.f, ShakeTrauma + FMath::Lerp(0.02f, 0.12f, Power));
				PlayOneShot(SkidChirpSound, FMath::Lerp(0.16f, 0.44f, Power), FMath::Lerp(1.42f, 1.08f, Power));
				PlayOneShot(ExitWhooshSound, FMath::Lerp(0.10f, 0.34f, Power), FMath::Lerp(1.65f, 1.22f, Power));
				const int32 Puffs = bDirect ? 5 : (bTap ? 2 : 3);
				for (int32 p = 0; p < Puffs; ++p)
				{
					SpawnDustPuff(CanLoc + FVector(FMath::FRandRange(-10.f, 10.f), FMath::FRandRange(-10.f, 10.f), 0.f),
						FVector(Launch2D.X, Launch2D.Y, 0.f) * FMath::Lerp(45.f, 160.f, Power), FMath::Lerp(0.6f, 1.1f, Power), DustColor);
				}
				UE_LOG(LogTemp, Display, TEXT("[BikeCan] %s power=%.2f points=%d launch=%.0f up=%.0f latDist=%.0f slip=%.0f speed=%.0f"),
					Kind, Power, Points, H, Up, Dist, State.SlipAngleDeg, State.Speed);
				continue;
			}

			// ---- no skid: rolling over a can just nudges it aside, with no score or popup
			FVector DB = CanLoc - BikeLoc;
			DB.Z = 0.f;
			const float NudgeR = FMath::Max(PickupRadius, 30.f);
			if (DB.SizeSquared2D() <= NudgeR * NudgeR)
			{
				FVector Dir = DB.GetSafeNormal2D();
				if (Dir.IsNearlyZero())
				{
					Dir = SlideDir;
				}
				const float H = CanMinLaunchSpeed * 0.65f + FMath::Clamp(State.Velocity.Size2D() * 0.08f, 0.f, 160.f);
				R.bLoose = true;
				R.bResting = false;
				R.bScored = false;
				R.Age = 0.f;
				R.Velocity = FVector(Dir.X * H, Dir.Y * H, CanMinLaunchUp * 0.7f);
				const FVector SideAxis = FVector::CrossProduct(FVector::UpVector, Dir).GetSafeNormal();
				R.SpinAxis = (SideAxis + FVector(0.f, 0.f, 0.3f)).GetSafeNormal();
				R.SpinRateDeg = 320.f;
				if (CanRespawnTimers.IsValidIndex(i))
				{
					CanRespawnTimers[i] = CanRespawnSeconds;
				}
				UE_LOG(LogTemp, Display, TEXT("[BikeCan] nudge (no skid) launch=%.0f"), H);
			}
		}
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
			// a pothole jolt breaks a live drift without paying out a slingshot
			SignatureBike::CancelManeuvers(State, Tuning);
			PendingDriftPoints = 0.f;
			bSkidMarkHasPrev = false;
			bCarveMarkHasPrev = false;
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

void ASignatureBikePawn::UpdateHalos(float Dt)
{
	const FVector Cur = GetActorLocation();

	// respawn timers tick even if the rider is far away
	for (int32 i = 0; i < HaloRespawnTimers.Num(); ++i)
	{
		if (HaloRespawnTimers[i] > 0.f)
		{
			HaloRespawnTimers[i] -= Dt;
			if (HaloRespawnTimers[i] <= 0.f)
			{
				HaloRespawnTimers[i] = 0.f;
				if (Halos.IsValidIndex(i) && Halos[i])
				{
					Halos[i]->SetActorHiddenInGame(false);
				}
			}
		}
	}
	HaloHintCooldown = FMath::Max(0.f, HaloHintCooldown - Dt);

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
			continue;
		}
		if (HaloRespawnTimers.IsValidIndex(i) && HaloRespawnTimers[i] > 0.f)
		{
			continue;
		}

		// ring plane: actor rotation applied to the Plane mesh normal (+Z local), flattened to XY
		const FVector Normal = A->GetActorQuat().RotateVector(FVector::UpVector);
		const FVector Center = A->GetActorLocation();
		const FVector Scale = A->GetActorScale3D();
		const float HalfSize = 50.f * FMath::Max(FMath::Abs(Scale.X), FMath::Abs(Scale.Y));
		const float TriggerRadius = HalfSize * FMath::Clamp(HaloTriggerRadiusFraction, 0.2f, 1.f);
		if (!SignatureBike::TryCrossHalo(Prev, Cur, Center, Normal, TriggerRadius))
		{
			continue;
		}

		// Any ride-through claims the ring and fires the speed boost. Drifting through it still stacks the
		// old chain / perfect bonuses on top; a plain pass gets the base halo score + the same boost.
		const bool bDrifting = State.bSkidding && !State.bAirborne && FMath::Abs(State.SlipAngleDeg) >= HaloMinSlipDeg;
		const bool bPerfect = bDrifting && State.bPerfectDrift;
		const int32 Chain = bDrifting ? FMath::Max(1, State.SkidChain) : 1;
		const float Reward = HaloScore * (1.f + ChainScoreBonus * FMath::Max(0, Chain - 1)) + (bPerfect ? HaloPerfectBonus : 0.f);
		const float Bank = FMath::RoundToFloat(Reward);
		Score += Bank;
		HalosCollected++;

		A->SetActorHiddenInGame(true);
		if (HaloRespawnTimers.IsValidIndex(i))
		{
			HaloRespawnTimers[i] = HaloRespawnSeconds;
		}

		// Speed boost: short ramped push + a raised overspeed cap for HaloBoostOverspeedTime, then it bleeds back.
		State.HaloBoostPending = Tuning.HaloBoostSpeed;
		State.HaloBoostRate = Tuning.HaloBoostSpeed / FMath::Max(Tuning.HaloBoostDuration, 0.02f);
		State.HaloBoostTime = Tuning.HaloBoostOverspeedTime;

		// Halo feedback: this is the moment the white speed-line overlay flashes on, briefly.
		ShakeTrauma = FMath::Min(1.f, ShakeTrauma + 0.10f);
		FovPop = FMath::Max(FovPop, 1.8f);
		SpeedLineBurst = FMath::Max(SpeedLineBurst, 1.3f);
		PlayOneShot(ExitWhooshSound, ExitWhooshVolume, 1.22f);
		SpawnRearDustBurst(HaloDustCount, 1.25f, bPerfect ? PerfectDustColor : ExitDustColor, 0.22f);
		if (bShowDriftPopups)
		{
			FString Msg;
			if (bPerfect)
			{
				Msg = FString::Printf(TEXT("PERFECT HALO  +%d"), FMath::RoundToInt(Bank));
			}
			else if (bDrifting && Chain >= 2)
			{
				Msg = FString::Printf(TEXT("HALO CHAIN x%d  +%d"), Chain, FMath::RoundToInt(Bank));
			}
			else if (bDrifting)
			{
				Msg = FString::Printf(TEXT("HALO  +%d"), FMath::RoundToInt(Bank));
			}
			else
			{
				Msg = FString::Printf(TEXT("HALO BOOST  +%d"), FMath::RoundToInt(Bank));
			}
			PushHudPopup(Msg, FLinearColor(1.f, 0.86f, 0.35f, 1.f), bPerfect ? 1.12f : 1.f);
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
	FrontSteerLift = 0.f;
	CamRollRight = 0.f;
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
	HopAirTime = 0.f;
	PendingDriftPoints = 0.f;
	WallContactAge = 1.f;
	WallFxCooldown = 0.f;
	WallRubCooldown = 0.f;
	bHaloPrevValid = false;
	HaloHintCooldown = 0.f;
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
		const FQuat VisualQuat = QPitch * QLean * QYaw;
		VisualRoot->SetRelativeRotation(VisualQuat);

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

	// Chase camera only partially follows the hop height, so the bike visibly lifts off the ground;
	// on landing the hold eases back out for a soft settle.
	const float HopHoldTarget = HopOffset * (1.f - FMath::Clamp(CamHopFollow, 0.f, 1.f));
	CamHopHold = (Dt > 0.f) ? FMath::FInterpTo(CamHopHold, HopHoldTarget, Dt, CamHopLagResponse) : HopHoldTarget;

	const FVector ActorLoc = GetActorLocation();
	const float ActorYaw = GetActorRotation().Yaw;

	// ---- camera state init after spawn / reset
	if (!bCamStateInit)
	{
		CamYawWorld = State.HeadingYaw;
		CamGroundZ = ActorLoc.Z - HopOffset;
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

	// Smooth the ground-following height so curb step-ups / drops do not pop the view; hip height
	// during a hop is still handled by CamHopFollow above.
	{
		const float GroundActorZ = ActorLoc.Z - HopOffset;
		CamGroundZ = (Dt > 0.f) ? FMath::FInterpTo(CamGroundZ, GroundActorZ, Dt, FMath::Max(CamGroundResponse, 0.1f)) : GroundActorZ;
	}

	const float RollTarget = FMath::Clamp(State.LeanDeg * CamRollFraction, -CamRollMaxDeg, CamRollMaxDeg);
	CamRollRight = (Dt > 0.f) ? FMath::FInterpTo(CamRollRight, RollTarget, Dt, FMath::Max(CamRollResponse, 0.1f)) : 0.f;

	// Scale the mild speed FOV against the current pedal ceiling, so sprint speed adds only a subtle widen.
	const float SpeedT = FMath::Clamp(State.Speed / FMath::Max(State.EffectiveMaxSpeed, 1.f), 0.f, 1.12f);
	const float TargetFov = BaseFov + SpeedT * SpeedT * FovSpeedBoost + State.SkidBlend * FovSkidBoost + FovPop;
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
		ChaseRot = FRotator(-3.f + ShakePitch, RelativeLag * CamFirstPersonLagFraction + ShakeYaw, -CamRollRight + ShakeRoll);
	}
	else
	{
		const float YawRad = FMath::DegreesToRadians(CamYawWorld);
		const FVector CamFwd2D(FMath::Cos(YawRad), FMath::Sin(YawRad), 0.f);
		const FVector Pivot(ActorLoc.X, ActorLoc.Y, CamGroundZ + CamPivotHeight + HopOffset * FMath::Clamp(CamHopFollow, 0.f, 1.f));
		const FVector Desired(
			ActorLoc.X - CamFwd2D.X * CamDistance,
			ActorLoc.Y - CamFwd2D.Y * CamDistance,
			CamGroundZ + CamHeight + HopOffset - CamHopHold);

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
		// aim at the rider's chest (hop height is deliberately excluded so the hop still reads on screen)
		const FVector LookAt(ActorLoc.X, ActorLoc.Y, CamGroundZ + CamLookAtHeight);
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
	SpawnLocation = GetActorLocation();
	SpawnYaw = GetActorRotation().Yaw;
	SignatureBike::ResetState(State, SpawnYaw);
	bSelfTest = FParse::Param(FCommandLine::Get(), TEXT("BikeSelfTest"));
	bCurbTest = FParse::Param(FCommandLine::Get(), TEXT("BikeCurbTest"));
	bRampTest = FParse::Param(FCommandLine::Get(), TEXT("BikeRampTest"));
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
	PlayOneShot(SkidChirpSound, 0.14f, 1.22f);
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
			PlayOneShot(SkidChirpSound, FMath::Clamp(0.16f + 0.18f * Norm, 0.14f, 0.46f), FMath::Clamp(0.86f - 0.12f * Norm, 0.62f, 0.92f));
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
		PlayOneShot(SkidChirpSound, 0.08f, 1.28f);
	}
}

void ASignatureBikePawn::MoveWithCollision(float Dt, float VerticalDelta)
{
	UWorld* W = GetWorld();
	if (!W)
	{
		AddActorWorldOffset(State.Velocity * Dt + FVector(0.f, 0.f, VerticalDelta), true, nullptr);
		return;
	}
	if (Capsule)
	{
		Capsule->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	}

	const float HalfHeight = kCapsuleHalfHeight;
	const float Speed2D = State.Velocity.Size2D();
	const float Travel = FMath::Max(Speed2D * Dt, FMath::Abs(VerticalDelta));
	const int32 NumSub = FMath::Clamp(FMath::CeilToInt(Travel / 7.f), 1, 10);
	const float SubDt = Dt / static_cast<float>(NumSub);
	bool bTouchedWallThisFrame = false;

	for (int32 Sub = 0; Sub < NumSub; ++Sub)
	{
		FVector Move = State.Velocity * SubDt + FVector(0.f, 0.f, VerticalDelta / static_cast<float>(NumSub));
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
				if (!bInAir && N.Z < 0.9995f)
				{
					// Grounded on a slope (intersection corner wedges, construction ramps / kickers): the capsule clips
					// the rising surface on the first contact, so project the remaining move along the slope and keep
					// the bike's speed instead of stopping dead on the incline.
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
				// Flat floor contact while hopping: the analytic landing owns hop height, just stop moving down.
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
			if (!bInAir && TryStepUp(Move, GroundZNow))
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
			const FVector NewHoriz(State.Velocity.X, State.Velocity.Y, 0.f);
			Move = NewHoriz * (SubDt * Remaining) + FVector(0.f, 0.f, Move.Z * Remaining);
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

void ASignatureBikePawn::UpdateGroundFollow(float Dt)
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
		return;
	}
	if (FloorHit.bStartPenetrating || FloorHit.ImpactNormal.Z < 0.6f)
	{
		return;
	}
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
	TrafficHitCooldown = FMath::Max(0.f, TrafficHitCooldown - Dt);
	WallFxCooldown = FMath::Max(0.f, WallFxCooldown - Dt);
	WallRubCooldown = FMath::Max(0.f, WallRubCooldown - Dt);
	APlayerController* PC = Cast<APlayerController>(GetController());

	float Throttle = 0.f;
	float SteerInput = 0.f;
	bool bBrake = false;
	bool bSkidKey = false;
	bool bPivotKey = false;
	bool bResetKey = false;
	bool bTelemetryKey = false;

	if (bCurbTest)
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
		// Q pivot and C camera-toggle are intentionally not bound; the ride stays third-person.
		bPivotKey = false;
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

	// ---------------- face the heading, then move + collide (substepped slide + step-up) + ground follow
	SetActorRotation(FRotator(0.f, State.HeadingYaw, 0.f));
	MoveWithCollision(Dt, VerticalDelta);
	UpdateGroundFollow(Dt);

	// ---------------- golden drift halos + pickups & pothole hazards
	UpdateHalos(Dt);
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
