// Copyright (c) dblab. Signature Required.

#include "SignatureTraffic.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "SignatureBikePawn.h"
#include "SignatureGameMode.h"

namespace
{
	const TCHAR* kCityRoot = TEXT("/Game/SignatureRequired/City");

	// Spawn point of the rider on the centre loop east side (matches make_city_map.py PlayerStart).
	const FVector2D kRiderSpawn(3600.f, 1200.f);

	// Grand tour: traverses every road of the 5-loop quincunx once (20 waypoints, 1440 m centreline).
	// Centre-loop right side (36, -36 -> 36, 36) is traversed northbound; the reverse list is the CW path.
	const FVector2D kGrandTour[] = {
		FVector2D(-3600.f, -3600.f), FVector2D(-10800.f, -3600.f), FVector2D(-10800.f, -10800.f), FVector2D(-3600.f, -10800.f),
		FVector2D(-3600.f, -3600.f), FVector2D(-3600.f, 3600.f), FVector2D(-10800.f, 3600.f), FVector2D(-10800.f, 10800.f),
		FVector2D(-3600.f, 10800.f), FVector2D(-3600.f, 3600.f), FVector2D(3600.f, 3600.f), FVector2D(3600.f, 10800.f),
		FVector2D(10800.f, 10800.f), FVector2D(10800.f, 3600.f), FVector2D(3600.f, 3600.f), FVector2D(3600.f, -3600.f),
		FVector2D(10800.f, -3600.f), FVector2D(10800.f, -10800.f), FVector2D(3600.f, -10800.f),
		// outer ring detour: north connector -> full ring loop -> back down connector
		FVector2D(3600.f, -18000.f), FVector2D(18000.f, -18000.f), FVector2D(18000.f, -3600.f), FVector2D(18000.f, 3600.f),
		FVector2D(18000.f, 18000.f), FVector2D(3600.f, 18000.f), FVector2D(-3600.f, 18000.f), FVector2D(-18000.f, 18000.f),
		FVector2D(-18000.f, 3600.f), FVector2D(-18000.f, -3600.f), FVector2D(-18000.f, -18000.f), FVector2D(-3600.f, -18000.f),
		FVector2D(3600.f, -18000.f), FVector2D(3600.f, -10800.f),
		FVector2D(3600.f, -3600.f),
	};

	constexpr float kCcwLaneOffset = 140.f;
	constexpr float kCwLaneOffset = 200.f;
	constexpr float kCornerRadius = 450.f;

	struct FVehicleDef
	{
		const TCHAR* Kind = TEXT("");
		TArray<FString> Parts;
		float Scale = 1.f;
		// glTF import mirrors local Y: our vehicles are authored front +Y in Blender, so the imported mesh
		// faces local -Y. Yaw +90 turns local -Y onto the root's forward +X.
		float FrontYawOffset = 90.f;
	};

	FVehicleDef MakeVehicle(const TCHAR* Kind)
	{
		FVehicleDef D;
		D.Kind = Kind;
		const FString V = FString(kCityRoot) + TEXT("/VehiclesV2/");
		// One single-mesh lightweight vehicle per role (assets: game/exports/vehicles_v2).
		const TCHAR* Role = nullptr;
		if (FCString::Stricmp(Kind, TEXT("taxi")) == 0) Role = TEXT("taxi");
		else if (FCString::Stricmp(Kind, TEXT("truck")) == 0) Role = TEXT("box_truck");
		else if (FCString::Stricmp(Kind, TEXT("bus")) == 0) Role = TEXT("city_bus");
		else if (FCString::Stricmp(Kind, TEXT("car_green")) == 0) Role = TEXT("sedan");
		else if (FCString::Stricmp(Kind, TEXT("car_police")) == 0) Role = TEXT("police");
		else if (FCString::Stricmp(Kind, TEXT("car_van")) == 0) Role = TEXT("van");
		if (Role != nullptr)
		{
			D.Parts.Add(V + Role + TEXT("/StaticMeshes/") + Role);
			D.Scale = 1.f;
			D.FrontYawOffset = 90.f;
		}
		return D;
	}

	void AppendPoint(FSignatureTrafficPath& P, const FVector2D& Pt)
	{
		if (P.Points.Num() > 0 && FVector2D::Distance(P.Points.Last(), Pt) < 1.f)
		{
			return;
		}
		P.Points.Add(Pt);
	}

	void Finalize(FSignatureTrafficPath& P)
	{
		P.Dist.SetNum(P.Points.Num());
		float Acc = 0.f;
		for (int32 i = 0; i < P.Points.Num(); ++i)
		{
			if (i > 0)
			{
				Acc += FVector2D::Distance(P.Points[i - 1], P.Points[i]);
			}
			P.Dist[i] = Acc;
		}
		P.Length = Acc;
	}

	float WrapS(float S, float Len)
	{
		S = FMath::Fmod(S, Len);
		return S < 0.f ? S + Len : S;
	}
}

ASignatureTraffic::ASignatureTraffic()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	SetCanBeDamaged(false);
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Movable);
}

void ASignatureTraffic::BeginPlay()
{
	Super::BeginPlay();

	Paths.SetNum(2);
	BuildPath(Paths[0], false); // CCW around the grand tour (right-hand lane at 1.4 m)
	BuildPath(Paths[1], true);  // CW around the grand tour (right-hand lane at 2.0 m)

	const float L0 = Paths[0].Length;
	const float L1 = Paths[1].Length;
	const float S0 = FindNearestS(Paths[0], kRiderSpawn);
	const float S0cw = FindNearestS(Paths[1], kRiderSpawn);

	// traffic spread evenly around the whole quincunx + outer ring tour, sparse near the spawn
	AddVehicle(TEXT("taxi"), 0, WrapS(S0 + L0 * 0.16f, L0), 920.f);
	AddVehicle(TEXT("truck"), 0, WrapS(S0 + L0 * 0.30f, L0), 780.f);
	AddVehicle(TEXT("bus"), 0, WrapS(S0 + L0 * 0.45f, L0), 760.f);
	AddVehicle(TEXT("car_green"), 0, WrapS(S0 + L0 * 0.60f, L0), 1000.f);
	AddVehicle(TEXT("car_van"), 0, WrapS(S0 + L0 * 0.74f, L0), 880.f);
	AddVehicle(TEXT("taxi"), 0, WrapS(S0 + L0 * 0.89f, L0), 920.f);
	AddVehicle(TEXT("car_van"), 1, WrapS(S0cw + L1 * 0.13f, L1), 880.f);
	AddVehicle(TEXT("taxi"), 1, WrapS(S0cw + L1 * 0.32f, L1), 900.f);
	AddVehicle(TEXT("car_green"), 1, WrapS(S0cw + L1 * 0.50f, L1), 1000.f);
	AddVehicle(TEXT("truck"), 1, WrapS(S0cw + L1 * 0.69f, L1), 780.f);
	AddVehicle(TEXT("bus"), 1, WrapS(S0cw + L1 * 0.87f, L1), 760.f);
	AddPolice(WrapS(S0 - 3200.f, L0));

	UE_LOG(LogTemp, Display, TEXT("[SignatureTraffic] vehicles=%d ccwLen=%.0fcm cwLen=%.0fcm police=1"), Cars.Num(), L0, L1);

	// initial placement so the first frame is already correct
	Tick(0.f);
}

void ASignatureTraffic::BuildPath(FSignatureTrafficPath& P, bool bReverse)
{
	P.Points.Reset();
	P.Dist.Reset();
	P.Length = 0.f;

	TArray<FVector2D> W;
	const int32 SrcN = UE_ARRAY_COUNT(kGrandTour);
	W.Reserve(SrcN);
	if (!bReverse)
	{
		for (int32 i = 0; i < SrcN; ++i)
		{
			W.Add(kGrandTour[i]);
		}
	}
	else
	{
		for (int32 i = SrcN - 1; i >= 0; --i)
		{
			W.Add(kGrandTour[i]);
		}
	}

	const int32 N = W.Num();
	const float Off = bReverse ? kCwLaneOffset : kCcwLaneOffset;
	const float R = kCornerRadius;

	struct FCorner
	{
		FVector2D TIn = FVector2D::ZeroVector;
		FVector2D TOut = FVector2D::ZeroVector;
		FVector2D Center = FVector2D::ZeroVector;
		float A0 = 0.f;
		float Sweep = 0.f;
	};
	TArray<FCorner> Corners;
	Corners.SetNum(N);

	for (int32 i = 0; i < N; ++i)
	{
		const FVector2D Prev = W[(i - 1 + N) % N];
		const FVector2D Cur = W[i];
		const FVector2D Next = W[(i + 1) % N];
		const FVector2D DirIn = (Cur - Prev).GetSafeNormal();
		const FVector2D DirOut = (Next - Cur).GetSafeNormal();
		const FVector2D RightIn(-DirIn.Y, DirIn.X);
		const FVector2D RightOut(-DirOut.Y, DirOut.X);
		const float Cross = DirIn.X * DirOut.Y - DirIn.Y * DirOut.X;
		FCorner& Co = Corners[i];
		if (FMath::Abs(Cross) < 0.1f)
		{
			// straight pass-through waypoint (no turn)
			Co.TIn = Cur + RightIn * Off;
			Co.TOut = Co.TIn;
			Co.Center = Co.TIn;
			Co.A0 = 0.f;
			Co.Sweep = 0.f;
			continue;
		}
		const FVector2D C = Cur + (RightIn + RightOut) * Off;
		const float Sgn = Cross > 0.f ? 1.f : -1.f;
		Co.Center = C - DirIn * R + RightIn * (R * Sgn);
		Co.TIn = C - DirIn * R;
		Co.TOut = C + DirOut * R;
		const float A0 = FMath::Atan2(Co.TIn.Y - Co.Center.Y, Co.TIn.X - Co.Center.X);
		const float A1 = FMath::Atan2(Co.TOut.Y - Co.Center.Y, Co.TOut.X - Co.Center.X);
		Co.A0 = A0;
		Co.Sweep = FMath::Atan2(FMath::Sin(A1 - A0), FMath::Cos(A1 - A0));
	}

	const FVector2D Start = Corners[N - 1].TOut;
	AppendPoint(P, Start);
	for (int32 i = 0; i < N; ++i)
	{
		const FVector2D L0 = Corners[(i - 1 + N) % N].TOut;
		const FVector2D L1 = Corners[i].TIn;
		const float Len = FVector2D::Distance(L0, L1);
		const int32 Steps = FMath::Max(1, FMath::CeilToInt(Len / 50.f));
		for (int32 k = 1; k <= Steps; ++k)
		{
			const float T = static_cast<float>(k) / static_cast<float>(Steps);
			AppendPoint(P, FMath::Lerp(L0, L1, T));
		}
		const FCorner& Co = Corners[i];
		if (FMath::Abs(Co.Sweep) > 0.01f)
		{
			const int32 ArcSteps = FMath::Max(2, FMath::CeilToInt(FMath::Abs(Co.Sweep) * R / 40.f));
			for (int32 k = 1; k <= ArcSteps; ++k)
			{
				const float T = static_cast<float>(k) / static_cast<float>(ArcSteps);
				const float A = Co.A0 + Co.Sweep * T;
				AppendPoint(P, Co.Center + FVector2D(FMath::Cos(A), FMath::Sin(A)) * R);
			}
		}
	}
	Finalize(P);
}

float ASignatureTraffic::FindNearestS(const FSignatureTrafficPath& P, const FVector2D& WorldXY) const
{
	float Best = 1e18f;
	float BestS = 0.f;
	for (int32 i = 0; i < P.Points.Num(); ++i)
	{
		const float DD = FVector2D::DistSquared(P.Points[i], WorldXY);
		if (DD < Best)
		{
			Best = DD;
			BestS = P.Dist[i];
		}
	}
	return BestS;
}

USceneComponent* ASignatureTraffic::BuildVehicleRoot(const FString& Kind)
{
	const FVehicleDef Def = MakeVehicle(*Kind);

	// Combined local bounds of all parts -> pivot at bottom-centre so the car sits on the road.
	FBox Bounds(ForceInit);
	TArray<UStaticMesh*> Meshes;
	for (const FString& PartPath : Def.Parts)
	{
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *PartPath);
		if (!Mesh)
		{
			UE_LOG(LogTemp, Warning, TEXT("[SignatureTraffic] missing mesh %s"), *PartPath);
			continue;
		}
		Meshes.Add(Mesh);
		const FBoxSphereBounds B = Mesh->GetBounds();
		Bounds += FBox(B.Origin - B.BoxExtent, B.Origin + B.BoxExtent);
	}
	if (Meshes.Num() == 0)
	{
		return nullptr;
	}
	const FVector Pivot((Bounds.Min.X + Bounds.Max.X) * 0.5f, (Bounds.Min.Y + Bounds.Max.Y) * 0.5f, Bounds.Min.Z);
	const FRotator PartRelRot(0.f, Def.FrontYawOffset, 0.f);
	const FVector PartRelLoc = -PartRelRot.RotateVector(Pivot * Def.Scale);

	USceneComponent* Root = NewObject<USceneComponent>(this);
	Root->SetMobility(EComponentMobility::Movable);
	Root->SetupAttachment(GetRootComponent());
	Root->RegisterComponent();

	for (UStaticMesh* Mesh : Meshes)
	{
		UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(this);
		Comp->SetMobility(EComponentMobility::Movable);
		Comp->SetStaticMesh(Mesh);
		Comp->SetCollisionProfileName(TEXT("BlockAll"));
		Comp->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Comp->SetGenerateOverlapEvents(false);
		Comp->SetCanEverAffectNavigation(false);
		Comp->SetupAttachment(Root);
		Comp->SetRelativeLocation(PartRelLoc);
		Comp->SetRelativeRotation(PartRelRot);
		Comp->SetRelativeScale3D(FVector(Def.Scale));
		Comp->RegisterComponent();
	}
	return Root;
}

void ASignatureTraffic::AddVehicle(const FString& Kind, int32 Direction, float StartCm, float SpeedCmPerSec)
{
	if (!GetWorld())
	{
		return;
	}
	USceneComponent* Root = BuildVehicleRoot(Kind);
	if (!Root)
	{
		return;
	}
	FTrafficCar Car;
	Car.Root = Root;
	Car.Path = &Paths[Direction == 0 ? 0 : 1];
	Car.S = WrapS(StartCm, Car.Path->Length);
	Car.Speed = SpeedCmPerSec;
	if (Kind.Equals(TEXT("taxi"), ESearchCase::IgnoreCase)) { Car.HalfWidth = 132.f; Car.HalfLength = 230.f; }
	else if (Kind.Equals(TEXT("truck"), ESearchCase::IgnoreCase)) { Car.HalfWidth = 142.f; Car.HalfLength = 350.f; }
	else if (Kind.Equals(TEXT("bus"), ESearchCase::IgnoreCase)) { Car.HalfWidth = 107.f; Car.HalfLength = 450.f; }
	else { Car.HalfWidth = 110.f; Car.HalfLength = 210.f; }
	Cars.Add(Car);
}

void ASignatureTraffic::AddPolice(float StartCm)
{
	if (!GetWorld())
	{
		return;
	}
	PoliceRoot = BuildVehicleRoot(TEXT("car_police"));
	if (!PoliceRoot)
	{
		return;
	}
	PoliceMode = 0;
	PoliceCooldown = 0.5f;
	PoliceLostTimer = 0.f;
	PoliceCaughtTimer = 0.f;
	PoliceSpeed = 520.f;
	PolicePathS = WrapS(StartCm, Paths[0].Length);
	FVector2D P;
	float Yaw = 0.f;
	Evaluate(Paths[0], PolicePathS, P, Yaw);
	PolicePos = FVector(P.X, P.Y, 0.6f);
	PoliceYaw = Yaw;
	PoliceZ = 0.6f;
}

void ASignatureTraffic::Evaluate(const FSignatureTrafficPath& Path, float S, FVector2D& OutPos, float& OutYawDeg) const
{
	const int32 N = Path.Points.Num();
	if (N < 2)
	{
		OutPos = FVector2D::ZeroVector;
		OutYawDeg = 0.f;
		return;
	}
	S = FMath::Fmod(S, Path.Length);
	if (S < 0.f)
	{
		S += Path.Length;
	}
	int32 i = 1;
	while (i < N - 1 && Path.Dist[i] < S)
	{
		++i;
	}
	const float SegStart = Path.Dist[i - 1];
	const float SegLen = FMath::Max(0.01f, Path.Dist[i] - SegStart);
	const float T = FMath::Clamp((S - SegStart) / SegLen, 0.f, 1.f);
	const FVector2D A = Path.Points[i - 1];
	const FVector2D B = Path.Points[i];
	OutPos = FMath::Lerp(A, B, T);
	OutYawDeg = FMath::RadiansToDegrees(FMath::Atan2(B.Y - A.Y, B.X - A.X));
}

bool ASignatureTraffic::HasLineOfSight(const FVector& From, const FVector& To, const AActor* IgnoreA, const AActor* IgnoreB) const
{
	if (!GetWorld())
	{
		return false;
	}
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TrafficLOS), false);
	Params.AddIgnoredActor(this);
	if (IgnoreA)
	{
		Params.AddIgnoredActor(IgnoreA);
	}
	if (IgnoreB)
	{
		Params.AddIgnoredActor(IgnoreB);
	}
	return !GetWorld()->LineTraceSingleByChannel(Hit, From, To, ECC_WorldStatic, Params);
}

void ASignatureTraffic::UpdatePolice(float Dt, ASignatureBikePawn* Bike)
{
	if (!PoliceRoot)
	{
		return;
	}
	if (PoliceCooldown > 0.f)
	{
		PoliceCooldown = FMath::Max(0.f, PoliceCooldown - Dt);
	}

	FVector PawnLoc = FVector::ZeroVector;
	float Dist = 100000.f;
	bool bHasLOS = false;
	bool bPawnAhead = false;
	if (Bike)
	{
		PawnLoc = Bike->GetActorLocation();
		Dist = FVector::Dist2D(PolicePos, PawnLoc);
		bHasLOS = HasLineOfSight(PolicePos + FVector(0.f, 0.f, 105.f), PawnLoc + FVector(0.f, 0.f, 25.f), nullptr, Bike);
		const float R = FMath::DegreesToRadians(PoliceYaw);
		const FVector Fwd(FMath::Cos(R), FMath::Sin(R), 0.f);
		bPawnAhead = FVector::DotProduct(Fwd, (PawnLoc - PolicePos).GetSafeNormal2D()) > 0.05f;
	}

	const FSignatureTrafficPath& Path = Paths[0]; // police always rides the CCW lane

	if (PoliceMode == 0)
	{
		PoliceSpeed = FMath::FInterpTo(PoliceSpeed, 520.f, Dt, 1.6f);
		PolicePathS += PoliceSpeed * Dt;
		if (PolicePathS >= Path.Length)
		{
			PolicePathS -= Path.Length;
		}
		FVector2D P;
		float Yaw = 0.f;
		Evaluate(Path, PolicePathS, P, Yaw);
		PolicePos = FVector(P.X, P.Y, 0.6f);
		PoliceYaw = Yaw;
		PoliceZ = FMath::FInterpTo(PoliceZ, 0.6f, Dt, 8.f);

		if (Bike && !Bike->IsIntroActive() && PoliceCooldown <= 0.f && bPawnAhead && Dist < 2600.f && bHasLOS)
		{
			PoliceMode = 1;
			PoliceSpeed = FMath::Max(PoliceSpeed, 950.f);
			PoliceLostTimer = 0.f;
			PoliceCaughtTimer = 0.f;
			Bike->ShowPopup(TEXT("POLICE CHASE!"), FLinearColor(1.f, 0.32f, 0.28f, 1.f), 1.0f);
			UE_LOG(LogTemp, Display, TEXT("[SignatureTraffic] police chase STARTED dist=%.0f"), Dist);
		}
	}
	else if (Bike)
	{
		// chase along the tour; hold a camera-safe gap once directly behind the rider
		const FVector PawnFwd = Bike->GetActorForwardVector().GetSafeNormal2D();
		const FVector PawnToPolice = PolicePos - PawnLoc;
		const bool bBehind = FVector::DotProduct(PawnToPolice.GetSafeNormal2D(), PawnFwd) < 0.f;
		const float kHoldDist = 620.f;
		const bool bHold = bBehind && Dist <= kHoldDist;
		if (bHold)
		{
			PoliceSpeed = FMath::FInterpTo(PoliceSpeed, 450.f, Dt, 3.f);
		}
		else
		{
			PoliceSpeed = FMath::Min(1550.f, PoliceSpeed + 640.f * Dt);
			PolicePathS += PoliceSpeed * Dt;
			if (PolicePathS >= Path.Length)
			{
				PolicePathS -= Path.Length;
			}
		}
		FVector2D P;
		float Yaw = 0.f;
		Evaluate(Path, PolicePathS, P, Yaw);
		PolicePos = FVector(P.X, P.Y, 0.6f);
		PoliceYaw = Yaw;
		PoliceZ = FMath::FInterpTo(PoliceZ, 0.6f, Dt, 8.f);

		// break-away: pull far enough ahead, or break line of sight while leading
		const bool bAway = (Dist > 2000.f) || (!bHasLOS && Dist > 1100.f);
		PoliceLostTimer = bAway ? (PoliceLostTimer + Dt) : FMath::Max(0.f, PoliceLostTimer - Dt * 2.f);
		// busted: boxed in close and the rider is nearly stopped
		const bool bSlow = !Bike->IsIntroActive() && FMath::Abs(Bike->State.Speed) < 350.f;
		if (Dist < 700.f && bSlow)
		{
			PoliceCaughtTimer += Dt;
		}
		else
		{
			PoliceCaughtTimer = FMath::Max(0.f, PoliceCaughtTimer - Dt * 2.f);
		}
		if (PoliceCaughtTimer > 0.8f)
		{
			const float R = FMath::DegreesToRadians(PoliceYaw);
			Bike->OnTrafficHit(FVector(FMath::Cos(R), FMath::Sin(R), 0.f), 700.f);
			PoliceMode = 0;
			PoliceCooldown = 8.f;
			PoliceSpeed = 500.f;
			PoliceLostTimer = 0.f;
			PoliceCaughtTimer = 0.f;
			Bike->ShowPopup(TEXT("BUSTED!"), FLinearColor(1.f, 0.45f, 0.25f, 1.f), 1.0f);
			UE_LOG(LogTemp, Display, TEXT("[SignatureTraffic] police BUSTED rider dist=%.0f"), Dist);
		}
		else if (PoliceLostTimer > 1.0f)
		{
			PoliceMode = 0;
			PoliceCooldown = 6.f;
			PoliceSpeed = 520.f;
			PoliceLostTimer = 0.f;
			PoliceCaughtTimer = 0.f;
			Bike->ShowPopup(TEXT("LOST THEM!"), FLinearColor(0.62f, 0.92f, 0.62f, 1.f), 0.9f);
			UE_LOG(LogTemp, Display, TEXT("[SignatureTraffic] police LOST rider dist=%.0f"), Dist);
		}
	}

	PoliceRoot->SetWorldLocationAndRotation(FVector(PolicePos.X, PolicePos.Y, PoliceZ), FRotator(0.f, PoliceYaw, 0.f));

	// clip check vs the rider (slim box so the parallel-lane near miss stays clean)
	if (Bike)
	{
		const float Dz = FMath::Abs(Bike->GetActorLocation().Z - 50.f);
		if (Dz < 170.f)
		{
			const float R = FMath::DegreesToRadians(PoliceYaw);
			const float Fx = FMath::Cos(R);
			const float Fy = FMath::Sin(R);
			const float Dx = PawnLoc.X - PolicePos.X;
			const float Dy = PawnLoc.Y - PolicePos.Y;
			const float Along = Dx * Fx + Dy * Fy;
			const float Lateral = Dx * (-Fy) + Dy * Fx;
			if (FMath::Abs(Lateral) < 100.f + 26.f && FMath::Abs(Along) < 270.f + 26.f)
			{
				Bike->OnTrafficHit(FVector(Fx, Fy, 0.f), PoliceSpeed);
			}
		}
	}
}

void ASignatureTraffic::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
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
	ASignatureBikePawn* Bike = nullptr;
	if (APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr)
	{
		Bike = Cast<ASignatureBikePawn>(PC->GetPawn());
	}
	for (FTrafficCar& Car : Cars)
	{
		if (!Car.Root || !Car.Path)
		{
			continue;
		}
		Car.S += Car.Speed * Dt;
		if (Car.S >= Car.Path->Length)
		{
			Car.S -= Car.Path->Length;
		}
		FVector2D Pos;
		float Yaw = 0.f;
		Evaluate(*Car.Path, Car.S, Pos, Yaw);
		Car.Root->SetWorldLocationAndRotation(FVector(Pos.X, Pos.Y, 0.6f), FRotator(0.f, Yaw, 0.f));

		// clip check against the rider (oriented box in the car frame)
		if (Bike)
		{
			const FVector BL = Bike->GetActorLocation();
			const float Dz = FMath::Abs(BL.Z - 50.f);
			if (Dz < 170.f)
			{
				const float Rad = FMath::DegreesToRadians(Yaw);
				const float Fx = FMath::Cos(Rad);
				const float Fy = FMath::Sin(Rad);
				const float Dx = BL.X - Pos.X;
				const float Dy = BL.Y - Pos.Y;
				const float Along = Dx * Fx + Dy * Fy;
				const float Lateral = Dx * (-Fy) + Dy * Fx;
				if (FMath::Abs(Lateral) < Car.HalfWidth + 26.f && FMath::Abs(Along) < Car.HalfLength + 26.f)
				{
					Bike->OnTrafficHit(FVector(Fx, Fy, 0.f), Car.Speed);
				}
			}
		}
	}

	UpdatePolice(Dt, Bike);
}
