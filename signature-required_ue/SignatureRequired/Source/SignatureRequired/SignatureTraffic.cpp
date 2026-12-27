// Copyright (c) dblab. Signature Required.

#include "SignatureTraffic.h"

#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "CollisionShape.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "SignatureBikePawn.h"
#include "SignatureGameMode.h"

namespace
{
	const TCHAR* kCityRoot = TEXT("/Game/SignatureRequired/City");

	// Spawn point of the rider on the centre loop east side (matches make_city_map.py PlayerStart).
	const FVector2D kRiderSpawn(3600.f, 1200.f);

	// Traffic is split into two dedicated two-way loops so the outer ring stays populated instead
	// of only seeing grand-tour cars during their short detour.
	//  - Inner quincunx tour: every road of the 5-loop centre grid once (the old grand tour without the outer detour).
	//  - Outer ring: the full +-180 m perimeter (1440 m, 360 m sides).
	enum ETrafficPath : int32
	{
		Path_InnerCCW = 0,
		Path_InnerCW = 1,
		Path_OuterCCW = 2,
		Path_OuterCW = 3,
		Path_Count = 4,
	};

	const FVector2D kInnerTour[] = {
		FVector2D(-3600.f, -3600.f), FVector2D(-10800.f, -3600.f), FVector2D(-10800.f, -10800.f), FVector2D(-3600.f, -10800.f),
		FVector2D(-3600.f, -3600.f), FVector2D(-3600.f, 3600.f), FVector2D(-10800.f, 3600.f), FVector2D(-10800.f, 10800.f),
		FVector2D(-3600.f, 10800.f), FVector2D(-3600.f, 3600.f), FVector2D(3600.f, 3600.f), FVector2D(3600.f, 10800.f),
		FVector2D(10800.f, 10800.f), FVector2D(10800.f, 3600.f), FVector2D(3600.f, 3600.f), FVector2D(3600.f, -3600.f),
		FVector2D(10800.f, -3600.f), FVector2D(10800.f, -10800.f), FVector2D(3600.f, -10800.f), FVector2D(3600.f, -3600.f),
	};

	const FVector2D kOuterRing[] = {
		FVector2D(18000.f, -18000.f), FVector2D(18000.f, 18000.f), FVector2D(-18000.f, 18000.f), FVector2D(-18000.f, -18000.f),
	};

	constexpr float kCcwLaneOffset = 140.f;
	constexpr float kCwLaneOffset = 200.f;
	constexpr float kCornerRadius = 450.f;
	/** Two-way lane-centre separation: CCW 1.4 m right + CW 2.0 m right on opposite sides of the centreline. */
	constexpr float kLaneCenterSeparation = kCcwLaneOffset + kCwLaneOffset;
	constexpr float kBikeTrafficRadius = 26.f;
	/** Minimum rider speed (cm/s) for a weave to count: must be riding through, not parked in the gap. */
	constexpr float kWeaveMinSpeed = 600.f;
	constexpr float kWeavePairCooldown = 3.5f;
	constexpr float kWeaveCarLockTime = 1.4f;

	// ---- single-cruiser pursuit tuning (cm, seconds); gameplay knobs live as UPROPERTYs on the actor
	constexpr float kPolicePatrolSpeed = 520.f;
	constexpr float kPolicePatrolAccel = 320.f;
	constexpr float kPoliceChaseAccel = 1200.f;
	constexpr float kPoliceBrakeDecel = 900.f;
	constexpr float kPoliceRecoverBrakeDecel = 1700.f;
	/** Patrol corner speed (the patrol car is not hunting, so it takes intersections calmly). */
	constexpr float kPolicePatrolCornerSpeed = 700.f;
	/** Reverse recovery speed when the chaser is wedged against geometry. */
	constexpr float kPoliceReverseSpeed = 360.f;
	/** Rider trail sampling: one crumb per this much bike travel, kept for kPoliceTrailMaxAge. */
	constexpr float kPoliceTrailSampleDist = 160.f;
	constexpr float kPoliceTrailMaxAge = 16.f;
	/** Chaser is considered "on the trail" within this distance of a crumb. */
	constexpr float kPoliceTrailEngageDist = 380.f;
	/** Direct trail pursuit is allowed up to this distance while the look-ahead point has line of sight. */
	constexpr float kPoliceTrailLosRange = 6500.f;
	/** A rider sitting nearly still on the bumper this long gets pressed (bust attempt). */
	constexpr float kPoliceBustPressStillTime = 4.0f;
	/** Blocked this long -> reverse out, then hold a graph route briefly. */
	constexpr float kPoliceTrailBlockTime = 0.35f;
	constexpr float kPoliceTrailReverseTime = 0.7f;
	constexpr float kPoliceTrailGraphHold = 1.5f;
	/** Corner approach deceleration used by the trail speed profile (cm/s^2). */
	constexpr float kPoliceCornerApproachDecel = 900.f;
	/**
	 * On-road allowance: max distance of a crumb from the lane network. Lane lines sit 2 m off the
	 * road centre; the curb is at 4 m from the lane line. 2.9 m keeps the 2 m wide cruiser's flank
	 * inboard of the curb and clear of street furniture / parked cars.
	 */
	constexpr float kPoliceTrailRoadDist = 290.f;
	/** Intersection tiles are 24x24 m; crumbs are kept 2 m inside the tile edge (+-10 m of a node). */
	constexpr float kPoliceTrailNodeHalf = 1000.f;
	/** Trail pure-pursuit steering: minimum turn radius (fits a U-turn in the 12 m road) scaled by speed. */
	constexpr float kPoliceMinTurnRadius = 200.f;
	constexpr float kPoliceMaxYawRate = 2.2f;
	/** Radius of the lane arc through an intersection; tangent entry/exit sit R before/after centre. */
	constexpr float kPoliceCornerRadius = 600.f;
	/** Right-hand lane centre offset from the road centreline. */
	constexpr float kPoliceLaneOffset = 200.f;
	/** Keep route targets this far away from intersection arcs so cops never stop inside a turn. */
	constexpr float kPoliceTurnMargin = kPoliceCornerRadius + 250.f;
	constexpr float kPoliceReplanInterval = 0.18f;
	constexpr float kPolicePatrolReplanInterval = 0.35f;
	/** Target-edge hysteresis: a different lane edge must persist this long before the chaser commits. */
	constexpr float kPoliceTargetSwitchHold = 0.22f;
	/** Safety valve: if a pose somehow fails the footprint check for this long, the chase resolves. */
	constexpr float kPoliceStuckTime = 0.75f;
	/** Collision box measured from the cop car centre. */
	constexpr float kPoliceHalfWidth = 100.f;
	constexpr float kPoliceHalfLength = 270.f;
	constexpr float kBikeRadius = 26.f;
	/** Front bumper / grill zone depth behind the nose: contact inside this band is a grill clip. */
	constexpr float kPoliceGrillDepth = 110.f;
	constexpr float kPoliceGrillHitCooldown = 0.85f;
	constexpr float kPoliceRecoverTime = 0.62f;
	/** Off-road target look-ahead along the rider's heading (cop aims for where the road continues). */
	constexpr float kPoliceOffRoadLookahead = 2000.f;
	/** How far before the next intersection a patrol leg target sits. */
	constexpr float kPolicePatrolTargetBack = 1500.f;
	/** Unit starts on the southbound lane behind the rider (edge (36,108)->(36,36), progress 6800 = y 40 m). */
	constexpr float kPoliceUnitStartProgress = 6800.f;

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

	const TArray<FVector2D> InnerTour(kInnerTour, UE_ARRAY_COUNT(kInnerTour));
	const TArray<FVector2D> OuterRing(kOuterRing, UE_ARRAY_COUNT(kOuterRing));
	Paths.SetNum(Path_Count);
	BuildPath(Paths[Path_InnerCCW], InnerTour, false); // CCW around the quincunx (right-hand lane at 1.4 m)
	BuildPath(Paths[Path_InnerCW], InnerTour, true);   // CW around the quincunx (right-hand lane at 2.0 m)
	BuildPath(Paths[Path_OuterCCW], OuterRing, false); // CCW around the outer ring only
	BuildPath(Paths[Path_OuterCW], OuterRing, true);   // CW around the outer ring only

	const float LInnerCcw = Paths[Path_InnerCCW].Length;
	const float LInnerCw = Paths[Path_InnerCW].Length;
	const float LOuterCcw = Paths[Path_OuterCCW].Length;
	const float LOuterCw = Paths[Path_OuterCW].Length;
	const float S0 = FindNearestS(Paths[Path_InnerCCW], kRiderSpawn);
	const float S0cw = FindNearestS(Paths[Path_InnerCW], kRiderSpawn);

	// Headless bike feature tests (halo/score/health/prop/curb/ramp/air/look-back/win) need a
	// deterministic empty road: keep the traffic actor (and police) alive but skip the 13
	// roaming cars so a random passing vehicle cannot derail a scripted test run.
	const bool bQuietBikeTest =
		FParse::Param(FCommandLine::Get(), TEXT("BikeHaloTest")) || FParse::Param(FCommandLine::Get(), TEXT("BikeScoreTest"))
		|| FParse::Param(FCommandLine::Get(), TEXT("BikeHealthTest")) || FParse::Param(FCommandLine::Get(), TEXT("BikePropTest"))
		|| FParse::Param(FCommandLine::Get(), TEXT("BikeCurbTest")) || FParse::Param(FCommandLine::Get(), TEXT("BikeRampTest"))
		|| FParse::Param(FCommandLine::Get(), TEXT("BikeAirTest")) || FParse::Param(FCommandLine::Get(), TEXT("BikeLookBackTest"))
		|| FParse::Param(FCommandLine::Get(), TEXT("BikeWinTest"));
	if (!bQuietBikeTest)
	{
		// 21 street cars (13 -> 21, +8 around the outer ring):
		//  - inner quincunx: 4 CCW + 3 CW (centre traffic is heavier, both lanes busy)
		//  - outer ring:    7 CCW + 7 CW (14 dedicated ring-only cars circling the outer edge)
		// Same speed per path group means every gap stays constant (no overtaking / bunching).
		// The outer ring mixes white box truck, buses, vans and cars in both directions. The truck
		// runs CCW only and the outer CW lane stays at car/van width so every opposing pair still
		// leaves a clean centre weave corridor (> 80 cm).
		struct FTrafficSpawnDef
		{
			const TCHAR* Kind;
			int32 PathIndex;
			float Phase;
			float Speed;
		};
		static const FTrafficSpawnDef Spawns[] = {
			// inner quincunx (phases relative to rider spawn, no car parked next to the start)
			{ TEXT("taxi"), Path_InnerCCW, 0.150f, 830.f },
			{ TEXT("bus"), Path_InnerCCW, 0.400f, 830.f },
			{ TEXT("car_van"), Path_InnerCCW, 0.650f, 830.f },
			{ TEXT("car_green"), Path_InnerCCW, 0.900f, 830.f },
			{ TEXT("car_green"), Path_InnerCW, 0.270f, 850.f },
			{ TEXT("taxi"), Path_InnerCW, 0.603f, 850.f },
			{ TEXT("car_green"), Path_InnerCW, 0.937f, 850.f },
			// outer ring (phases relative to the loop start, 7 per direction evenly staggered)
			{ TEXT("car_green"), Path_OuterCCW, 0.070f, 860.f },
			{ TEXT("car_van"), Path_OuterCCW, 0.213f, 860.f },
			{ TEXT("taxi"), Path_OuterCCW, 0.356f, 860.f },
			{ TEXT("truck"), Path_OuterCCW, 0.499f, 860.f },
			{ TEXT("bus"), Path_OuterCCW, 0.641f, 860.f },
			{ TEXT("car_green"), Path_OuterCCW, 0.784f, 860.f },
			{ TEXT("car_van"), Path_OuterCCW, 0.927f, 860.f },
			{ TEXT("car_green"), Path_OuterCW, 0.077f, 840.f },
			{ TEXT("car_van"), Path_OuterCW, 0.220f, 840.f },
			{ TEXT("car_green"), Path_OuterCW, 0.363f, 840.f },
			{ TEXT("bus"), Path_OuterCW, 0.506f, 840.f },
			{ TEXT("car_green"), Path_OuterCW, 0.649f, 840.f },
			{ TEXT("car_van"), Path_OuterCW, 0.791f, 840.f },
			{ TEXT("car_green"), Path_OuterCW, 0.934f, 840.f },
		};
		for (const FTrafficSpawnDef& Def : Spawns)
		{
			const FSignatureTrafficPath& P = Paths[Def.PathIndex];
			float StartS = P.Length * Def.Phase;
			if (Def.PathIndex == Path_InnerCCW)
			{
				StartS = WrapS(S0 + P.Length * Def.Phase, P.Length);
			}
			else if (Def.PathIndex == Path_InnerCW)
			{
				StartS = WrapS(S0cw + P.Length * Def.Phase, P.Length);
			}
			AddVehicle(Def.Kind, Def.PathIndex, StartS, Def.Speed);
		}
	}
	WeavePairCooldown.Init(0.f, Cars.Num() * Cars.Num());
	WeaveCarLock.Init(0.f, Cars.Num());
	TrafficElapsed = 0.f;
	bTrafficTest = FParse::Param(FCommandLine::Get(), TEXT("TrafficTest"));
	TrafficTestStage = 0;
	TrafficTestTime = 0.f;
	TrafficTestWeaveCarA = -1;
	TrafficTestWeaveCarB = -1;

	BuildPoliceGraph();
	ValidatePoliceGraph();
	Unit = FPoliceUnit();
	bChaseActive = false;
	bAwaitingDispatch = false;
	PursuitCooldown = 0.f;
	ChaseTime = 0.f;
	EvadeProgress = 0.f;
	bEvading = false;
	SightTime = 0.f;
	NearMissCooldownLeft = 0.f;
	bPoliceDriveTest = FParse::Param(FCommandLine::Get(), TEXT("PoliceDriveTest"));
	PoliceDriveTestTime = 0.f;
	PoliceDriveTestLogTimer = 0.f;
	bPoliceTest = FParse::Param(FCommandLine::Get(), TEXT("PoliceTest"));
	PoliceTestStage = 0;
	PoliceTestStageTime = 0.f;
	PoliceTestCleanClipStart = 0.f;
	PoliceTestDrainStartMeter = 0.f;
	PoliceTestEscapeScoreStart = 0.f;
	bPoliceTestLoggedChase = false;
	bPoliceTestLoggedClean = false;
	bPoliceTestLoggedEscape = false;
	bPoliceTestLoggedRedispatch = false;
	bPoliceTestLoggedClip1 = false;
	bPoliceTestLoggedDrain = false;
	bPoliceTestLoggedClip2 = false;
	bPoliceTestDone = false;
	bPolicePursuitTest = FParse::Param(FCommandLine::Get(), TEXT("PolicePursuitTest"));
	PursuitTestStage = 0;
	PursuitTestStageTime = 0.f;
	PursuitTestSeg = 0;
	PursuitTestPos = kRiderSpawn;
	PursuitTestYaw = -90.f;
	PursuitTestGapMax = 0.f;
	PursuitTestGapMin = 1e9f;
	PursuitTestStallTime = 0.f;
	PursuitTestClipsStart = 0.f;
	PursuitTestEscapeScoreStart = 0.f;
	PursuitTestLogTimer = 0.f;
	bPursuitTestDone = false;
	bPursuitTestEscapeLogged = false;
	bPursuitTestRedispatchLogged = false;
	if (!bQuietBikeTest)
	{
		AddPolice();
	}
	SetupPoliceBeats();
	ResetPolicePursuit(kRiderSpawn);
	LastRideSerial = 0;

	int32 InnerCars = 0;
	for (const FTrafficCar& Car : Cars)
	{
		InnerCars += (Car.PathIndex <= Path_InnerCW) ? 1 : 0;
	}
	UE_LOG(LogTemp, Display, TEXT("[SignatureTraffic] vehicles=%d inner=%d outer=%d innerLen=%.0f/%.0f outerLen=%.0f/%.0f police=%d graphNodes=%d graphEdges=%d"),
		Cars.Num(), InnerCars, Cars.Num() - InnerCars, LInnerCcw, LInnerCw, LOuterCcw, LOuterCw,
		Unit.Root ? 1 : 0, PoliceNodes.Num(), PoliceEdges.Num());

	// initial placement so the first frame is already correct
	Tick(0.f);
}

void ASignatureTraffic::BuildPath(FSignatureTrafficPath& P, const TArray<FVector2D>& Tour, bool bReverse)
{
	P.Points.Reset();
	P.Dist.Reset();
	P.Length = 0.f;

	TArray<FVector2D> W;
	const int32 SrcN = Tour.Num();
	W.Reserve(SrcN);
	if (!bReverse)
	{
		for (int32 i = 0; i < SrcN; ++i)
		{
			W.Add(Tour[i]);
		}
	}
	else
	{
		for (int32 i = SrcN - 1; i >= 0; --i)
		{
			W.Add(Tour[i]);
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
		// Vehicles are kinematic visuals resolved by the traffic box checks below. They must not
		// block the bike capsule as well, or the two collision responses fight at contact and jitter.
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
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

void ASignatureTraffic::AddVehicle(const FString& Kind, int32 PathIndex, float StartCm, float SpeedCmPerSec)
{
	if (!GetWorld() || !Paths.IsValidIndex(PathIndex))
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
	Car.Kind = Kind;
	Car.PathIndex = PathIndex;
	Car.Path = &Paths[PathIndex];
	Car.S = WrapS(StartCm, Car.Path->Length);
	Car.Speed = SpeedCmPerSec;
	if (Kind.Equals(TEXT("taxi"), ESearchCase::IgnoreCase)) { Car.HalfWidth = 132.f; Car.HalfLength = 230.f; Car.MassScale = 1.05f; }
	else if (Kind.Equals(TEXT("truck"), ESearchCase::IgnoreCase)) { Car.HalfWidth = 142.f; Car.HalfLength = 350.f; Car.MassScale = 1.45f; }
	else if (Kind.Equals(TEXT("bus"), ESearchCase::IgnoreCase)) { Car.HalfWidth = 107.f; Car.HalfLength = 450.f; Car.MassScale = 1.65f; }
	else if (Kind.Equals(TEXT("car_van"), ESearchCase::IgnoreCase)) { Car.HalfWidth = 110.f; Car.HalfLength = 210.f; Car.MassScale = 1.20f; }
	else { Car.HalfWidth = 110.f; Car.HalfLength = 210.f; Car.MassScale = 1.0f; }
	Cars.Add(Car);
}

void ASignatureTraffic::AddPolice()
{
	if (!GetWorld() || Unit.Root)
	{
		return;
	}
	USceneComponent* Root = BuildVehicleRoot(TEXT("car_police"));
	if (!Root)
	{
		return;
	}
	Unit = FPoliceUnit();
	Unit.Root = Root;
	Unit.Speed = 0.f;
	Unit.Z = 0.6f;
	Unit.Role = EPoliceRole::Patrol;

	// Roof light bar: the police mesh is 1.54 m tall; two coloured point lights sit either side
	// of the roof centre and flash alternately (only one is ever visible, so the mobile renderer
	// only pays for one dynamic light).
	auto MakeBarLight = [this, Root](const FLinearColor& Color, float SideY) -> UPointLightComponent*
	{
		UPointLightComponent* Light = NewObject<UPointLightComponent>(this);
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetLightColor(Color);
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetIntensity(0.f);
		Light->SetAttenuationRadius(900.f);
		Light->SetSourceRadius(8.f);
		Light->SetCastShadows(false);
		Light->SetupAttachment(Root);
		Light->SetRelativeLocation(FVector(-12.f, SideY, 158.f));
		Light->RegisterComponent();
		Light->SetVisibility(false);
		return Light;
	};
	RedLightBar = MakeBarLight(FLinearColor(1.f, 0.08f, 0.05f), -36.f);
	BlueLightBar = MakeBarLight(FLinearColor(0.08f, 0.20f, 1.f), 36.f);
	bRedLightOn = false;
	bBlueLightOn = false;
	LightFlashTime = 0.f;
}

void ASignatureTraffic::UpdatePoliceLightBar(float Dt)
{
	if (!RedLightBar && !BlueLightBar)
	{
		return;
	}
	LightFlashTime += FMath::Max(0.f, Dt);
	// Ready + Chase flash; Patrol / game over / intro stay dark.
	const bool bFlash = Unit.Root && (Unit.Role == EPoliceRole::Ready || Unit.Role == EPoliceRole::Chase);
	const float HalfPeriod = 0.2f;
	const float Phase = FMath::Fmod(LightFlashTime, HalfPeriod * 2.f);
	const bool bRedOn = bFlash && Phase < HalfPeriod;
	const bool bBlueOn = bFlash && !bRedOn;
	const float Pulse = bRedOn ? FMath::Sin((Phase / HalfPeriod) * PI)
		: (bBlueOn ? FMath::Sin(((Phase - HalfPeriod) / HalfPeriod) * PI) : 0.f);
	if (RedLightBar && bRedOn != bRedLightOn)
	{
		bRedLightOn = bRedOn;
		RedLightBar->SetVisibility(bRedOn);
	}
	if (BlueLightBar && bBlueOn != bBlueLightOn)
	{
		bBlueLightOn = bBlueOn;
		BlueLightBar->SetVisibility(bBlueOn);
	}
	// Bright enough to paint the tarmac and the car with red/blue, dim enough not to blow out
	// the mobile tier's exposure at follow distance.
	if (RedLightBar && bRedOn)
	{
		RedLightBar->SetIntensity(380.f + 1065.f * Pulse);
	}
	if (BlueLightBar && bBlueOn)
	{
		BlueLightBar->SetIntensity(380.f + 1065.f * Pulse);
	}
}

// ============================================================================================
// Police lane graph
// ============================================================================================

int32 ASignatureTraffic::FindOrAddPoliceNode(const FVector2D& Pos)
{
	for (int32 i = 0; i < PoliceNodes.Num(); ++i)
	{
		if (FVector2D::DistSquared(PoliceNodes[i].Pos, Pos) < 4.f)
		{
			return i;
		}
	}
	FPoliceLaneNode N;
	N.Pos = Pos;
	return PoliceNodes.Add(N);
}

void ASignatureTraffic::AddPoliceRoad(const FVector2D& A, const FVector2D& B)
{
	const int32 NA = FindOrAddPoliceNode(A);
	const int32 NB = FindOrAddPoliceNode(B);
	if (NA == NB)
	{
		return;
	}
	for (int32 Out : PoliceNodes[NA].OutEdges)
	{
		if (PoliceEdges[Out].To == NB)
		{
			return;
		}
	}
	const FVector2D Delta = B - A;
	const float Len = Delta.Size();
	if (Len < 1.f)
	{
		return;
	}
	const FVector2D Dir = Delta / Len;
	// Matches the right-hand convention used by BuildPath: right = (-Dir.Y, Dir.X).
	const FVector2D Right(-Dir.Y, Dir.X);
	const int32 I0 = PoliceEdges.Num();
	FPoliceLaneEdge E0;
	E0.From = NA;
	E0.To = NB;
	E0.Reverse = I0 + 1;
	E0.Dir = Dir;
	E0.Right = Right;
	E0.Length = Len;
	FPoliceLaneEdge E1;
	E1.From = NB;
	E1.To = NA;
	E1.Reverse = I0;
	E1.Dir = -Dir;
	E1.Right = -Right;
	E1.Length = Len;
	PoliceEdges.Add(E0);
	PoliceEdges.Add(E1);
	PoliceNodes[NA].OutEdges.Add(I0);
	PoliceNodes[NB].OutEdges.Add(I0 + 1);
}

void ASignatureTraffic::BuildPoliceGraph()
{
	PoliceNodes.Reset();
	PoliceEdges.Reset();
	BlockedPoliceTurns.Reset();
	BlockedPoliceEdges.Reset();
	PoliceTurnsTested = 0;

	auto M = [](float X, float Y) { return FVector2D(X * 100.f, Y * 100.f); };

	// Five quincunx loops (centres and 36 m half-extents from make_city_map.py).
	const FVector2D LoopCenters[5] = { M(-72.f, -72.f), M(72.f, -72.f), M(0.f, 0.f), M(-72.f, 72.f), M(72.f, 72.f) };
	for (const FVector2D& C : LoopCenters)
	{
		const float H = 3600.f;
		const FVector2D Corners[4] = {
			FVector2D(C.X - H, C.Y - H), FVector2D(C.X + H, C.Y - H),
			FVector2D(C.X + H, C.Y + H), FVector2D(C.X - H, C.Y + H)
		};
		for (int32 i = 0; i < 4; ++i)
		{
			AddPoliceRoad(Corners[i], Corners[(i + 1) % 4]);
		}
	}

	// Outer perimeter ring (12 runs at +-180 m, split by the +-36 m junctions).
	const FVector2D RingRuns[12][2] = {
		{ M(-180.f, -180.f), M(-36.f, -180.f) }, { M(-36.f, -180.f), M(36.f, -180.f) }, { M(36.f, -180.f), M(180.f, -180.f) },
		{ M(180.f, -180.f), M(180.f, -36.f) }, { M(180.f, -36.f), M(180.f, 36.f) }, { M(180.f, 36.f), M(180.f, 180.f) },
		{ M(180.f, 180.f), M(36.f, 180.f) }, { M(36.f, 180.f), M(-36.f, 180.f) }, { M(-36.f, 180.f), M(-180.f, 180.f) },
		{ M(-180.f, 180.f), M(-180.f, 36.f) }, { M(-180.f, 36.f), M(-180.f, -36.f) }, { M(-180.f, -36.f), M(-180.f, -180.f) }
	};
	for (const auto& Run : RingRuns)
	{
		AddPoliceRoad(Run[0], Run[1]);
	}

	// Eight connector avenues tying the quincunx to the ring.
	const FVector2D Connectors[8][2] = {
		{ M(-36.f, -108.f), M(-36.f, -180.f) }, { M(36.f, -108.f), M(36.f, -180.f) },
		{ M(-36.f, 108.f), M(-36.f, 180.f) }, { M(36.f, 108.f), M(36.f, 180.f) },
		{ M(-108.f, 36.f), M(-180.f, 36.f) }, { M(-108.f, -36.f), M(-180.f, -36.f) },
		{ M(108.f, 36.f), M(180.f, 36.f) }, { M(108.f, -36.f), M(180.f, -36.f) }
	};
	for (const auto& Run : Connectors)
	{
		AddPoliceRoad(Run[0], Run[1]);
	}
}

int32 ASignatureTraffic::FindPoliceEdge(int32 FromNode, int32 ToNode) const
{
	if (!PoliceNodes.IsValidIndex(FromNode))
	{
		return INDEX_NONE;
	}
	for (int32 Out : PoliceNodes[FromNode].OutEdges)
	{
		if (PoliceEdges[Out].To == ToNode)
		{
			return Out;
		}
	}
	return INDEX_NONE;
}

FVector2D ASignatureTraffic::LanePoint(int32 EdgeIdx, float Progress) const
{
	if (!PoliceEdges.IsValidIndex(EdgeIdx))
	{
		return FVector2D::ZeroVector;
	}
	const FPoliceLaneEdge& E = PoliceEdges[EdgeIdx];
	return PoliceNodes[E.From].Pos + E.Dir * Progress + E.Right * kPoliceLaneOffset;
}

FVector2D ASignatureTraffic::LaneForward(int32 EdgeIdx) const
{
	return PoliceEdges.IsValidIndex(EdgeIdx) ? PoliceEdges[EdgeIdx].Dir : FVector2D::ZeroVector;
}

FVector2D ASignatureTraffic::LaneRight(int32 EdgeIdx) const
{
	return PoliceEdges.IsValidIndex(EdgeIdx) ? PoliceEdges[EdgeIdx].Right : FVector2D::ZeroVector;
}

bool ASignatureTraffic::IsInsideNodeZone(const FVector2D& P) const
{
	const float R2 = FMath::Square(kPoliceCornerRadius + 900.f);
	for (const FPoliceLaneNode& N : PoliceNodes)
	{
		if (FVector2D::DistSquared(N.Pos, P) < R2)
		{
			return true;
		}
	}
	return false;
}

bool ASignatureTraffic::ValidateCarPose(const FVector2D& Pos, float YawDeg) const
{
	const UWorld* W = GetWorld();
	if (!W)
	{
		return true;
	}
	// Box bottom sits 25 cm above the tarmac so road paint / thin decals do not count, while
	// parked cars, barriers, bollards, poles, construction ramps and walls do.
	const FCollisionShape Box = FCollisionShape::MakeBox(FVector(kPoliceHalfLength, kPoliceHalfWidth, 100.f));
	const FVector Center(Pos.X, Pos.Y, 125.f);
	const FQuat Rot = FRotator(0.f, YawDeg, 0.f).Quaternion();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PoliceCarPose), false, this);
	Params.AddIgnoredActor(this);
	// The rider's capsule is a dynamic Pawn target, not a wall: the cruiser is allowed to close
	// right up to the bike (contact is resolved by the oriented-box checks, not by footprint).
	if (const APlayerController* PC = W->GetFirstPlayerController())
	{
		if (const APawn* PlayerPawn = PC->GetPawn())
		{
			Params.AddIgnoredActor(PlayerPawn);
		}
	}
	return !W->OverlapBlockingTestByChannel(Center, Rot, ECC_WorldStatic, Box, Params);
}

void ASignatureTraffic::AppendPoliceLine(FPoliceRoutePath& Path, const FVector2D& To, float Step) const
{
	if (Path.Points.Num() == 0)
	{
		Path.Points.Add(To);
		return;
	}
	const FVector2D From = Path.Points.Last();
	const float Len = FVector2D::Distance(From, To);
	if (Len < 0.75f)
	{
		return;
	}
	const int32 N = FMath::Max(1, FMath::CeilToInt(Len / FMath::Max(20.f, Step)));
	for (int32 i = 1; i <= N; ++i)
	{
		const float T = static_cast<float>(i) / static_cast<float>(N);
		Path.Points.Add(FMath::Lerp(From, To, T));
	}
}

void ASignatureTraffic::AppendTurn(FPoliceRoutePath& Path, int32 InEdge, int32 OutEdge) const
{
	if (!PoliceEdges.IsValidIndex(InEdge) || !PoliceEdges.IsValidIndex(OutEdge))
	{
		return;
	}
	const FPoliceLaneEdge& In = PoliceEdges[InEdge];
	const FPoliceLaneEdge& Out = PoliceEdges[OutEdge];
	if (In.To != Out.From)
	{
		return;
	}
	const FVector2D Cur = PoliceNodes[In.To].Pos;
	const float CrossZ = In.Dir.X * Out.Dir.Y - In.Dir.Y * Out.Dir.X;
	if (FMath::Abs(CrossZ) < 0.1f)
	{
		// Straight through the intersection: the incoming and outgoing lane lines meet at the
		// lane point right at the node centre.
		const FVector2D Mid = Cur + In.Right * kPoliceLaneOffset;
		AppendPoliceLine(Path, Mid);
		return;
	}

	const FVector2D C = Cur + (In.Right + Out.Right) * kPoliceLaneOffset;
	const float Sgn = CrossZ > 0.f ? 1.f : -1.f;
	const float R = kPoliceCornerRadius;
	const FVector2D TIn = C - In.Dir * R;
	const FVector2D TOut = C + Out.Dir * R;
	const FVector2D Center = C - In.Dir * R + In.Right * (R * Sgn);
	const float A0 = FMath::Atan2(TIn.Y - Center.Y, TIn.X - Center.X);
	const float A1 = FMath::Atan2(TOut.Y - Center.Y, TOut.X - Center.X);
	const float Sweep = FMath::Atan2(FMath::Sin(A1 - A0), FMath::Cos(A1 - A0));

	AppendPoliceLine(Path, TIn);
	const int32 ArcSteps = FMath::Max(2, FMath::CeilToInt(FMath::Abs(Sweep) * R / 45.f));
	for (int32 k = 1; k <= ArcSteps; ++k)
	{
		const float T = static_cast<float>(k) / static_cast<float>(ArcSteps);
		const float A = A0 + Sweep * T;
		Path.Points.Add(Center + FVector2D(FMath::Cos(A), FMath::Sin(A)) * R);
	}
}

void ASignatureTraffic::FinalizePoliceRoute(FPoliceRoutePath& Path) const
{
	Path.Dist.SetNum(Path.Points.Num());
	float Acc = 0.f;
	for (int32 i = 0; i < Path.Points.Num(); ++i)
	{
		if (i > 0)
		{
			Acc += FVector2D::Distance(Path.Points[i - 1], Path.Points[i]);
		}
		Path.Dist[i] = Acc;
	}
	Path.Length = Acc;
}

void ASignatureTraffic::EvaluatePoliceRoute(const FPoliceRoutePath& Path, float S, FVector2D& OutPos, float& OutYawDeg) const
{
	const int32 N = Path.Points.Num();
	if (N == 0)
	{
		OutPos = FVector2D::ZeroVector;
		OutYawDeg = 0.f;
		return;
	}
	if (N == 1)
	{
		OutPos = Path.Points[0];
		OutYawDeg = 0.f;
		return;
	}
	S = FMath::Clamp(S, 0.f, Path.Length);
	int32 Lo = 1;
	int32 Hi = N - 1;
	while (Lo < Hi)
	{
		const int32 Mid = (Lo + Hi) / 2;
		if (Path.Dist[Mid] < S)
		{
			Lo = Mid + 1;
		}
		else
		{
			Hi = Mid;
		}
	}
	const int32 I1 = FMath::Max(1, Lo);
	const int32 I0 = I1 - 1;
	const float SegStart = Path.Dist[I0];
	const float SegLen = FMath::Max(0.01f, Path.Dist[I1] - SegStart);
	const float T = FMath::Clamp((S - SegStart) / SegLen, 0.f, 1.f);
	const FVector2D A = Path.Points[I0];
	const FVector2D B = Path.Points[I1];
	OutPos = FMath::Lerp(A, B, T);
	OutYawDeg = FMath::RadiansToDegrees(FMath::Atan2(B.Y - A.Y, B.X - A.X));
}

void ASignatureTraffic::ValidatePoliceGraph()
{
	BlockedPoliceTurns.Reset();
	BlockedPoliceEdges.Reset();
	PoliceTurnsTested = 0;
	if (!GetWorld())
	{
		return;
	}

	auto TurnKey = [](int32 InEdge, int32 OutEdge) -> uint64
	{
		return (static_cast<uint64>(static_cast<uint32>(InEdge)) << 32) | static_cast<uint32>(OutEdge);
	};

	// 1) Straight lane segments, sampled every 2.6 m (the car footprint is 5.4 m long, so a
	// blocked lane cannot slip between samples; kept coarse to keep Wasm startup light).
	for (int32 e = 0; e < PoliceEdges.Num(); ++e)
	{
		const FPoliceLaneEdge& E = PoliceEdges[e];
		const float Step = 260.f;
		const float A = kPoliceCornerRadius + 150.f;
		const float B = E.Length - kPoliceCornerRadius - 150.f;
		bool bClear = true;
		for (float S = A; S <= B; S += Step)
		{
			const FVector2D P = LanePoint(e, S);
			const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(E.Dir.Y, E.Dir.X));
			++PoliceTurnsTested;
			if (!ValidateCarPose(P, Yaw))
			{
				bClear = false;
				break;
			}
		}
		if (!bClear)
		{
			BlockedPoliceEdges.Add(e);
		}
	}

	// 2) Every incoming -> outgoing turn at every intersection (no U-turns: the arcade pursuit
	// only routes forward through the lane graph, so cars never spin around in place).
	for (int32 e = 0; e < PoliceEdges.Num(); ++e)
	{
		const FPoliceLaneEdge& In = PoliceEdges[e];
		for (int32 f : PoliceNodes[In.To].OutEdges)
		{
			if (f == In.Reverse || BlockedPoliceEdges.Contains(f) || BlockedPoliceEdges.Contains(e))
			{
				continue;
			}
			const FPoliceLaneEdge& Out = PoliceEdges[f];
			FPoliceRoutePath Test;
			Test.Points.Add(LanePoint(e, FMath::Max(kPoliceCornerRadius + 150.f, In.Length - kPoliceCornerRadius - 900.f)));
			AppendTurn(Test, e, f);
			AppendPoliceLine(Test, LanePoint(f, FMath::Min(Out.Length - kPoliceCornerRadius - 150.f, kPoliceCornerRadius + 900.f)));
			FinalizePoliceRoute(Test);
			bool bClear = true;
			for (float S = 0.f; S <= Test.Length && bClear; S += 150.f)
			{
				FVector2D P;
				float Yaw = 0.f;
				EvaluatePoliceRoute(Test, S, P, Yaw);
				++PoliceTurnsTested;
				if (!ValidateCarPose(P, Yaw))
				{
					bClear = false;
				}
			}
			if (!bClear)
			{
				BlockedPoliceTurns.Add(TurnKey(e, f));
			}
		}
	}

	UE_LOG(LogTemp, Display, TEXT("[SignatureTraffic] police lane graph: nodes=%d edges=%d samples=%d blockedEdges=%d blockedTurns=%d"),
		PoliceNodes.Num(), PoliceEdges.Num(), PoliceTurnsTested, BlockedPoliceEdges.Num(), BlockedPoliceTurns.Num());
	if (BlockedPoliceEdges.Num() > 0 || BlockedPoliceTurns.Num() > 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("[SignatureTraffic] police graph pruned: %d straight lanes and %d turns failed the car-footprint check"),
			BlockedPoliceEdges.Num(), BlockedPoliceTurns.Num());
	}
}

bool ASignatureTraffic::ProjectToLane(const FVector2D& P, const FVector2D& PreferDir, bool bUseDir,
	int32& OutEdge, float& OutProgress, float& OutDist) const
{
	bool bFound = false;
	float BestScore = 1e18f;
	OutEdge = INDEX_NONE;
	OutProgress = 0.f;
	OutDist = 1e18f;
	const FVector2D Pref = PreferDir.GetSafeNormal();
	for (int32 e = 0; e < PoliceEdges.Num(); ++e)
	{
		if (BlockedPoliceEdges.Contains(e))
		{
			continue;
		}
		const FPoliceLaneEdge& E = PoliceEdges[e];
		const FVector2D Rel = P - PoliceNodes[E.From].Pos;
		const float T = FMath::Clamp(FVector2D::DotProduct(Rel, E.Dir) / E.Length, 0.f, 1.f);
		const float Progress = T * E.Length;
		const FVector2D LP = LanePoint(e, Progress);
		const float D = FVector2D::Distance(P, LP);
		float Score = D;
		if (bUseDir && !Pref.IsNearlyZero())
		{
			// Strong tie-break for the lane travelling the same way the target is moving.
			Score += (1.f - FVector2D::DotProduct(Pref, E.Dir)) * 160.f;
		}
		if (!bFound || Score < BestScore)
		{
			bFound = true;
			BestScore = Score;
			OutEdge = e;
			OutProgress = Progress;
			OutDist = D;
		}
	}
	return bFound;
}

bool ASignatureTraffic::FindCurrentStraight(const FPoliceUnit& U, int32& OutEdge, float& OutProgress) const
{
	int32 e = INDEX_NONE;
	float p = 0.f;
	float d = 0.f;
	const FVector2D Fwd(FMath::Cos(FMath::DegreesToRadians(U.Yaw)), FMath::Sin(FMath::DegreesToRadians(U.Yaw)));
	if (!ProjectToLane(FVector2D(U.Pos.X, U.Pos.Y), Fwd, true, e, p, d))
	{
		return false;
	}
	if (d > 180.f || !PoliceEdges.IsValidIndex(e))
	{
		return false;
	}
	// Mid-arc positions fail the lane-line distance check above, so any pose accepted here is on
	// a straight (or at a tangent entry/exit). Braking spots near an intersection are valid.
	const float Margin = 140.f;
	if (p < Margin || p > PoliceEdges[e].Length - Margin)
	{
		return false;
	}
	OutEdge = e;
	OutProgress = p;
	return true;
}

bool ASignatureTraffic::PlanPoliceRoute(int32 StartEdge, int32 GoalEdge, TArray<int32>& OutEdges) const
{
	OutEdges.Reset();
	const int32 N = PoliceEdges.Num();
	if (!PoliceEdges.IsValidIndex(StartEdge) || !PoliceEdges.IsValidIndex(GoalEdge) || N == 0)
	{
		return false;
	}
	if (StartEdge == GoalEdge)
	{
		// Same-edge direct travel is handled by BuildPoliceRoute; this call means "loop around".
	}

	auto TurnKey = [](int32 InEdge, int32 OutEdge) -> uint64
	{
		return (static_cast<uint64>(static_cast<uint32>(InEdge)) << 32) | static_cast<uint32>(OutEdge);
	};
	auto CanTake = [&](int32 InEdge, int32 OutEdge) -> bool
	{
		if (!PoliceEdges.IsValidIndex(OutEdge))
		{
			return false;
		}
		if (OutEdge == PoliceEdges[InEdge].Reverse)
		{
			return false;
		}
		if (BlockedPoliceEdges.Contains(OutEdge) || BlockedPoliceTurns.Contains(TurnKey(InEdge, OutEdge)))
		{
			return false;
		}
		return PoliceEdges[OutEdge].From == PoliceEdges[InEdge].To;
	};

	// Dijkstra over directed lane-edge states. Reaching GoalEdge.From with any incoming edge
	// except GoalEdge's reverse lets us hang a legal (non-U-turn) GoalEdge onto the route.
	const float Inf = 1e18f;
	TArray<float> Dist;
	TArray<int32> Prev;
	TArray<bool> Done;
	Dist.Init(Inf, N);
	Prev.Init(INDEX_NONE, N);
	Done.Init(false, N);
	Dist[StartEdge] = 0.f;
	TArray<int32> Open;
	Open.Add(StartEdge);

	int32 GoalState = INDEX_NONE;
	while (Open.Num() > 0)
	{
		int32 BestIdx = 0;
		for (int32 k = 1; k < Open.Num(); ++k)
		{
			if (Dist[Open[k]] < Dist[Open[BestIdx]])
			{
				BestIdx = k;
			}
		}
		const int32 u = Open[BestIdx];
		Open.RemoveAtSwap(BestIdx);
		if (Done[u])
		{
			continue;
		}
		Done[u] = true;

		const FPoliceLaneEdge& EU = PoliceEdges[u];
		if (EU.To == PoliceEdges[GoalEdge].From && u != PoliceEdges[GoalEdge].Reverse && CanTake(u, GoalEdge))
		{
			GoalState = u;
			break;
		}
		for (int32 f : PoliceNodes[EU.To].OutEdges)
		{
			if (f == GoalEdge || Done[f] || !CanTake(u, f))
			{
				continue;
			}
			const float ND = Dist[u] + PoliceEdges[f].Length;
			if (ND < Dist[f])
			{
				Dist[f] = ND;
				Prev[f] = u;
				Open.Add(f);
			}
		}
	}
	if (GoalState == INDEX_NONE)
	{
		return false;
	}
	TArray<int32> Middle;
	int32 Cur = GoalState;
	while (Cur != INDEX_NONE && Cur != StartEdge)
	{
		Middle.Add(Cur);
		Cur = Prev[Cur];
	}
	if (Cur != StartEdge)
	{
		return false;
	}
	OutEdges.Add(StartEdge);
	for (int32 i = Middle.Num() - 1; i >= 0; --i)
	{
		OutEdges.Add(Middle[i]);
	}
	OutEdges.Add(GoalEdge);
	return true;
}

bool ASignatureTraffic::BuildPoliceRoute(const FPoliceUnit& U, int32 StartEdge, float StartProgress,
	int32 GoalEdge, float GoalProgress, FPoliceRoutePath& OutPath) const
{
	OutPath.Points.Reset();
	OutPath.Dist.Reset();
	OutPath.Length = 0.f;
	if (!PoliceEdges.IsValidIndex(StartEdge) || !PoliceEdges.IsValidIndex(GoalEdge))
	{
		return false;
	}
	const FVector2D StartPos(U.Pos.X, U.Pos.Y);
	const FVector2D GoalPos = LanePoint(GoalEdge, GoalProgress);

	OutPath.Points.Add(StartPos);
	// Direct same-lane travel toward a target ahead.
	if (StartEdge == GoalEdge && GoalProgress > StartProgress + 15.f)
	{
		// Starting off the lane line (e.g. after the rider cut onto the sidewalk): merge back onto
		// the lane first instead of hugging parked cars along the curb.
		const FVector2D LaneAtStart = LanePoint(StartEdge, StartProgress);
		const float Lateral = FMath::Abs(FVector2D::DotProduct(StartPos - LaneAtStart, PoliceEdges[StartEdge].Right));
		if (Lateral > 55.f)
		{
			const float MergeS = FMath::Min(StartProgress + 420.f, FMath::Max(StartProgress + 41.f, GoalProgress - 60.f));
			if (MergeS > StartProgress + 40.f)
			{
				AppendPoliceLine(OutPath, LanePoint(StartEdge, MergeS), 60.f);
			}
		}
		AppendPoliceLine(OutPath, GoalPos);
		FinalizePoliceRoute(OutPath);
		return OutPath.Length > 15.f;
	}
	TArray<int32> RouteEdges;
	if (!PlanPoliceRoute(StartEdge, GoalEdge, RouteEdges) || RouteEdges.Num() < 2)
	{
		return false;
	}
	for (int32 i = 0; i + 1 < RouteEdges.Num(); ++i)
	{
		if (i == 0)
		{
			// A car replanning just before an intersection (e.g. while its route was extended
			// through a turn entry) cannot start a 90-degree turn past the corner's tangent
			// entry; that would draw a backwards kink. Keep the route it already had instead.
			const FPoliceLaneEdge& In = PoliceEdges[RouteEdges[0]];
			const FPoliceLaneEdge& Next = PoliceEdges[RouteEdges[1]];
			const bool bStraight = FVector2D::DotProduct(In.Dir, Next.Dir) > 0.9f;
			if (!bStraight && StartProgress > In.Length - kPoliceCornerRadius + 1.f)
			{
				return false;
			}
			// Off-lane start: steer onto the lane line before the turn entry so the route does not
			// run along the curb furniture / parked cars.
			const FVector2D LaneAtStart = LanePoint(RouteEdges[0], StartProgress);
			const float Lateral = FMath::Abs(FVector2D::DotProduct(StartPos - LaneAtStart, In.Right));
			const float MaxMergeS = In.Length - (bStraight ? 80.f : kPoliceCornerRadius + 80.f);
			const float MergeS = FMath::Min(StartProgress + 420.f, MaxMergeS);
			if (Lateral > 55.f && MergeS > StartProgress + 40.f)
			{
				AppendPoliceLine(OutPath, LanePoint(RouteEdges[0], MergeS), 60.f);
			}
		}
		AppendTurn(OutPath, RouteEdges[i], RouteEdges[i + 1]);
	}
	AppendPoliceLine(OutPath, GoalPos);
	FinalizePoliceRoute(OutPath);
	return OutPath.Length > 15.f;
}

// ============================================================================================
// Single-cruiser pursuit: placement + dispatch
// ============================================================================================

void ASignatureTraffic::SetUnitPose(FPoliceUnit& U, const FVector2D& P, float YawDeg, float SpeedCmPerSec)
{
	U.Pos = FVector(P.X, P.Y, 0.6f);
	U.Yaw = FRotator::NormalizeAxis(YawDeg);
	U.Speed = SpeedCmPerSec;
	U.Z = 0.6f;
	if (U.Root)
	{
		U.Root->SetWorldLocationAndRotation(FVector(U.Pos.X, U.Pos.Y, U.Z), FRotator(0.f, U.Yaw, 0.f));
	}
}

void ASignatureTraffic::SetupPoliceBeats()
{
	if (!Unit.Root)
	{
		return;
	}
	auto N = [this](float Xm, float Ym) { return FindOrAddPoliceNode(FVector2D(Xm * 100.f, Ym * 100.f)); };
	// Centre loop, counter-clockwise: south down the east side, west along the south, north up
	// the west side, east along the north. The unit starts on the first leg behind the rider.
	Unit.PatrolBeat = { N(36.f, 36.f), N(36.f, -36.f), N(-36.f, -36.f), N(-36.f, 36.f) };

	bool bAllValid = Unit.PatrolBeat.Num() >= 2;
	for (int32 i = 0; i < Unit.PatrolBeat.Num() && bAllValid; ++i)
	{
		if (FindPoliceEdge(Unit.PatrolBeat[i], Unit.PatrolBeat[(i + 1) % Unit.PatrolBeat.Num()]) == INDEX_NONE)
		{
			bAllValid = false;
		}
	}
	if (!bAllValid)
	{
		Unit.PatrolBeat.Reset();
	}
}

void ASignatureTraffic::ResetPolicePursuit(const FVector2D& PawnXY)
{
	bChaseActive = false;
	bAwaitingDispatch = false;
	PursuitCooldown = 0.f;
	ChaseTime = 0.f;
	EvadeProgress = 0.f;
	bEvading = false;
	SightTime = 0.f;
	NearMissCooldownLeft = 0.f;

	Unit.Role = EPoliceRole::Patrol;
	Unit.bHasRoute = false;
	Unit.Route = FPoliceRoutePath();
	Unit.RouteS = 0.f;
	Unit.RoutePatrolLeg = -1;
	Unit.PatrolLeg = 0;
	Unit.ReplanTimer = 0.f;
	Unit.StuckTimer = 0.f;
	Unit.StuckRecoveries = 0;
	Unit.RecoverTimer = 0.f;
	Unit.ReadyTimer = 0.f;
	Unit.GrillCooldown = 0.f;
	Unit.bGrillTouching = false;
	Unit.ChaseTargetEdge = INDEX_NONE;
	Unit.ChaseTargetProgress = 0.f;
	Unit.PendingTargetEdge = INDEX_NONE;
	Unit.PendingTargetTime = 0.f;
	ResetPoliceTrail();

	if (!Unit.Root || PoliceNodes.Num() == 0)
	{
		return;
	}

	auto NodeAt = [this](float Xm, float Ym) { return FindOrAddPoliceNode(FVector2D(Xm * 100.f, Ym * 100.f)); };
	// Starts on the southbound lane behind the rider spawn: edge (36,108) -> (36,36), progress 6800 = y 40 m.
	const int32 E = FindPoliceEdge(NodeAt(36.f, 108.f), NodeAt(36.f, 36.f));
	if (E != INDEX_NONE)
	{
		const float P = FMath::Clamp(kPoliceUnitStartProgress, 140.f, PoliceEdges[E].Length - 140.f);
		SetUnitPose(Unit, LanePoint(E, P), FMath::RadiansToDegrees(FMath::Atan2(PoliceEdges[E].Dir.Y, PoliceEdges[E].Dir.X)), kPolicePatrolSpeed);
	}
	const float Gap = FVector2D::Distance(FVector2D(Unit.Pos.X, Unit.Pos.Y), PawnXY);
	UE_LOG(LogTemp, Display, TEXT("[SignatureTraffic] police reset: unitA=%.0fcm behind rider (single cruiser)"), Gap);
}

bool ASignatureTraffic::ComputeBikeLaneTarget(const FVector2D& BikePos, const FVector2D& BikeVel, const FVector2D& BikeFwd,
	int32& OutEdge, float& OutProgress, bool& bOutOffRoad) const
{
	const FVector2D Pref = BikeVel.SizeSquared() > 2500.f ? BikeVel.GetSafeNormal() : BikeFwd.GetSafeNormal();
	if (Pref.IsNearlyZero())
	{
		return false;
	}
	int32 e = INDEX_NONE;
	float p = 0.f;
	float d = 0.f;
	if (!ProjectToLane(BikePos, Pref, true, e, p, d) || !PoliceEdges.IsValidIndex(e))
	{
		return false;
	}
	bOutOffRoad = d > FMath::Max(0.f, OffRoadLaneDist);
	const float Look = FMath::Clamp(BikeVel.Size() * 0.8f, 350.f, 1100.f);

	int32 TgtEdge = e;
	float TgtProgress = p;
	if (bOutOffRoad)
	{
		// Aim for the road point ahead of the rider's heading (where the road continues), not the
		// curb at their feet, so the cruiser keeps rolling toward the next junction instead of parking.
		int32 AheadEdge = INDEX_NONE;
		float AheadProgress = 0.f;
		float AheadDist = 0.f;
		const FVector2D Ahead = BikePos + Pref * kPoliceOffRoadLookahead;
		if (ProjectToLane(Ahead, Pref, true, AheadEdge, AheadProgress, AheadDist) && PoliceEdges.IsValidIndex(AheadEdge))
		{
			TgtEdge = AheadEdge;
			TgtProgress = AheadProgress;
		}
		else
		{
			TgtProgress = p + Look;
		}
	}

	const float L = PoliceEdges[TgtEdge].Length;
	OutEdge = TgtEdge;
	OutProgress = FMath::Clamp(TgtProgress + (bOutOffRoad ? 0.f : Look), kPoliceTurnMargin, FMath::Max(kPoliceTurnMargin, L - kPoliceTurnMargin));
	return true;
}

bool ASignatureTraffic::ComputeDispatchPose(const FVector2D& BikePos, const FVector2D& BikeVel, const FVector2D& BikeFwd,
	FVector2D& OutPos, float& OutYaw) const
{
	const FVector2D Pref = BikeVel.SizeSquared() > 2500.f ? BikeVel.GetSafeNormal() : BikeFwd.GetSafeNormal();
	if (Pref.IsNearlyZero())
	{
		return false;
	}
	int32 e = INDEX_NONE;
	float p = 0.f;
	float d = 0.f;
	if (!ProjectToLane(BikePos, Pref, true, e, p, d) || !PoliceEdges.IsValidIndex(e))
	{
		return false;
	}
	const FPoliceLaneEdge& E = PoliceEdges[e];
	const float Back = FMath::Max(0.f, DispatchBackDist);

	if (p >= Back + 150.f)
	{
		OutPos = LanePoint(e, p - Back);
		OutYaw = FMath::RadiansToDegrees(FMath::Atan2(E.Dir.Y, E.Dir.X));
		return true;
	}

	// Rider is near the start of their lane edge: reach back across the intersection onto the
	// straightest incoming edge (prefer straight-through so the dispatched car has clear line of sight).
	const float BackOnPrev = Back - p;
	int32 Best = INDEX_NONE;
	float BestDot = -2.f;
	for (int32 i = 0; i < PoliceEdges.Num(); ++i)
	{
		if (i == E.Reverse || BlockedPoliceEdges.Contains(i))
		{
			continue;
		}
		const FPoliceLaneEdge& In = PoliceEdges[i];
		if (In.To != E.From)
		{
			continue;
		}
		const float Dot = FVector2D::DotProduct(In.Dir, E.Dir);
		if (Dot > BestDot)
		{
			BestDot = Dot;
			Best = i;
		}
	}
	if (Best != INDEX_NONE)
	{
		const FPoliceLaneEdge& In = PoliceEdges[Best];
		const float Margin = FMath::Min(kPoliceTurnMargin, In.Length * 0.35f);
		const float Prog = FMath::Clamp(In.Length - (BackOnPrev + 150.f), Margin, FMath::Max(Margin, In.Length - Margin));
		OutPos = LanePoint(Best, Prog);
		OutYaw = FMath::RadiansToDegrees(FMath::Atan2(In.Dir.Y, In.Dir.X));
		return true;
	}
	return false;
}

// ============================================================================================
// Single-cruiser pursuit state machine
// ============================================================================================

int32 ASignatureTraffic::GetPressureLevel() const
{
	if (ChaseTime >= FMath::Max(1.f, ChasePressure3Time))
	{
		return 3;
	}
	if (ChaseTime >= FMath::Max(0.5f, ChasePressure2Time))
	{
		return 2;
	}
	return 1;
}

void ASignatureTraffic::GetPressureSpeeds(float& OutTopSpeed, float& OutCornerSpeed) const
{
	const int32 P = GetPressureLevel();
	OutTopSpeed = P >= 3 ? ChaseTopSpeed3 : (P == 2 ? ChaseTopSpeed2 : ChaseTopSpeed1);
	OutCornerSpeed = P >= 3 ? ChaseCornerSpeed3 : (P == 2 ? ChaseCornerSpeed2 : ChaseCornerSpeed1);
}

void ASignatureTraffic::SpotUnit(ASignatureBikePawn* Bike, const TCHAR* Reason)
{
	if (!Unit.Root || bChaseActive || Unit.Role != EPoliceRole::Patrol)
	{
		return;
	}
	Unit.Role = EPoliceRole::Ready;
	Unit.ReadyTimer = FMath::Max(0.f, SpotBeatTime);
	Unit.GrillCooldown = 0.f;
	Unit.bGrillTouching = false;
	Unit.RecoverTimer = 0.f;
	Unit.ReplanTimer = 0.f;
	Unit.ChaseTargetEdge = INDEX_NONE;
	Unit.ChaseTargetProgress = 0.f;
	Unit.PendingTargetEdge = INDEX_NONE;
	Unit.PendingTargetTime = 0.f;
	SightTime = 0.f;
	// Start a fresh rider trail from the moment the cruiser spots them.
	ResetPoliceTrail();

	const float Dist = Bike ? FVector::Dist2D(Unit.Pos, Bike->GetActorLocation()) : 0.f;
	if (Bike)
	{
		Bike->ShowPopup(TEXT("SPOTTED!"), FLinearColor(1.f, 0.72f, 0.22f, 1.f), 1.0f);
	}
	UE_LOG(LogTemp, Display, TEXT("[SignatureTraffic] police SPOTTED unit=1 dist=%.0f ready=%.2fs reason=%s"),
		Dist, Unit.ReadyTimer, Reason);
}

void ASignatureTraffic::StartChase(ASignatureBikePawn* Bike, const TCHAR* Reason)
{
	if (!Unit.Root)
	{
		return;
	}
	Unit.Role = EPoliceRole::Chase;
	Unit.ReadyTimer = 0.f;
	Unit.RecoverTimer = 0.f;
	Unit.ReplanTimer = 0.f;
	Unit.StuckTimer = 0.f;
	Unit.bGrillTouching = false;
	Unit.RoutePatrolLeg = -1;
	Unit.ChaseTargetEdge = INDEX_NONE;
	Unit.ChaseTargetProgress = 0.f;
	Unit.PendingTargetEdge = INDEX_NONE;
	Unit.PendingTargetTime = 0.f;

	bChaseActive = true;
	bAwaitingDispatch = false;
	EvadeProgress = 0.f;
	bEvading = false;
	ChaseTime = 0.f;
	SightTime = 0.f;
	NearMissCooldownLeft = 0.f;

	const float Dist = Bike ? FVector::Dist2D(Unit.Pos, Bike->GetActorLocation()) : 0.f;
	if (Bike)
	{
		Bike->ShowPopup(TEXT("POLICE CHASE!"), FLinearColor(1.f, 0.32f, 0.28f, 1.f), 1.0f);
	}
	UE_LOG(LogTemp, Display, TEXT("[SignatureTraffic] police chase STARTED unit=1 reason=%s dist=%.0f"), Reason, Dist);
}

void ASignatureTraffic::EndChase(ASignatureBikePawn* Bike, const TCHAR* Reason)
{
	if (!bChaseActive)
	{
		return;
	}
	const int32 Pressure = GetPressureLevel();
	bChaseActive = false;
	Unit.Role = EPoliceRole::Patrol;
	Unit.PatrolLeg = 0;
	Unit.RoutePatrolLeg = -1;
	Unit.RecoverTimer = 0.f;
	Unit.ReadyTimer = 0.f;
	Unit.ReplanTimer = 0.f;
	Unit.bGrillTouching = false;
	Unit.GrillCooldown = 0.f;
	Unit.ChaseTargetEdge = INDEX_NONE;
	Unit.ChaseTargetProgress = 0.f;
	Unit.PendingTargetEdge = INDEX_NONE;
	Unit.PendingTargetTime = 0.f;
	Unit.Speed = FMath::Min(Unit.Speed, kPolicePatrolSpeed * 1.35f);
	ResetPoliceTrail();
	ChaseTime = 0.f;
	EvadeProgress = 0.f;
	bEvading = false;
	SightTime = 0.f;
	NearMissCooldownLeft = 0.f;
	bAwaitingDispatch = true;
	PursuitCooldown = FMath::Max(0.f, DispatchCooldown);

	if (Bike)
	{
		Bike->OnPoliceEscapeReward(Pressure);
	}
	UE_LOG(LogTemp, Display, TEXT("[SignatureTraffic] police ESCAPED reason=%s pressure=%d nextDispatch=%.1fs"),
		Reason, Pressure, PursuitCooldown);
}

void ASignatureTraffic::DispatchUnit(ASignatureBikePawn* Bike)
{
	if (!Unit.Root || !Bike)
	{
		return;
	}
	const FVector PawnLoc = Bike->GetActorLocation();
	const FVector Vel3 = Bike->State.Velocity;
	const FVector Fwd3 = Bike->GetActorForwardVector();
	FVector2D P = FVector2D(Unit.Pos.X, Unit.Pos.Y);
	float Yaw = Unit.Yaw;
	// Re-enter at the rider's own pace (rolling dispatch) so the re-acquisition is a chase, not a
	// standing start that bleeds 30 m before the cruiser is up to speed.
	const float RollingSpeed = FMath::Clamp(FVector(Vel3.X, Vel3.Y, 0.f).Size(), 0.f, FMath::Max(0.f, MaxChaseSpeed));
	if (ComputeDispatchPose(FVector2D(PawnLoc.X, PawnLoc.Y), FVector2D(Vel3.X, Vel3.Y), FVector2D(Fwd3.X, Fwd3.Y), P, Yaw))
	{
		SetUnitPose(Unit, P, Yaw, RollingSpeed);
	}
	Unit.Route = FPoliceRoutePath();
	Unit.RouteS = 0.f;
	Unit.bHasRoute = false;
	Unit.RoutePatrolLeg = -1;
	Unit.PatrolLeg = 0;
	Unit.ReplanTimer = 0.f;
	Unit.StuckTimer = 0.f;
	Unit.Role = EPoliceRole::Patrol;
	Unit.GrillCooldown = 0.f;
	Unit.bGrillTouching = false;
	Unit.ChaseTargetEdge = INDEX_NONE;
	Unit.PendingTargetEdge = INDEX_NONE;
	SightTime = 0.f;
	ResetPoliceTrail();
	UE_LOG(LogTemp, Display, TEXT("[SignatureTraffic] police dispatch unit=1 gap=%.0fcm"), FVector::Dist2D(Unit.Pos, PawnLoc));
}

void ASignatureTraffic::UpdateDetection(float Dt, const FVector& PawnLoc, ASignatureBikePawn* Bike)
{
	if (!Unit.Root || bChaseActive || bAwaitingDispatch || Unit.Role != EPoliceRole::Patrol)
	{
		return;
	}
	if (PursuitCooldown > 0.f)
	{
		SightTime = 0.f;
		return;
	}
	const float Dist = FVector::Dist2D(Unit.Pos, PawnLoc);
	const bool bInRange = Dist > 1.f && Dist <= FMath::Max(0.f, SpotRange);
	bool bSee = false;
	if (bInRange)
	{
		bSee = HasLineOfSight(Unit.Pos + FVector(0.f, 0.f, 105.f), PawnLoc + FVector(0.f, 0.f, 25.f), nullptr, Bike);
	}
	if (bSee)
	{
		SightTime += Dt;
		if (SightTime >= FMath::Max(0.f, SpotHoldTime))
		{
			SpotUnit(Bike, TEXT("sighting"));
		}
	}
	else
	{
		SightTime = FMath::Max(0.f, SightTime - Dt * 3.f);
	}
}

void ASignatureTraffic::UpdatePatrolUnit(FPoliceUnit& U, float Dt)
{
	if (U.PatrolBeat.Num() < 2)
	{
		DriveUnit(U, Dt, 0.f, kPolicePatrolAccel, kPoliceBrakeDecel, false, kPolicePatrolCornerSpeed);
		return;
	}
	const int32 BeatN = U.PatrolBeat.Num();
	auto LegTarget = [this, &U, BeatN](int32 Leg, int32& OutEdge, float& OutProgress) -> bool
	{
		const int32 E = FindPoliceEdge(U.PatrolBeat[Leg], U.PatrolBeat[(Leg + 1) % BeatN]);
		if (E == INDEX_NONE || BlockedPoliceEdges.Contains(E))
		{
			return false;
		}
		OutEdge = E;
		const float L = PoliceEdges[E].Length;
		OutProgress = FMath::Clamp(L - kPolicePatrolTargetBack, kPoliceTurnMargin, FMath::Max(kPoliceTurnMargin, L - kPoliceTurnMargin));
		return true;
	};
	int32 LegEdge = INDEX_NONE;
	float LegProgress = 0.f;
	if (!LegTarget(U.PatrolLeg, LegEdge, LegProgress))
	{
		U.PatrolLeg = (U.PatrolLeg + 1) % BeatN;
		U.ReplanTimer = 0.f;
		LegTarget(U.PatrolLeg, LegEdge, LegProgress);
	}

	if (U.bHasRoute && U.RoutePatrolLeg == U.PatrolLeg && U.Route.Length - U.RouteS < 170.f)
	{
		U.PatrolLeg = (U.PatrolLeg + 1) % BeatN;
		U.RoutePatrolLeg = -1;
		U.ReplanTimer = 0.f;
		LegTarget(U.PatrolLeg, LegEdge, LegProgress);
	}

	U.ReplanTimer -= Dt;
	if (U.ReplanTimer <= 0.f)
	{
		U.ReplanTimer = kPolicePatrolReplanInterval;
		int32 CurEdge = INDEX_NONE;
		float CurProgress = 0.f;
		if (LegEdge != INDEX_NONE && FindCurrentStraight(U, CurEdge, CurProgress))
		{
			FPoliceRoutePath NewRoute;
			if (BuildPoliceRoute(U, CurEdge, CurProgress, LegEdge, LegProgress, NewRoute))
			{
				U.Route = MoveTemp(NewRoute);
				U.RouteS = 0.f;
				U.bHasRoute = true;
				U.RoutePatrolLeg = U.PatrolLeg;
				U.StuckTimer = 0.f;
			}
		}
	}

	DriveUnit(U, Dt, kPolicePatrolSpeed, kPolicePatrolAccel, kPoliceBrakeDecel, true, kPolicePatrolCornerSpeed);
	if (U.StuckTimer > kPoliceStuckTime)
	{
		++U.StuckRecoveries;
		U.StuckTimer = 0.f;
		U.ReplanTimer = 0.f;
		UE_LOG(LogTemp, Display, TEXT("[SignatureTraffic] patrol route restarted (recovery=%d)"), U.StuckRecoveries);
	}
}

// ============================================================================================
// Pursuit trail following + lane-graph fallback
// ============================================================================================

void ASignatureTraffic::ResetPoliceTrail()
{
	FPoliceUnit& U = Unit;
	U.Trail.Reset();
	U.bTrailSampled = false;
	U.TrailLastSample = FVector2D::ZeroVector;
	U.TrailTime = 0.f;
	U.TrailSegment = 0;
	U.TrailCursor = 0;
	U.bTrailDriving = false;
	U.TrailBlockedTimer = 0.f;
	U.TrailReverseTimer = 0.f;
	U.TrailGraphHold = 0.f;
	U.SurgeCooldown = 0.f;
	U.SurgeTime = 0.f;
	U.StillTime = 0.f;
	U.ChaseDesiredSpeed = 0.f;
	U.ChaseGapNow = 0.f;
	U.TrailTarget = FVector2D::ZeroVector;
	U.TrailYawErrDeg = 0.f;
}

float ASignatureTraffic::DistanceToLaneNetwork(const FVector2D& Pos) const
{
	float Best = 1e18f;
	for (int32 e = 0; e < PoliceEdges.Num(); ++e)
	{
		const FPoliceLaneEdge& E = PoliceEdges[e];
		if (!PoliceNodes.IsValidIndex(E.From))
		{
			continue;
		}
		const FVector2D Rel = Pos - PoliceNodes[E.From].Pos;
		const float S = FMath::Clamp(FVector2D::DotProduct(Rel, E.Dir), 0.f, E.Length);
		const FVector2D LP = PoliceNodes[E.From].Pos + E.Dir * S + E.Right * kPoliceLaneOffset;
		Best = FMath::Min(Best, FVector2D::Distance(Pos, LP));
	}
	return Best;
}

bool ASignatureTraffic::IsTrailPointDrivable(const FVector2D& Pos, float YawDeg) const
{
	if (PoliceEdges.Num() == 0)
	{
		return false;
	}
	bool bInIntersection = false;
	for (const FPoliceLaneNode& N : PoliceNodes)
	{
		if (FMath::Abs(Pos.X - N.Pos.X) <= kPoliceTrailNodeHalf && FMath::Abs(Pos.Y - N.Pos.Y) <= kPoliceTrailNodeHalf)
		{
			bInIntersection = true;
			break;
		}
	}
	if (!bInIntersection && DistanceToLaneNetwork(Pos) > kPoliceTrailRoadDist)
	{
		return false;
	}
	return ValidateCarPose(Pos, YawDeg);
}

void ASignatureTraffic::UpdatePoliceTrail(float Dt, const FVector2D& BikePos, const FVector2D& BikeVel, const FVector2D& BikeFwd)
{
	FPoliceUnit& U = Unit;
	U.TrailTime += Dt;

	int32 Drop = 0;
	while (Drop < U.Trail.Num() && U.TrailTime - U.Trail[Drop].Time > kPoliceTrailMaxAge)
	{
		++Drop;
	}
	if (Drop > 0)
	{
		U.Trail.RemoveAt(0, Drop);
		U.TrailCursor = FMath::Max(0, U.TrailCursor - Drop);
	}
	if (U.Trail.Num() == 0)
	{
		U.TrailCursor = 0;
	}
	else
	{
		U.TrailCursor = FMath::Clamp(U.TrailCursor, 0, U.Trail.Num() - 1);
	}

	if (!U.bTrailSampled)
	{
		const FVector2D Dir = BikeVel.SizeSquared() > 400.f ? BikeVel.GetSafeNormal() : BikeFwd.GetSafeNormal();
		if (!Dir.IsNearlyZero())
		{
			const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X));
			if (IsTrailPointDrivable(BikePos, Yaw))
			{
				FPoliceUnit::FPoliceTrailPoint P;
				P.Pos = BikePos;
				P.Time = U.TrailTime;
				P.bBreakBefore = U.Trail.Num() > 0;
				if (P.bBreakBefore)
				{
					++U.TrailSegment;
				}
				U.Trail.Add(P);
				U.bTrailSampled = true;
			}
		}
		U.TrailLastSample = BikePos;
		return;
	}

	const FVector2D Travel = BikePos - U.TrailLastSample;
	const float Travelled = Travel.Size();
	if (Travelled < kPoliceTrailSampleDist)
	{
		return;
	}
	const FVector2D Dir = Travel / FMath::Max(1.f, Travelled);
	const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X));
	if (IsTrailPointDrivable(BikePos, Yaw))
	{
		// While the rider is on drivable road the trail stays unbroken; a stretch spent off-road
		// (ramp, deck, sidewalk cut) starts a new segment that the chaser reaches via the lane graph.
		const bool bPrevStale = U.Trail.Num() == 0
			|| (U.TrailTime - U.Trail.Last().Time) > 0.8f
			|| FVector2D::Distance(U.Trail.Last().Pos, BikePos) > kPoliceTrailSampleDist * 3.5f;
		FPoliceUnit::FPoliceTrailPoint P;
		P.Pos = BikePos;
		P.Time = U.TrailTime;
		P.bBreakBefore = bPrevStale;
		if (bPrevStale)
		{
			++U.TrailSegment;
		}
		U.Trail.Add(P);
	}
	U.TrailLastSample = BikePos;
}

bool ASignatureTraffic::CollectTrailPath(const FVector2D& CarPos, const FVector2D& BikePos, bool bBikeDrivable,
	TArray<FVector2D>& OutPath, float& OutNearestDist, bool& bOutEndsAtBike)
{
	FPoliceUnit& U = Unit;
	OutPath.Reset();
	OutNearestDist = 1e18f;
	bOutEndsAtBike = false;
	const int32 N = U.Trail.Num();
	if (N == 0)
	{
		return false;
	}

	// Nearest crumb at or after the cursor. The cursor only moves forward, so a U-turn (where the
	// return leg lies on top of the outbound leg) can never flip the target back up the old leg.
	int32 Near = FMath::Clamp(U.TrailCursor, 0, N - 1);
	float Best = 1e18f;
	for (int32 i = Near; i < N; ++i)
	{
		const float D = FVector2D::DistSquared(U.Trail[i].Pos, CarPos);
		if (D <= Best)
		{
			Best = D;
			Near = i;
		}
	}
	U.TrailCursor = Near;
	OutNearestDist = FMath::Sqrt(Best);
	OutPath.Add(U.Trail[Near].Pos);

	// Follow the connected run forward until the trail's latest point.
	bool bBreakAhead = false;
	for (int32 i = Near + 1; i < N; ++i)
	{
		if (U.Trail[i].bBreakBefore)
		{
			bBreakAhead = true;
			break;
		}
		OutPath.Add(U.Trail[i].Pos);
	}
	if (!bBreakAhead && bBikeDrivable)
	{
		// The path reached the head of the trail and the rider is on drivable road right now, so
		// the live rider position is the end of the trail (even if they stopped between crumbs).
		if (FVector2D::Distance(OutPath.Last(), BikePos) > 12.f)
		{
			OutPath.Add(BikePos);
		}
		bOutEndsAtBike = true;
	}
	return true;
}

bool ASignatureTraffic::FindNewestTrailEntry(const FVector2D& CarPos, FVector2D& OutEntry, float& OutDist) const
{
	const FPoliceUnit& U = Unit;
	OutDist = 1e18f;
	if (U.Trail.Num() == 0)
	{
		return false;
	}
	// Segment boundaries are flagged by bBreakBefore on the first crumb of the new run.
	int32 Start = 0;
	for (int32 i = U.Trail.Num() - 1; i >= 1; --i)
	{
		if (U.Trail[i].bBreakBefore)
		{
			Start = i;
			break;
		}
	}
	Start = FMath::Clamp(FMath::Max(Start, U.TrailCursor), 0, U.Trail.Num() - 1);
	int32 Best = Start;
	for (int32 i = Start; i < U.Trail.Num(); ++i)
	{
		const float D = FVector2D::DistSquared(U.Trail[i].Pos, CarPos);
		if (D < OutDist)
		{
			OutDist = D;
			Best = i;
		}
	}
	OutEntry = U.Trail[Best].Pos;
	OutDist = FMath::Sqrt(OutDist);
	return true;
}

float ASignatureTraffic::GetChaseTopSpeed(float Gap) const
{
	float Top = 0.f;
	float Corner = 0.f;
	GetPressureSpeeds(Top, Corner);
	const float BandGap = FMath::Max(0.f, RubberBandGap);
	if (Gap > BandGap && RubberBandExtraSpeed > 0.f)
	{
		Top += RubberBandExtraSpeed * FMath::Clamp((Gap - BandGap) / 1000.f, 0.f, 1.f);
	}
	return FMath::Clamp(Top, 0.f, FMath::Max(100.f, MaxChaseSpeed));
}

float ASignatureTraffic::TrailCornerSpeedLimit(const FPoliceUnit& U, const TArray<FVector2D>& Path, float CornerSpeed) const
{
	if (Path.Num() < 3)
	{
		return 1e9f;
	}
	const FVector2D Car2D(U.Pos.X, U.Pos.Y);
	auto SampleYawAt = [&Car2D, &Path](float Dist) -> float
	{
		float Acc = FVector2D::Distance(Car2D, Path[0]);
		if (Dist <= Acc || Path.Num() < 2)
		{
			return FMath::RadiansToDegrees(FMath::Atan2(Path[0].Y - Car2D.Y, Path[0].X - Car2D.X));
		}
		for (int32 i = 1; i < Path.Num(); ++i)
		{
			const float Seg = FVector2D::Distance(Path[i - 1], Path[i]);
			if (Acc + Seg >= Dist)
			{
				return FMath::RadiansToDegrees(FMath::Atan2(Path[i].Y - Path[i - 1].Y, Path[i].X - Path[i - 1].X));
			}
			Acc += Seg;
		}
		const int32 L = Path.Num() - 1;
		return FMath::RadiansToDegrees(FMath::Atan2(Path[L].Y - Path[L - 1].Y, Path[L].X - Path[L - 1].X));
	};

	// Corner speed profile: find where the path starts to bend and brake down to the corner
	// speed in time (v^2 = v_corner^2 + 2 a d), instead of discovering the turn too late.
	const float LookAhead = FMath::Clamp(FMath::Abs(U.Speed) * 1.15f + 500.f, 520.f, 2400.f);
	const float RefYaw = SampleYawAt(180.f);
	float MaxTurn = 0.f;
	float FirstTurnDist = -1.f;
	for (float D = 240.f; D <= LookAhead + 0.5f; D += 120.f)
	{
		const float Turn = FMath::Abs(FMath::FindDeltaAngleDegrees(RefYaw, SampleYawAt(D)));
		if (Turn > 8.f && FirstTurnDist < 0.f)
		{
			FirstTurnDist = D;
		}
		MaxTurn = FMath::Max(MaxTurn, Turn);
	}
	if (FirstTurnDist < 0.f)
	{
		return 1e9f;
	}
	float CornerLimit = 1e9f;
	if (MaxTurn > 30.f)
	{
		CornerLimit = CornerSpeed;
	}
	else if (MaxTurn > 10.f)
	{
		CornerLimit = FMath::Lerp(CornerSpeed * 2.2f, CornerSpeed, (MaxTurn - 10.f) / 20.f);
	}
	else
	{
		return 1e9f;
	}
	const float Approach = FMath::Max(0.f, FirstTurnDist - 200.f);
	return FMath::Sqrt(CornerLimit * CornerLimit + 2.f * kPoliceCornerApproachDecel * Approach);
}

void ASignatureTraffic::DriveTrailPursuit(FPoliceUnit& U, float Dt, float DesiredSpeed, float Accel, float BrakeDecel,
	float CornerSpeed, const TArray<FVector2D>& Path)
{
	auto MoveToward = [](float Cur, float Target, float MaxStep)
	{
		return (Cur < Target) ? FMath::Min(Target, Cur + MaxStep) : FMath::Max(Target, Cur - MaxStep);
	};
	if (Path.Num() == 0 || Dt <= 0.f)
	{
		return;
	}
	const FVector2D Car2D(U.Pos.X, U.Pos.Y);
	const float SpeedNow = FMath::Max(0.f, U.Speed);

	// Pure pursuit: aim at a look-ahead point along the rider's trail.
	const float LookDist = FMath::Clamp(280.f + SpeedNow * 0.34f, 420.f, 900.f);
	FVector2D Target = Path[0];
	{
		float Acc = FVector2D::Distance(Car2D, Path[0]);
		if (Acc < LookDist)
		{
			for (int32 i = 1; i < Path.Num(); ++i)
			{
				const float Seg = FVector2D::Distance(Path[i - 1], Path[i]);
				if (Acc + Seg >= LookDist)
				{
					Target = FMath::Lerp(Path[i - 1], Path[i], (LookDist - Acc) / FMath::Max(1.f, Seg));
					break;
				}
				Acc += Seg;
				Target = Path[i];
			}
		}
	}
	const FVector2D ToTarget = Target - Car2D;
	float YawErrDeg = 0.f;
	if (ToTarget.SizeSquared() > 16.f)
	{
		YawErrDeg = FMath::FindDeltaAngleDegrees(U.Yaw, FMath::RadiansToDegrees(FMath::Atan2(ToTarget.Y, ToTarget.X)));
	}
	U.TrailTarget = Target;
	U.TrailYawErrDeg = YawErrDeg;

	// Slow hard for sharp heading errors (target swung behind / corner overshoot) so the car can
	// pivot into a U-turn instead of sailing past the rider.
	float Desired = FMath::Max(0.f, DesiredSpeed);
	float BrakeUse = FMath::Max(0.f, BrakeDecel);
	const float AbsErr = FMath::Abs(YawErrDeg);
	if (AbsErr > 100.f)
	{
		Desired = FMath::Min(Desired, 380.f);
		BrakeUse = FMath::Max(BrakeUse, 1700.f);
	}
	else if (AbsErr > 55.f)
	{
		Desired = FMath::Min(Desired, 700.f);
		BrakeUse = FMath::Max(BrakeUse, 1200.f);
	}
	else if (AbsErr > 28.f)
	{
		Desired = FMath::Min(Desired, 1250.f);
	}
	Desired = FMath::Min(Desired, TrailCornerSpeedLimit(U, Path, CornerSpeed));
	if (U.TrailBlockedTimer > 0.02f)
	{
		Desired = FMath::Min(Desired, 250.f);
	}

	const float Rate = Desired > SpeedNow ? FMath::Max(0.f, Accel) : BrakeUse;
	U.Speed = MoveToward(SpeedNow, Desired, Rate * FMath::Max(0.f, Dt));

	// Yaw rate limited like a car: tight enough for a road U-turn at low speed, calmer at speed.
	if (U.Speed > 20.f)
	{
		const float MinRadius = kPoliceMinTurnRadius + FMath::Max(0.f, U.Speed - 400.f) * 0.8f;
		const float MaxYawRate = FMath::Min(kPoliceMaxYawRate, U.Speed / FMath::Max(1.f, MinRadius));
		const float YawStep = FMath::Clamp(FMath::DegreesToRadians(YawErrDeg) * 7.f, -MaxYawRate, MaxYawRate) * Dt;
		U.Yaw = FRotator::NormalizeAxis(U.Yaw + FMath::RadiansToDegrees(YawStep));
	}

	const float Advance = FMath::Max(0.f, U.Speed) * Dt;
	if (Advance > 1e-4f)
	{
		const float R = FMath::DegreesToRadians(U.Yaw);
		const FVector2D Fwd(FMath::Cos(R), FMath::Sin(R));
		const FVector2D Cand = Car2D + Fwd * Advance;
		if (ValidateCarPose(Cand, U.Yaw))
		{
			U.Pos = FVector(Cand.X, Cand.Y, U.Z);
			U.StuckTimer = 0.f;
		}
		else
		{
			// The footprint check caught a wall / parked car / pole the trail brushed past: bleed
			// speed, and if we stay wedged the caller backs straight out and re-routes.
			U.Speed = FMath::Max(0.f, U.Speed * 0.4f - 900.f * Dt);
		}
	}
}

void ASignatureTraffic::UpdateReadyUnit(FPoliceUnit& U, float Dt, ASignatureBikePawn* Bike)
{
	// Warning beat: already closing on the rider at full chase pace before the siren goes live.
	bool bSee = false;
	float Dist = 1e18f;
	bool bOffRoad = false;
	UpdateChaseUnit(U, Dt, Bike, ChaseCornerSpeed1, bSee, Dist, bOffRoad);
}

void ASignatureTraffic::UpdateChaseUnit(FPoliceUnit& U, float Dt, ASignatureBikePawn* Bike, float CornerSpeed,
	bool& bOutCanSee, float& OutDist, bool& bOutOffRoad)
{
	const FVector PawnLoc = Bike->GetActorLocation();
	const FVector2D Pawn2D(PawnLoc.X, PawnLoc.Y);
	const FVector BikeVel3 = Bike->State.Velocity;
	const FVector2D BikeVel(BikeVel3.X, BikeVel3.Y);
	const float BikeSpeed = BikeVel.Size();
	FVector BikeFwd3 = Bike->GetActorForwardVector();
	BikeFwd3.Z = 0.f;
	const FVector2D BikeFwd = FVector2D(BikeFwd3.X, BikeFwd3.Y).GetSafeNormal();
	const FVector2D Car2D(U.Pos.X, U.Pos.Y);
	const float YawRad = FMath::DegreesToRadians(U.Yaw);
	const FVector2D CarFwd(FMath::Cos(YawRad), FMath::Sin(YawRad));
	const FVector2D ToBike2 = Pawn2D - Car2D;
	const float Gap = ToBike2.Size();
	U.ChaseGapNow = Gap;

	UpdatePoliceTrail(Dt, Pawn2D, BikeVel, BikeFwd);
	const float LaneDist = DistanceToLaneNetwork(Pawn2D);
	const float BikeYawDeg = FMath::RadiansToDegrees(FMath::Atan2(BikeFwd.Y, BikeFwd.X));
	const bool bBikeDrivable = IsTrailPointDrivable(Pawn2D, BikeYawDeg);
	bOutOffRoad = !bBikeDrivable || LaneDist > FMath::Max(1.f, OffRoadLaneDist);
	OutDist = Gap;
	bOutCanSee = HasLineOfSight(U.Pos + FVector(0.f, 0.f, 105.f), PawnLoc + FVector(0.f, 0.f, 25.f), nullptr, Bike);

	// ---- reverse recovery: back straight out of a wedge, then hold a graph route briefly
	if (U.TrailReverseTimer > 0.f)
	{
		U.TrailReverseTimer = FMath::Max(0.f, U.TrailReverseTimer - Dt);
		const FVector2D Cand = Car2D - CarFwd * kPoliceReverseSpeed * Dt;
		if (ValidateCarPose(Cand, U.Yaw))
		{
			U.Pos = FVector(Cand.X, Cand.Y, U.Z);
		}
		else
		{
			U.TrailReverseTimer = 0.f;
		}
		U.Speed = 0.f;
		U.TrailBlockedTimer = 0.f;
		U.TrailGraphHold = kPoliceTrailGraphHold;
		if (U.TrailReverseTimer <= 0.f)
		{
			U.bHasRoute = false;
			U.RouteS = 0.f;
			U.ReplanTimer = 0.f;
			U.StuckTimer = 0.f;
		}
		U.bTrailDriving = false;
		return;
	}
	U.TrailGraphHold = FMath::Max(0.f, U.TrailGraphHold - Dt);

	// ---- choose trail-following (primary) or lane-graph fallback
	TArray<FVector2D> TrailPath;
	float NearestCrumbDist = 1e18f;
	bool bEndsAtBike = false;
	const bool bHasTrail = CollectTrailPath(Car2D, Pawn2D, bBikeDrivable, TrailPath, NearestCrumbDist, bEndsAtBike);
	bool bUseTrail = false;
	if (bHasTrail && U.TrailGraphHold <= 0.f)
	{
		// Probe a point a short way along the trail: only aim straight at the trail when the
		// line of sight is clear, otherwise let the lane graph route around the block.
		FVector2D Probe = TrailPath[0];
		{
			float Acc = FVector2D::Distance(Car2D, Probe);
			for (int32 i = 1; i < TrailPath.Num() && Acc < 600.f; ++i)
			{
				Acc += FVector2D::Distance(TrailPath[i - 1], TrailPath[i]);
				Probe = TrailPath[i];
			}
		}
		const bool bPathUsable = TrailPath.Num() >= 2 || (bEndsAtBike && Gap > 250.f) || NearestCrumbDist > 250.f;
		const bool bCloseToTrail = NearestCrumbDist <= kPoliceTrailEngageDist;
		const bool bProbeLos = bEndsAtBike && Gap <= FMath::Max(1.f, kPoliceTrailLosRange)
			&& HasLineOfSight(FVector(Car2D.X, Car2D.Y, 65.f), FVector(Probe.X, Probe.Y, 65.f), nullptr, Bike);
		bUseTrail = bPathUsable && (bCloseToTrail || bProbeLos);
	}

	if (bUseTrail && TrailPath.Num() > 0)
	{
		U.bTrailDriving = true;
		U.bHasRoute = false;
		U.StuckTimer = 0.f;
		const float MaxSpeed = GetChaseTopSpeed(Gap);
		float Desired = MaxSpeed;
		float Brake = kPoliceBrakeDecel;
		if (U.RecoverTimer > 0.f)
		{
			// Brake hard after a counted grill clip so the rider is knocked clear before the next run-up.
			Desired = 0.f;
			Brake = kPoliceRecoverBrakeDecel;
			U.SurgeTime = 0.f;
		}
		else if (bEndsAtBike)
		{
			// Aggressive tailing: sit at FollowGap, then lunge to SurgeGap for a beat. Closing
			// speed is capped by a braking-distance envelope so the car never overshoots the gap.
			const bool bAligned = Gap > 1.f && FVector2D::DotProduct(CarFwd, ToBike2 / Gap) > 0.78f;
			if (U.SurgeTime > 0.f)
			{
				U.SurgeTime = FMath::Max(0.f, U.SurgeTime - Dt);
				if (Gap <= FMath::Max(280.f, SurgeGap) + 20.f)
				{
					U.SurgeTime = 0.f;
				}
			}
			else
			{
				U.SurgeCooldown = FMath::Max(0.f, U.SurgeCooldown - Dt);
				if (U.SurgeCooldown <= 0.f && bAligned && Gap > 520.f && Gap < 2400.f && BikeSpeed > 350.f)
				{
					U.SurgeTime = FMath::Max(0.1f, SurgeDuration);
					U.SurgeCooldown = FMath::Max(0.f, SurgeDuration) + FMath::Max(0.f, SurgeCooldown);
				}
			}
			// A rider who parks on the bumper for a few seconds gets pressed: the cruiser closes
			// to contact (grill clip / BUSTED meter) instead of waiting politely behind them.
			if (BikeSpeed < 160.f && Gap < 1200.f && bAligned)
			{
				U.StillTime += Dt;
			}
			else
			{
				U.StillTime = FMath::Max(0.f, U.StillTime - Dt * 2.f);
			}
			const bool bBustPress = U.StillTime > kPoliceBustPressStillTime;
			const float RestGap = (U.SurgeTime > 0.f) ? FMath::Max(260.f, SurgeGap) : FMath::Max(260.f, FollowGap);
			const float GapErr = FMath::Max(0.f, Gap - RestGap);
			const float AllowClose = FMath::Sqrt(2.f * FMath::Max(60.f, FollowBrakeDecel) * GapErr);
			if (bBustPress)
			{
				const float PressClose = FMath::Min(520.f, FMath::Sqrt(2.f * FMath::Max(60.f, FollowBrakeDecel) * FMath::Max(0.f, Gap - 80.f)));
				Desired = FMath::Clamp(BikeSpeed + PressClose, 0.f, MaxSpeed);
			}
			else if (U.SurgeTime > 0.f)
			{
				// A lunge must actually close on the rider inside the SurgeDuration window, so allow
				// a temporary overspeed above the normal chase top.
				const float LungeCap = FMath::Min(FMath::Max(100.f, MaxChaseSpeed), MaxSpeed + 260.f);
				Desired = FMath::Clamp(BikeSpeed + AllowClose, 0.f, LungeCap);
			}
			else if (Gap >= RestGap)
			{
				Desired = FMath::Clamp(BikeSpeed + AllowClose, 0.f, MaxSpeed);
			}
			else
			{
				// Inside the rest gap (after a lunge, or the rider braking): ease back out smoothly.
				Desired = FMath::Max(0.f, BikeSpeed - FMath::Min(260.f, (RestGap - Gap) * 1.4f));
			}
		}
		U.ChaseDesiredSpeed = Desired;
		DriveTrailPursuit(U, Dt, Desired, kPoliceChaseAccel, Brake, CornerSpeed, TrailPath);

		const bool bWantMove = Desired > 300.f && U.RecoverTimer <= 0.f;
		if (bWantMove && U.Speed < 40.f)
		{
			U.TrailBlockedTimer += Dt;
		}
		else
		{
			U.TrailBlockedTimer = FMath::Max(0.f, U.TrailBlockedTimer - Dt * 2.f);
		}
		if (U.TrailBlockedTimer > kPoliceTrailBlockTime)
		{
			U.TrailReverseTimer = kPoliceTrailReverseTime;
			U.TrailBlockedTimer = 0.f;
			U.TrailGraphHold = kPoliceTrailGraphHold;
			UE_LOG(LogTemp, Display, TEXT("[SignatureTraffic] police trail blocked gap=%.0f -> reverse"), Gap);
		}
		return;
	}

	// ---- lane-graph fallback: rider off drivable road, trail broken, or separated from it
	U.bTrailDriving = false;
	U.SurgeTime = 0.f;
	U.TrailBlockedTimer = FMath::Max(0.f, U.TrailBlockedTimer - Dt * 2.f);

	int32 WantedEdge = INDEX_NONE;
	float WantedProgress = 0.f;
	bool bHaveWanted = false;
	bool bWantedOffRoad = false;

	// 1) Rider on drivable road: rejoin the newest trail segment at its nearest point.
	FVector2D Entry = FVector2D::ZeroVector;
	float EntryDist = 1e18f;
	if (bBikeDrivable && FindNewestTrailEntry(Car2D, Entry, EntryDist))
	{
		const FVector2D ToEntry = Entry - Car2D;
		const bool bBehind = EntryDist > 1.f && FVector2D::DotProduct(ToEntry / EntryDist, CarFwd) < -0.2f && EntryDist < 2600.f;
		if (!bBehind)
		{
			int32 E = INDEX_NONE;
			float P = 0.f;
			float D = 0.f;
			// Prefer the lane travelling the way the rider is heading, so the entry point maps to the
			// lane the chaser can actually approach from (not the opposite-direction lane).
			const FVector2D BikeDir = BikeSpeed > 70.f ? BikeVel / BikeSpeed : BikeFwd;
			if (ProjectToLane(Entry, BikeDir, true, E, P, D) && PoliceEdges.IsValidIndex(E))
			{
				WantedEdge = E;
				WantedProgress = P;
				bHaveWanted = true;
			}
		}
	}
	// 2) Otherwise aim at the road point nearest / ahead of the rider.
	if (!bHaveWanted)
	{
		bHaveWanted = ComputeBikeLaneTarget(Pawn2D, BikeVel, BikeFwd, WantedEdge, WantedProgress, bWantedOffRoad);
	}

	// Target hysteresis: a different lane edge must persist briefly before committing.
	if (bHaveWanted && PoliceEdges.IsValidIndex(WantedEdge))
	{
		if (!PoliceEdges.IsValidIndex(U.ChaseTargetEdge))
		{
			U.ChaseTargetEdge = WantedEdge;
			U.ChaseTargetProgress = WantedProgress;
			U.PendingTargetEdge = INDEX_NONE;
			U.PendingTargetTime = 0.f;
			U.ReplanTimer = 0.f;
		}
		else if (WantedEdge == U.ChaseTargetEdge)
		{
			U.ChaseTargetProgress = WantedProgress;
			U.PendingTargetEdge = INDEX_NONE;
			U.PendingTargetTime = 0.f;
		}
		else
		{
			if (U.PendingTargetEdge == WantedEdge)
			{
				U.PendingTargetTime += Dt;
			}
			else
			{
				U.PendingTargetEdge = WantedEdge;
				U.PendingTargetTime = 0.f;
			}
			if (U.PendingTargetTime >= kPoliceTargetSwitchHold)
			{
				U.ChaseTargetEdge = WantedEdge;
				U.ChaseTargetProgress = WantedProgress;
				U.PendingTargetEdge = INDEX_NONE;
				U.PendingTargetTime = 0.f;
				U.ReplanTimer = 0.f;
			}
		}
	}

	U.ReplanTimer -= Dt;
	if (U.ReplanTimer <= 0.f)
	{
		U.ReplanTimer = kPoliceReplanInterval;
		int32 CurEdge = INDEX_NONE;
		float CurProgress = 0.f;
		bool bHaveCur = FindCurrentStraight(U, CurEdge, CurProgress);
		if (!bHaveCur)
		{
			// Relaxed: a pose mid-turn or slightly off the lane line can still start a fresh plan.
			int32 E = INDEX_NONE;
			float P = 0.f;
			float D = 0.f;
			if (ProjectToLane(Car2D, CarFwd, true, E, P, D) && PoliceEdges.IsValidIndex(E) && D <= 900.f)
			{
				const float Margin = 60.f;
				if (P >= Margin && P <= PoliceEdges[E].Length - Margin)
				{
					CurEdge = E;
					CurProgress = P;
					bHaveCur = true;
				}
			}
		}
		if (bHaveCur && PoliceEdges.IsValidIndex(U.ChaseTargetEdge))
		{
			int32 GoalEdge = U.ChaseTargetEdge;
			float GoalProgress = U.ChaseTargetProgress;
			if (GoalEdge == CurEdge && GoalProgress < CurProgress + 500.f)
			{
				// Target level with or behind the car on its own lane: keep rolling ahead instead of
				// planning a lap around the block; the next replan picks up the following edge.
				const float L = PoliceEdges[GoalEdge].Length;
				GoalProgress = FMath::Clamp(FMath::Max(CurProgress + 1400.f, GoalProgress),
					kPoliceTurnMargin, FMath::Max(kPoliceTurnMargin, L - kPoliceTurnMargin));
				if (GoalProgress <= CurProgress + 50.f)
				{
					bHaveCur = false;
				}
			}
			if (bHaveCur)
			{
				FPoliceRoutePath NewRoute;
				if (BuildPoliceRoute(U, CurEdge, CurProgress, GoalEdge, GoalProgress, NewRoute))
				{
					U.Route = MoveTemp(NewRoute);
					U.RouteS = 0.f;
					U.bHasRoute = true;
					U.RoutePatrolLeg = -1;
				}
				else
				{
					// A plan from mid-intersection / off the lane line can be rejected (turn already
					// begun). Never stall: keep rolling to the end of the current edge, where the
					// regular straight-pose planner takes over again.
					const float L = PoliceEdges[CurEdge].Length;
					const float EndP = FMath::Clamp(L - kPoliceTurnMargin, 140.f, FMath::Max(140.f, L - 140.f));
					if (EndP > CurProgress + 80.f)
					{
						FPoliceRoutePath FallbackRoute;
						if (BuildPoliceRoute(U, CurEdge, CurProgress, CurEdge, EndP, FallbackRoute))
						{
							U.Route = MoveTemp(FallbackRoute);
							U.RouteS = 0.f;
							U.bHasRoute = true;
							U.RoutePatrolLeg = -1;
						}
					}
				}
			}
		}
	}

	const float MaxSpeed = GetChaseTopSpeed(Gap);
	float Desired = MaxSpeed;
	float Brake = kPoliceBrakeDecel;
	if (U.RecoverTimer > 0.f)
	{
		Desired = 0.f;
		Brake = kPoliceRecoverBrakeDecel;
	}
	U.ChaseDesiredSpeed = Desired;
	DriveUnit(U, Dt, Desired, kPoliceChaseAccel, Brake, true, CornerSpeed);

	if (U.bHasRoute && (U.Route.Length - U.RouteS) < 120.f)
	{
		// Never park at the end of a stale route while the chase is live.
		U.ReplanTimer = FMath::Min(U.ReplanTimer, 0.02f);
	}
	if (!U.bHasRoute)
	{
		U.ReplanTimer = FMath::Min(U.ReplanTimer, 0.05f);
		U.TrailGraphHold = 0.f; // let the trail be reconsidered next tick
	}
	const bool bWantMove = Desired > 300.f && U.RecoverTimer <= 0.f;
	if (bWantMove && U.StuckTimer > 0.02f)
	{
		U.TrailBlockedTimer += Dt;
	}
	else
	{
		U.TrailBlockedTimer = FMath::Max(0.f, U.TrailBlockedTimer - Dt * 2.f);
	}
	if (U.TrailBlockedTimer > kPoliceTrailBlockTime)
	{
		U.TrailReverseTimer = kPoliceTrailReverseTime;
		U.TrailBlockedTimer = 0.f;
		UE_LOG(LogTemp, Display, TEXT("[SignatureTraffic] police route blocked gap=%.0f -> reverse"), Gap);
	}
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

float ASignatureTraffic::CornerSpeedLimitForUnit(const FPoliceUnit& U, float CornerSpeed) const
{
	if (!U.bHasRoute || U.Route.Points.Num() < 2)
	{
		return 1e9f;
	}
	FVector2D CurP;
	float CurYaw = 0.f;
	EvaluatePoliceRoute(U.Route, U.RouteS, CurP, CurYaw);
	const float LookAhead = FMath::Clamp(U.Speed * 1.0f + 300.f, 520.f, 1900.f);
	float MaxTurn = 0.f;
	for (float D = 150.f; D <= LookAhead; D += 110.f)
	{
		FVector2D AheadP;
		float AheadYaw = 0.f;
		EvaluatePoliceRoute(U.Route, FMath::Min(U.RouteS + D, U.Route.Length), AheadP, AheadYaw);
		MaxTurn = FMath::Max(MaxTurn, FMath::Abs(FMath::FindDeltaAngleDegrees(CurYaw, AheadYaw)));
	}
	if (MaxTurn > 30.f)
	{
		return CornerSpeed;
	}
	if (MaxTurn > 12.f)
	{
		const float Alpha = (MaxTurn - 12.f) / 18.f;
		return FMath::Lerp(CornerSpeed * 2.f, CornerSpeed, Alpha);
	}
	return 1e9f;
}

void ASignatureTraffic::DriveUnit(FPoliceUnit& U, float Dt, float DesiredSpeed, float Accel, float BrakeDecel, bool bUseCornerLimit, float CornerSpeed)
{
	auto MoveToward = [](float Cur, float Target, float MaxStep)
	{
		if (Cur < Target)
		{
			return FMath::Min(Target, Cur + MaxStep);
		}
		return FMath::Max(Target, Cur - MaxStep);
	};

	if (!U.bHasRoute || U.Route.Points.Num() < 2 || U.Route.Length < 1.f)
	{
		U.Speed = MoveToward(U.Speed, 0.f, BrakeDecel * FMath::Max(Dt, 0.f));
		return;
	}

	float Desired = FMath::Max(0.f, DesiredSpeed);
	if (bUseCornerLimit)
	{
		Desired = FMath::Min(Desired, CornerSpeedLimitForUnit(U, CornerSpeed));
	}
	const float Remaining = FMath::Max(0.f, U.Route.Length - U.RouteS);
	if (Remaining < 14.f)
	{
		Desired = 0.f;
	}
	else
	{
		const float StopCap = FMath::Sqrt(2.f * FMath::Max(BrakeDecel, 300.f) * Remaining);
		Desired = FMath::Min(Desired, StopCap);
	}

	const float DeltaRate = (Desired > U.Speed) ? Accel : BrakeDecel;
	U.Speed = MoveToward(U.Speed, Desired, DeltaRate * Dt);
	const float Advance = U.Speed * Dt;
	if (Advance <= 0.0001f)
	{
		return;
	}

	const float NextS = FMath::Min(U.RouteS + Advance, U.Route.Length);
	FVector2D Cand;
	float TargetYaw = U.Yaw;
	EvaluatePoliceRoute(U.Route, NextS, Cand, TargetYaw);
	float NewYaw = U.Yaw;
	if (Dt > 0.f)
	{
		const float DYaw = FMath::FindDeltaAngleDegrees(U.Yaw, TargetYaw);
		NewYaw = FRotator::NormalizeAxis(U.Yaw + DYaw * (1.f - FMath::Exp(-16.f * Dt)));
	}
	else
	{
		NewYaw = TargetYaw;
	}

	if (ValidateCarPose(Cand, NewYaw))
	{
		U.Pos = FVector(Cand.X, Cand.Y, U.Z);
		U.Yaw = NewYaw;
		U.RouteS = NextS;
		U.StuckTimer = FMath::Max(0.f, U.StuckTimer - Dt);
		if (NextS >= U.Route.Length - 0.5f)
		{
			U.Speed = 0.f;
		}
	}
	else
	{
		// The footprint check caught something the graph validator did not: do not clip through
		// it; stop, request a fresh route and let the caller resolve a prolonged stall.
		U.Speed = 0.f;
		U.StuckTimer += Dt;
		U.ReplanTimer = 0.f;
	}
}

// ============================================================================================
// Headless verification (-PoliceTest)
// ============================================================================================

void ASignatureTraffic::TickPoliceTest(float Dt, ASignatureBikePawn* Bike, const FVector& PawnLoc)
{
	auto OverlapPose = [this, &PawnLoc](const FVector& PFwd)
	{
		Unit.Pos = FVector(PawnLoc.X, PawnLoc.Y, 0.6f) - PFwd * (kPoliceHalfLength + kBikeRadius - 13.f);
		Unit.Yaw = PFwd.Rotation().Yaw;
		Unit.Speed = 0.f;
	};
	auto AwayPose = [this, &PawnLoc](const FVector& PFwd)
	{
		Unit.Pos = FVector(PawnLoc.X, PawnLoc.Y, 0.6f) - PFwd * 540.f;
		Unit.Yaw = PFwd.Rotation().Yaw;
		Unit.Speed = 0.f;
	};
	FVector PFwd = Bike->GetActorForwardVector();
	PFwd.Z = 0.f;
	if (!PFwd.Normalize())
	{
		PFwd = FVector::ForwardVector;
	}

	if (PoliceTestStage == 0)
	{
		if (bChaseActive && !bPoliceTestLoggedChase)
		{
			bPoliceTestLoggedChase = true;
			PoliceTestStage = 1;
			PoliceTestStageTime = 0.f;
			PoliceTestCleanClipStart = static_cast<float>(Bike->CopGrillHits);
			UE_LOG(LogTemp, Display, TEXT("[PoliceTest] CHASE active=1 unit=1 dist=%.0f"), FVector::Dist2D(Unit.Pos, PawnLoc));
		}
		return;
	}

	if (PoliceTestStage == 1)
	{
		// Natural clean follow with the bike parked: the cruiser must pull up outside the grill-contact
		// band and NOT ram (the old governor settled at 1.85 m, inside the 2.96 m clip zone).
		if (PoliceTestStageTime >= 4.0f)
		{
			const int32 Clips = Bike->CopGrillHits - FMath::RoundToInt(PoliceTestCleanClipStart);
			const float Gap = FVector::Dist2D(Unit.Pos, PawnLoc);
			const float R = FMath::DegreesToRadians(Unit.Yaw);
			const float Fx = FMath::Cos(R);
			const float Fy = FMath::Sin(R);
			const float Dx = PawnLoc.X - Unit.Pos.X;
			const float Dy = PawnLoc.Y - Unit.Pos.Y;
			const float Along = Dx * Fx + Dy * Fy;
			const float Lateral = Dx * (-Fy) + Dy * Fx;
			bPoliceTestLoggedClean = true;
			UE_LOG(LogTemp, Display, TEXT("[PoliceTest] CLEAN clips=%d along=%.0f lateral=%.0f gap=%.0f busted=%d%% gameover=%d"),
				FMath::Max(0, Clips), Along, Lateral, Gap, FMath::RoundToInt(Bike->BustedMeter * 100.f), Bike->IsGameOver() ? 1 : 0);

			// Trigger the Adrenaline Rush power-up directly and report its state.
			Bike->AddAdrenaline(100.f);
			UE_LOG(LogTemp, Display, TEXT("[PoliceTest] RUSH active=%d factor=%.2f mult=%.2f"),
				Bike->bAdrenalineRush ? 1 : 0, Bike->Tuning.AdrenalineRushSpeedFactor, Bike->GetScoreMultiplier());

			// Force a break-away: move the cruiser far up the north avenue (> 45 m from the rider)
			// so the normal EVADE timer ends the chase once the launch grace has elapsed.
			const int32 EA = FindPoliceEdge(FindOrAddPoliceNode(FVector2D(3600.f, 18000.f)), FindOrAddPoliceNode(FVector2D(3600.f, 10800.f)));
			if (EA != INDEX_NONE)
			{
				const FVector2D P = LanePoint(EA, 1000.f);
				SetUnitPose(Unit, P, FMath::RadiansToDegrees(FMath::Atan2(PoliceEdges[EA].Dir.Y, PoliceEdges[EA].Dir.X)), 0.f);
			}
			Unit.Route = FPoliceRoutePath();
			Unit.RouteS = 0.f;
			Unit.bHasRoute = false;
			Unit.ReplanTimer = 0.f;
			Unit.StuckTimer = 0.f;
			PoliceTestEscapeScoreStart = Bike->Score;
			PoliceTestStage = 2;
			PoliceTestStageTime = 0.f;
		}
		return;
	}

	if (PoliceTestStage == 2)
	{
		if (!bChaseActive && !bPoliceTestLoggedEscape)
		{
			bPoliceTestLoggedEscape = true;
			const float Reward = Bike->Score - PoliceTestEscapeScoreStart;
			UE_LOG(LogTemp, Display, TEXT("[PoliceTest] ESCAPE active=0 reward=%.0f nextDispatch=%.1fs"),
				Reward, PursuitCooldown);
			PoliceTestStage = 3;
			PoliceTestStageTime = 0.f;
		}
		return;
	}

	if (PoliceTestStage == 3)
	{
		if (bChaseActive && !bPoliceTestLoggedRedispatch)
		{
			bPoliceTestLoggedRedispatch = true;
			UE_LOG(LogTemp, Display, TEXT("[PoliceTest] REDISPATCH chase=1 after=%.1fs gap=%.0f"),
				PoliceTestStageTime, FVector::Dist2D(Unit.Pos, PawnLoc));
			bPoliceTestLoggedClip1 = false;
			bPoliceTestLoggedDrain = false;
			bPoliceTestLoggedClip2 = false;
			PoliceTestStage = 4;
			PoliceTestStageTime = 0.f;
			PoliceTestDrainStartMeter = Bike->BustedMeter;
		}
		return;
	}

	if (PoliceTestStage == 4)
	{
		const float T = PoliceTestStageTime;
		if (T < 0.20f)
		{
			OverlapPose(PFwd); // clip 1 window
		}
		else if (T < 3.00f)
		{
			if (!bPoliceTestLoggedClip1)
			{
				bPoliceTestLoggedClip1 = true;
				PoliceTestDrainStartMeter = Bike->BustedMeter;
				UE_LOG(LogTemp, Display, TEXT("[PoliceTest] CLIP hits=%d busted=%d%% gameover=%d hp=%d"),
					Bike->CopGrillHits, FMath::RoundToInt(Bike->BustedMeter * 100.f), Bike->IsGameOver() ? 1 : 0,
					FMath::RoundToInt(Bike->Health));
			}
			AwayPose(PFwd);
		}
		else if (T < 3.20f)
		{
			if (!bPoliceTestLoggedDrain)
			{
				bPoliceTestLoggedDrain = true;
				UE_LOG(LogTemp, Display, TEXT("[PoliceTest] DRAIN from=%d%% to=%d%%"),
					FMath::RoundToInt(PoliceTestDrainStartMeter * 100.f), FMath::RoundToInt(Bike->BustedMeter * 100.f));
			}
			OverlapPose(PFwd); // clip 2 window
		}
		else if (T < 4.15f)
		{
			if (!bPoliceTestLoggedClip2 && Bike->CopGrillHits >= 2)
			{
				bPoliceTestLoggedClip2 = true;
				UE_LOG(LogTemp, Display, TEXT("[PoliceTest] CLIP hits=%d busted=%d%% gameover=%d hp=%d"),
					Bike->CopGrillHits, FMath::RoundToInt(Bike->BustedMeter * 100.f), Bike->IsGameOver() ? 1 : 0,
					FMath::RoundToInt(Bike->Health));
			}
			AwayPose(PFwd);
		}
		else
		{
			OverlapPose(PFwd); // clip 3 window until the BUSTED meter fills
		}
	}
}

// ============================================================================================
// Headless moving-pursuit verification (-PolicePursuitTest)
// A ghost rider is driven along a scripted street route (straight, corners, U-turn, sidewalk
// cut, rejoin) so the chase brain is exercised against a moving target; it then hides behind a
// building to verify EVADE and re-dispatch.
// ============================================================================================

void ASignatureTraffic::TickPolicePursuitTest(float Dt, ASignatureBikePawn* Bike, const FVector& PawnLoc)
{
	struct FPursuitSeg
	{
		const TCHAR* Name;
		FVector2D A;
		FVector2D B;
		float Speed;
	};
	static const FPursuitSeg Segs[] = {
		{ TEXT("straight"),     FVector2D(3600.f, 1200.f),   FVector2D(3600.f, -3600.f),  1675.f },
		{ TEXT("turn_west"),    FVector2D(3600.f, -3600.f),  FVector2D(-3600.f, -3600.f), 1675.f },
		{ TEXT("turn_north"),   FVector2D(-3600.f, -3600.f), FVector2D(-3600.f, 0.f),     1675.f },
		// U-turn into the neighbouring lane: the ghost must not ride head-on into the cruiser's nose
		// (a frontal collision is an instant HeadOn game over), so the return leg is offset sideways.
		{ TEXT("uturn_south"),  FVector2D(-3470.f, 0.f),     FVector2D(-3470.f, -3600.f), 1550.f },
		{ TEXT("turn_east"),    FVector2D(-3470.f, -3600.f), FVector2D(3600.f, -3600.f),  1675.f },
		{ TEXT("sidewalk_in"),  FVector2D(3600.f, -3600.f),  FVector2D(4450.f, -5200.f),  1150.f },
		{ TEXT("sidewalk_cut"), FVector2D(4450.f, -5200.f),  FVector2D(4450.f, -8000.f),  1150.f },
		{ TEXT("rejoin_road"),  FVector2D(4450.f, -8000.f),  FVector2D(3600.f, -9200.f),  1300.f },
		{ TEXT("chase_again"),  FVector2D(3600.f, -9200.f),  FVector2D(3600.f, -10200.f), 1500.f },
	};
	const int32 NumSegs = UE_ARRAY_COUNT(Segs);

	auto SetGhost = [Bike](const FVector2D& P, float YawDeg, float Speed)
	{
		const float R = FMath::DegreesToRadians(YawDeg);
		const FVector2D Fwd(FMath::Cos(R), FMath::Sin(R));
		Bike->SetActorLocationAndRotation(FVector(P.X, P.Y, 50.f), FRotator(0.f, YawDeg, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
		Bike->State.HeadingYaw = YawDeg;
		Bike->State.YawRateDeg = 0.f;
		Bike->State.Velocity = FVector(Fwd.X, Fwd.Y, 0.f) * Speed;
		Bike->State.Speed = Speed;
		Bike->State.PedalMomentum = 1.f;
	};

	const FVector BikeLoc = Bike->GetActorLocation();
	const FVector2D Bike2D(BikeLoc.X, BikeLoc.Y);
	const float GapNow = FVector2D::Distance(FVector2D(Unit.Pos.X, Unit.Pos.Y), Bike2D);

	if (PursuitTestStage == 0)
	{
		PursuitTestStageTime += Dt;
		SetGhost(FVector2D(3600.f, 1200.f), -90.f, 0.f);
		Bike->BustedMeter = 0.f;
		if (PursuitTestStageTime >= 0.55f)
		{
			PursuitTestStage = 1;
			PursuitTestStageTime = 0.f;
			PursuitTestSeg = 0;
			PursuitTestGapMax = 0.f;
			PursuitTestGapMin = 1e9f;
			PursuitTestStallTime = 0.f;
			PursuitTestClipsStart = static_cast<float>(Bike->CopGrillHits);
			PursuitTestLogTimer = 0.f;
			UE_LOG(LogTemp, Display, TEXT("[PursuitTest] START chase=%d gap=%.0f"), bChaseActive ? 1 : 0, GapNow);
		}
		return;
	}

	if (PursuitTestStage == 1)
	{
		PursuitTestStageTime += Dt;
		const FPursuitSeg& S = Segs[PursuitTestSeg];
		const FVector2D Delta = S.B - S.A;
		const float Len = Delta.Size();
		const FVector2D Dir = Len > 1.f ? Delta / Len : FVector2D(1.f, 0.f);
		const float Dist = FMath::Min(Len, S.Speed * PursuitTestStageTime);
		const FVector2D P = S.A + Dir * Dist;
		const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X));
		SetGhost(P, Yaw, S.Speed);

		if (bChaseActive)
		{
			PursuitTestGapMax = FMath::Max(PursuitTestGapMax, GapNow);
			PursuitTestGapMin = FMath::Min(PursuitTestGapMin, GapNow);
			if (GapNow > 900.f && Unit.Speed < 60.f)
			{
				PursuitTestStallTime += Dt;
			}
		}
		PursuitTestLogTimer -= Dt;
		if (PursuitTestLogTimer <= 0.f)
		{
			PursuitTestLogTimer = 0.5f;
			UE_LOG(LogTemp, Display, TEXT("[PursuitTest] TRACE seg=%s t=%.2f gap=%.0f carSpd=%.0f bikeSpd=%.0f trail=%d crumb=%d/%d yawErr=%.0f surge=%.2f chase=%d"),
				S.Name, PursuitTestStageTime, GapNow, Unit.Speed, S.Speed, Unit.bTrailDriving ? 1 : 0, Unit.TrailCursor, Unit.Trail.Num(), Unit.TrailYawErrDeg, Unit.SurgeTime, bChaseActive ? 1 : 0);
		}
		if (Dist >= Len - 0.5f)
		{
			const int32 Clips = Bike->CopGrillHits - FMath::RoundToInt(PursuitTestClipsStart);
			UE_LOG(LogTemp, Display, TEXT("[PursuitTest] SEG %s t=%.2f gapEnd=%.0f gapMax=%.0f gapMin=%.0f mode=%d stall=%.2f clips=%d chase=%d"),
				S.Name, PursuitTestStageTime, GapNow, PursuitTestGapMax, PursuitTestGapMin, Unit.bTrailDriving ? 1 : 0,
				PursuitTestStallTime, Clips, bChaseActive ? 1 : 0);
			++PursuitTestSeg;
			PursuitTestStageTime = 0.f;
			PursuitTestGapMax = 0.f;
			PursuitTestGapMin = 1e9f;
			PursuitTestStallTime = 0.f;
			PursuitTestClipsStart = static_cast<float>(Bike->CopGrillHits);
			PursuitTestLogTimer = 0.f;
			Bike->BustedMeter = 0.f; // the ghost rider must not fill the meter and end the run mid-assertion
			if (PursuitTestSeg >= NumSegs)
			{
				PursuitTestStage = 2;
				PursuitTestStageTime = 0.f;
				bPursuitTestEscapeLogged = false;
				bPursuitTestRedispatchLogged = false;
				PursuitTestEscapeScoreStart = Bike->Score;
				SetGhost(FVector2D(7200.f, -7200.f), 0.f, 0.f);
			}
		}
		return;
	}

	if (PursuitTestStage == 2)
	{
		PursuitTestStageTime += Dt;
		SetGhost(FVector2D(7200.f, -7200.f), 0.f, 0.f);
		Bike->BustedMeter = 0.f;
		if (!bChaseActive && !bPursuitTestEscapeLogged)
		{
			bPursuitTestEscapeLogged = true;
			UE_LOG(LogTemp, Display, TEXT("[PursuitTest] ESCAPE active=0 reward=%.0f nextDispatch=%.1fs"),
				Bike->Score - PursuitTestEscapeScoreStart, PursuitCooldown);
		}
		if (bChaseActive && bPursuitTestEscapeLogged && !bPursuitTestRedispatchLogged)
		{
			bPursuitTestRedispatchLogged = true;
			UE_LOG(LogTemp, Display, TEXT("[PursuitTest] REDISPATCH chase=1 after=%.1fs gap=%.0f"), PursuitTestStageTime, GapNow);
		}
		if (bPursuitTestRedispatchLogged || PursuitTestStageTime > 16.f)
		{
			UE_LOG(LogTemp, Display, TEXT("[PursuitTest] DONE escaped=%d redispatch=%d chase=%d gameover=%d"),
				bPursuitTestEscapeLogged ? 1 : 0, bPursuitTestRedispatchLogged ? 1 : 0, bChaseActive ? 1 : 0, Bike->IsGameOver() ? 1 : 0);
			bPursuitTestDone = true;
			bPolicePursuitTest = false;
			FGenericPlatformMisc::RequestExit(false);
		}
		return;
	}
}

// ============================================================================================
// Main police tick: one cruiser state machine + contact checks
// ============================================================================================

void ASignatureTraffic::UpdatePolice(float Dt, ASignatureBikePawn* Bike)
{
	if (!Unit.Root)
	{
		return;
	}
	if (bPoliceTest)
	{
		PoliceTestStageTime += Dt;
	}
	if (!Bike)
	{
		Unit.Root->SetWorldLocationAndRotation(FVector(Unit.Pos.X, Unit.Pos.Y, Unit.Z), FRotator(0.f, Unit.Yaw, 0.f));
		return;
	}
	FVector PawnLoc = Bike->GetActorLocation();

	// ---- rider reset (R): rewind the cruiser to its spawn mark and re-arm detection
	if (LastRideSerial != Bike->RideSerial)
	{
		LastRideSerial = Bike->RideSerial;
		ResetPolicePursuit(FVector2D(PawnLoc.X, PawnLoc.Y));
		Bike->bCopChaseActive = false;
		Bike->CopChaseDistance = 0.f;
		Bike->bCopSpotted = false;
		Bike->CopSpotDistance = 0.f;
		Bike->CopEvadeProgress = 0.f;
		Bike->bCopEvading = false;
	}
	PursuitCooldown = FMath::Max(0.f, PursuitCooldown - Dt);
	NearMissCooldownLeft = FMath::Max(0.f, NearMissCooldownLeft - Dt);

	// ---- game over or win: cruiser holds while the result screen is up
	if (Bike->IsRunOver())
	{
		bChaseActive = false;
		bAwaitingDispatch = false;
		EvadeProgress = 0.f;
		bEvading = false;
		ChaseTime = 0.f;
		SightTime = 0.f;
		Unit.Role = EPoliceRole::Patrol;
		Unit.ReadyTimer = 0.f;
		Unit.Speed = FMath::FInterpTo(Unit.Speed, 0.f, Dt, 5.f);
		Unit.GrillCooldown = FMath::Max(0.f, Unit.GrillCooldown - Dt);
		Bike->bCopChaseActive = false;
		Bike->CopChaseDistance = 0.f;
		Bike->bCopSpotted = false;
		Bike->CopSpotDistance = 0.f;
		Bike->CopEvadeProgress = 0.f;
		Bike->bCopEvading = false;
		ResetPoliceTrail();
		Unit.Root->SetWorldLocationAndRotation(FVector(Unit.Pos.X, Unit.Pos.Y, Unit.Z), FRotator(0.f, Unit.Yaw, 0.f));

		if (bPoliceTest && !bPoliceTestDone)
		{
			bPoliceTestDone = true;
			UE_LOG(LogTemp, Display, TEXT("[PoliceTest] NAV tested=%d blockedEdges=%d blockedTurns=%d"),
				PoliceTurnsTested, BlockedPoliceEdges.Num(), BlockedPoliceTurns.Num());
			UE_LOG(LogTemp, Display, TEXT("[PoliceTest] DONE hits=%d busted=%d%% gameover=1"),
				Bike->CopGrillHits, FMath::RoundToInt(Bike->BustedMeter * 100.f));
			FGenericPlatformMisc::RequestExit(false);
		}
		return;
	}

	// ---- intro / title card: the cruiser waits on its mark until the rider actually sets off
	// (once the player pedals, the hero camera is only blending out and the chase goes live).
	if (Bike->IsIntroActive() && FMath::Abs(Bike->State.Speed) < 40.f)
	{
		bChaseActive = false;
		bAwaitingDispatch = false;
		EvadeProgress = 0.f;
		bEvading = false;
		ChaseTime = 0.f;
		SightTime = 0.f;
		PursuitCooldown = 0.f;
		Unit.Role = EPoliceRole::Patrol;
		Unit.ReadyTimer = 0.f;
		Unit.Speed = 0.f;
		Bike->bCopChaseActive = false;
		Bike->CopChaseDistance = 0.f;
		Bike->bCopSpotted = false;
		Bike->CopSpotDistance = 0.f;
		Bike->CopEvadeProgress = 0.f;
		Bike->bCopEvading = false;
		ResetPoliceTrail();
		Unit.Root->SetWorldLocationAndRotation(FVector(Unit.Pos.X, Unit.Pos.Y, Unit.Z), FRotator(0.f, Unit.Yaw, 0.f));
		return;
	}

	Unit.GrillCooldown = FMath::Max(0.f, Unit.GrillCooldown - Dt);
	Unit.RecoverTimer = FMath::Max(0.f, Unit.RecoverTimer - Dt);
	if (Unit.Role == EPoliceRole::Ready)
	{
		Unit.ReadyTimer = FMath::Max(0.f, Unit.ReadyTimer - Dt);
	}

	if (bPoliceDriveTest)
	{
		PoliceDriveTestTime += Dt;
		if (PoliceDriveTestTime > 0.05f)
		{
			Bike->SetScriptedInput(1.f, 0.f, false, false, false);
		}
		PoliceDriveTestLogTimer -= Dt;
		if (PoliceDriveTestLogTimer <= 0.f)
		{
			PoliceDriveTestLogTimer = 0.25f;
			const float D = FVector::Dist2D(Unit.Pos, PawnLoc);
			UE_LOG(LogTemp, Display, TEXT("[PoliceDriveTest] t=%.2f bike=(%.0f,%.0f,spd=%.0f) role=%d unit=(%.0f,%.0f,spd=%.0f,dist=%.0f) routeLen=%.0f rem=%.0f stuck=%.2f"),
				PoliceDriveTestTime, PawnLoc.X, PawnLoc.Y, Bike->State.Speed, static_cast<int32>(Unit.Role),
				Unit.Pos.X, Unit.Pos.Y, Unit.Speed, D, Unit.Route.Length, Unit.Route.Length - Unit.RouteS, Unit.StuckTimer);
		}
		if (PoliceDriveTestTime > 22.f)
		{
			Bike->ClearScriptedInput();
			UE_LOG(LogTemp, Display, TEXT("[PoliceDriveTest] DONE"));
			FGenericPlatformMisc::RequestExit(false);
		}
	}

	// ---- headless moving-pursuit test drives a ghost rider BEFORE the chase brain runs
	if (bPolicePursuitTest)
	{
		TickPolicePursuitTest(Dt, Bike, PawnLoc);
		PawnLoc = Bike->GetActorLocation();
	}

	// ---- state machine: Patrol -> Ready -> Chase -> (escape) Patrol + dispatch cooldown
	bool bActiveSees = false;
	float ActiveDist = 1e18f;
	bool bActiveOffRoad = false;

	if (bChaseActive)
	{
		ChaseTime += Dt;
		float TopSpeed = ChaseTopSpeed1;
		float CornerSpeed = ChaseCornerSpeed1;
		GetPressureSpeeds(TopSpeed, CornerSpeed);
		// Catch-up speed lives in GetChaseTopSpeed(gap), shared by Ready and Chase.
		UpdateChaseUnit(Unit, Dt, Bike, CornerSpeed, bActiveSees, ActiveDist, bActiveOffRoad);

		// Escape: break line of sight beyond the hidden distance, or stretch the gap past the far
		// distance. A visible chaser on your bumper keeps the EVADE bar draining, so sprinting down
		// a straight no longer cancels the chase.
		const bool bHidden = !bActiveSees && ActiveDist > EvadeHiddenDist;
		const bool bFar = ActiveDist > EvadeFarDist;
		bEvading = ChaseTime > EvadeGrace && (bHidden || bFar);
		const float OffRoadMult = (bEvading && bActiveOffRoad) ? FMath::Max(0.1f, EvadeOffRoadMult) : 1.f;
		const float FarMult = (bEvading && bFar) ? 1.4f : 1.f;
		if (bEvading)
		{
			EvadeProgress += Dt / FMath::Max(0.05f, EvadeFillTime) * OffRoadMult * FarMult;
		}
		else
		{
			EvadeProgress -= Dt / FMath::Max(0.05f, EvadeDrainTime);
		}
		EvadeProgress = FMath::Clamp(EvadeProgress, 0.f, 1.f);

		// Adrenaline: closeness during the chase + a bonus while off the road; never during a rush.
		const float CloseT = FMath::Clamp((3000.f - ActiveDist) / 2500.f, 0.f, 1.f);
		float AdrRate = FMath::Lerp(AdrenalineFarRatePerSec, AdrenalineCloseRatePerSec, CloseT);
		if (bActiveOffRoad)
		{
			AdrRate += AdrenalineOffRoadBonus;
		}
		Bike->AddAdrenaline(FMath::Max(0.f, AdrRate) * Dt);

		if (EvadeProgress >= 1.f)
		{
			EndChase(Bike, TEXT("escaped"));
		}
	}
	else if (Unit.Role == EPoliceRole::Ready)
	{
		UpdateReadyUnit(Unit, Dt, Bike);
		if (Unit.ReadyTimer <= 0.f && PursuitCooldown <= 0.f)
		{
			StartChase(Bike, TEXT("spotted"));
		}
	}
	else
	{
		UpdatePatrolUnit(Unit, Dt);
		if (bAwaitingDispatch)
		{
			if (PursuitCooldown <= 0.f)
			{
				bAwaitingDispatch = false;
				DispatchUnit(Bike);
				// The dispatched cruiser is placed behind the rider out of view; radio-lock it onto
				// the rider with the normal warning beat so the next chase starts predictably.
				SpotUnit(Bike, TEXT("dispatch"));
			}
		}
		else
		{
			UpdateDetection(Dt, PawnLoc, Bike);
		}
	}

	// ---- headless test staging / scripted contact poses (after natural movement, before contact checks)
	if (bPoliceTest)
	{
		TickPoliceTest(Dt, Bike, PawnLoc);
	}

	// ---- contact checks against the single cruiser (oriented box in its frame)
	bool bContactThisFrame = false;
	{
		FPoliceUnit& U = Unit;
		const FVector L = Bike->GetActorLocation();
		const float Dz = FMath::Abs(L.Z - 50.f);
		if (Dz < 170.f)
		{
			const float R = FMath::DegreesToRadians(U.Yaw);
			const float Fx = FMath::Cos(R);
			const float Fy = FMath::Sin(R);
			const float Dx = L.X - U.Pos.X;
			const float Dy = L.Y - U.Pos.Y;
			const float Along = Dx * Fx + Dy * Fy;
			const float Lateral = Dx * (-Fy) + Dy * Fx;
			const bool bOverlap = FMath::Abs(Lateral) < kPoliceHalfWidth + kBikeRadius
				&& FMath::Abs(Along) < kPoliceHalfLength + kBikeRadius;
			if (bChaseActive && bOverlap)
			{
				bContactThisFrame = true;
			}

			bool bGrill = bChaseActive && bOverlap && Along >= (kPoliceHalfLength - kPoliceGrillDepth);
			if (bChaseActive && bOverlap && !bGrill)
			{
				// At a tight bend a rider who just got shoved can sit slightly off the geometric front
				// box even though the nose has closed to bumper range. Facing the rider is still a grill clip.
				const FVector ToRider = FVector(L.X - U.Pos.X, L.Y - U.Pos.Y, 0.f);
				const float DistToRider = ToRider.Size2D();
				const FVector ToRiderDir = DistToRider > 1.f ? ToRider / DistToRider : FVector(Fx, Fy, 0.f);
				const FVector CarFwd(Fx, Fy, 0.f);
				if (DistToRider <= kPoliceHalfLength + kBikeRadius + 16.f && FVector::DotProduct(CarFwd, ToRiderDir) > 0.20f)
				{
					bGrill = true;
				}
			}

			if (bChaseActive)
			{
				// CLOSE CALL: the chaser's nose just outside the contact box while chasing.
				const float ContactAlong = kPoliceHalfLength + kBikeRadius;
				if (!bOverlap && Along > ContactAlong && Along <= FMath::Max(ContactAlong + 1.f, NearMissGapMax)
					&& FMath::Abs(Lateral) < FMath::Max(1.f, NearMissLateral) && NearMissCooldownLeft <= 0.f)
				{
					NearMissCooldownLeft = FMath::Max(0.f, NearMissCooldown);
					Bike->AddAdrenaline(FMath::Max(0.f, NearMissAdrenaline));
					Bike->ShowPopup(TEXT("CLOSE CALL"), FLinearColor(1.f, 0.72f, 0.22f, 1.f), 0.95f);
					UE_LOG(LogTemp, Display, TEXT("[SignatureTraffic] police CLOSE CALL gap=%.0f"), Along - ContactAlong);
				}

				if (bGrill)
				{
					if (!U.bGrillTouching)
					{
						U.bGrillTouching = true;
						if (U.GrillCooldown <= 0.f)
						{
							U.GrillCooldown = kPoliceGrillHitCooldown;
							U.RecoverTimer = kPoliceRecoverTime;
							Bike->OnCopGrillClip(FVector(Fx, Fy, 0.f), U.Speed, FVector(U.Pos.X, U.Pos.Y, 0.f), kPoliceHalfWidth, kPoliceHalfLength);
						}
					}
				}
				else
				{
					U.bGrillTouching = false;
					if (bOverlap)
					{
						// Side / rear scrape: shoves and breaks the combo, but never counts as a grill clip.
						Bike->OnTrafficHit(FVector(Fx, Fy, 0.f), U.Speed, FVector(U.Pos.X, U.Pos.Y, 0.f), kPoliceHalfWidth, kPoliceHalfLength, 1.15f);
					}
				}
			}
			else if (bOverlap)
			{
				// Patrol / ready: plain traffic scrape, never fills the BUSTED meter.
				U.bGrillTouching = false;
				Bike->OnTrafficHit(FVector(Fx, Fy, 0.f), U.Speed, FVector(U.Pos.X, U.Pos.Y, 0.f), kPoliceHalfWidth, kPoliceHalfLength, 1.15f);
			}
			else
			{
				U.bGrillTouching = false;
			}
		}
		else
		{
			U.bGrillTouching = false;
		}
		// Fill while overlapping the chasing cruiser; drain once clear (clip bumps add their own chunk).
		Bike->UpdateCopBusted(Dt, bContactThisFrame);
	}

	// ---- HUD flags + mesh transform
	const float FinalDist = FVector::Dist2D(Unit.Pos, PawnLoc);
	Bike->bCopChaseActive = bChaseActive;
	Bike->CopChaseDistance = bChaseActive ? FinalDist : 0.f;
	Bike->bCopSpotted = !bChaseActive && Unit.Role == EPoliceRole::Ready;
	Bike->CopSpotDistance = Bike->bCopSpotted ? FinalDist : 0.f;
	Bike->CopEvadeProgress = bChaseActive ? EvadeProgress : 0.f;
	Bike->bCopEvading = bChaseActive && bEvading;

	Unit.Root->SetWorldLocationAndRotation(FVector(Unit.Pos.X, Unit.Pos.Y, Unit.Z), FRotator(0.f, Unit.Yaw, 0.f));
}

// ============================================================================================
// Weave-between-vehicles reward
// ============================================================================================

bool ASignatureTraffic::TryWeaveCorridor(const FTrafficCar& CCW, const FTrafficCar& CW, const FVector2D& BikePos, float& OutCorridorCm) const
{
	const float RadA = FMath::DegreesToRadians(CCW.Yaw);
	const float RadB = FMath::DegreesToRadians(CW.Yaw);
	const FVector2D FA(FMath::Cos(RadA), FMath::Sin(RadA));
	const FVector2D FB(FMath::Cos(RadB), FMath::Sin(RadB));
	// Nearly opposite headings (straight / gentle curve): keeps turn-lane crossings and junction
	// geometry from reading as a side-by-side pass.
	if (FVector2D::DotProduct(FA, -FB) < 0.82f)
	{
		return false;
	}
	FVector2D R = FA - FB; // road forward, pointing the way the CCW car travels
	if (!R.Normalize())
	{
		return false;
	}
	FVector2D Rt(-R.Y, R.X);
	const FVector2D Rel = CW.Pos - CCW.Pos;
	const float CenterAlong = FVector2D::DotProduct(Rel, R);
	if (FMath::Abs(CenterAlong) > CCW.HalfLength + CW.HalfLength)
	{
		return false; // not passing each other
	}
	float Sep = FVector2D::DotProduct(Rel, Rt);
	if (FMath::Abs(Sep) < 200.f || FMath::Abs(Sep) > 480.f)
	{
		return false; // not a normal parallel two-way pass (lane centers are 340 cm apart)
	}
	if (Sep < 0.f)
	{
		Rt = -Rt;
		Sep = -Sep;
	}

	// Lateral corridor between the two collision boxes: CCW's edge facing the other lane to CW's.
	const float NearCCW = CCW.HalfWidth;
	const float NearCW = Sep - CW.HalfWidth;
	const float Corridor = NearCW - NearCCW;
	if (Corridor <= 2.f * kBikeTrafficRadius + 2.f)
	{
		return false; // no clean fit for the bike between them
	}
	const FVector2D FromCCW = BikePos - CCW.Pos;
	const float BikeLat = FVector2D::DotProduct(FromCCW, Rt);
	if (BikeLat <= NearCCW + kBikeTrafficRadius || BikeLat >= NearCW - kBikeTrafficRadius)
	{
		return false; // rider is not threading the middle gap
	}

	// Flanked by both vehicles at once (bumper tolerance covers the entry/exit frames of the weave).
	const float Tol = 55.f;
	const float AlongCCW = FVector2D::DotProduct(FromCCW, R);
	const float AlongCW = FVector2D::DotProduct(BikePos - CW.Pos, R);
	if (FMath::Abs(AlongCCW) > CCW.HalfLength + Tol || FMath::Abs(AlongCW) > CW.HalfLength + Tol)
	{
		return false;
	}
	OutCorridorCm = Corridor;
	return true;
}

void ASignatureTraffic::UpdateWeaveRewards(float Dt, ASignatureBikePawn* Bike)
{
	const int32 N = Cars.Num();
	if (!Bike || N < 2)
	{
		return;
	}
	if (WeavePairCooldown.Num() != N * N)
	{
		WeavePairCooldown.SetNumZeroed(N * N);
	}
	if (WeaveCarLock.Num() != N)
	{
		WeaveCarLock.SetNumZeroed(N);
	}
	TrafficElapsed += Dt;
	for (float& T : WeavePairCooldown)
	{
		T = FMath::Max(0.f, T - Dt);
	}
	for (float& T : WeaveCarLock)
	{
		T = FMath::Max(0.f, T - Dt);
	}

	// Must be riding through on the ground, not parked in the gap or flying over it.
	if (Bike->IsRunOver() || Bike->State.bAirborne || Bike->State.Speed < kWeaveMinSpeed)
	{
		return;
	}
	const FVector BL = Bike->GetActorLocation();
	if (FMath::Abs(BL.Z - 50.f) > 170.f)
	{
		return;
	}
	const FVector2D BikePos(BL.X, BL.Y);

	for (int32 i = 0; i < N; ++i)
	{
		const FTrafficCar& A = Cars[i];
		if (!A.Path || WeaveCarLock[i] > 0.f)
		{
			continue;
		}
		for (int32 j = i + 1; j < N; ++j)
		{
			const FTrafficCar& B = Cars[j];
			if (!B.Path || WeaveCarLock[j] > 0.f || WeavePairCooldown[i * N + j] > 0.f)
			{
				continue;
			}
			if ((A.PathIndex >> 1) != (B.PathIndex >> 1) || (A.PathIndex & 1) == (B.PathIndex & 1))
			{
				continue; // different loops, or same travel direction
			}
			const FTrafficCar* CCW = &A;
			const FTrafficCar* CW = &B;
			if ((A.PathIndex & 1) != 0)
			{
				CCW = &B;
				CW = &A;
			}
			float CorridorCm = 0.f;
			if (!TryWeaveCorridor(*CCW, *CW, BikePos, CorridorCm))
			{
				continue;
			}

			Bike->OnTrafficWeave(CorridorCm);
			WeavePairCooldown[i * N + j] = kWeavePairCooldown;
			WeavePairCooldown[j * N + i] = kWeavePairCooldown;
			WeaveCarLock[i] = kWeaveCarLockTime;
			WeaveCarLock[j] = kWeaveCarLockTime;
			UE_LOG(LogTemp, Display, TEXT("[SignatureTraffic] WEAVE bonus pair=%d/%d kind=%s/%s corridor=%.0fcm score=%.0f weaves=%d"),
				i, j, *CCW->Kind, *CW->Kind, CorridorCm, Bike->Score, Bike->TrafficWeaves);
		}
	}
}

void ASignatureTraffic::TickTrafficTest(float Dt, ASignatureBikePawn* Bike)
{
	TrafficTestTime += Dt;
	if (TrafficTestStage != 0 || TrafficTestTime < 0.06f)
	{
		return;
	}
	TrafficTestStage = 1;

	int32 Counts[Path_Count] = { 0, 0, 0, 0 };
	int32 Trucks = 0;
	int32 Buses = 0;
	int32 BusMask = 0;
	float MaxHalfW[Path_Count] = { 0.f, 0.f, 0.f, 0.f };
	TArray<float> PathS[Path_Count];
	for (const FTrafficCar& Car : Cars)
	{
		if (Car.PathIndex >= 0 && Car.PathIndex < Path_Count)
		{
			++Counts[Car.PathIndex];
			MaxHalfW[Car.PathIndex] = FMath::Max(MaxHalfW[Car.PathIndex], Car.HalfWidth);
			PathS[Car.PathIndex].Add(Car.S);
		}
		if (Car.Kind.Equals(TEXT("truck"), ESearchCase::IgnoreCase))
		{
			++Trucks;
		}
		if (Car.Kind.Equals(TEXT("bus"), ESearchCase::IgnoreCase))
		{
			++Buses;
			if (Car.PathIndex >= 0 && Car.PathIndex < Path_Count)
			{
				BusMask |= (1 << Car.PathIndex);
			}
		}
	}

	float MinGap[Path_Count] = { 1e9f, 1e9f, 1e9f, 1e9f };
	for (int32 p = 0; p < Path_Count; ++p)
	{
		PathS[p].Sort();
		const int32 Num = PathS[p].Num();
		if (Num >= 2)
		{
			for (int32 k = 0; k < Num; ++k)
			{
				const float Gap = (k + 1 < Num) ? (PathS[p][k + 1] - PathS[p][k]) : (PathS[p][0] + Paths[p].Length - PathS[p][Num - 1]);
				MinGap[p] = FMath::Min(MinGap[p], Gap);
			}
		}
	}
	const float CorrInner = kLaneCenterSeparation - MaxHalfW[Path_InnerCCW] - MaxHalfW[Path_InnerCW];
	const float CorrOuter = kLaneCenterSeparation - MaxHalfW[Path_OuterCCW] - MaxHalfW[Path_OuterCW];
	const float MinGapInner = FMath::Min(MinGap[Path_InnerCCW], MinGap[Path_InnerCW]);
	const float MinGapOuter = FMath::Min(MinGap[Path_OuterCCW], MinGap[Path_OuterCW]);

	bool bOuterOnRing = true;
	float MinSpawnClear = 1e9f;
	for (const FTrafficCar& Car : Cars)
	{
		if (Car.PathIndex >= Path_OuterCCW)
		{
			const float RingCoord = FMath::Max(FMath::Abs(Car.Pos.X), FMath::Abs(Car.Pos.Y));
			if (RingCoord < 17000.f)
			{
				bOuterOnRing = false;
			}
		}
		else
		{
			MinSpawnClear = FMath::Min(MinSpawnClear, static_cast<float>(FVector2D::Distance(Car.Pos, kRiderSpawn)));
		}
	}

	const int32 ExpectedBusMask = (1 << Path_InnerCCW) | (1 << Path_OuterCCW) | (1 << Path_OuterCW);
	const bool bLayoutOk = Cars.Num() == 21
		&& Counts[Path_InnerCCW] == 4 && Counts[Path_InnerCW] == 3
		&& Counts[Path_OuterCCW] == 7 && Counts[Path_OuterCW] == 7
		&& Trucks == 1 && Buses == 3 && BusMask == ExpectedBusMask
		&& CorrInner > 70.f && CorrOuter > 70.f
		&& MinGapOuter > 15000.f && MinGapInner > 30000.f
		&& bOuterOnRing && MinSpawnClear > 3000.f;

	UE_LOG(LogTemp, Display, TEXT("[TrafficTest] LAYOUT vehicles=%d paths=%d/%d/%d/%d trucks=%d buses=%d busMask=%d corridors=%.0f/%.0fcm minGapOuter=%.0fcm minGapInner=%.0fcm minSpawn=%.0fcm outerOnRing=%d ok=%d"),
		Cars.Num(), Counts[0], Counts[1], Counts[2], Counts[3], Trucks, Buses, BusMask,
		CorrInner, CorrOuter, MinGapOuter, MinGapInner, MinSpawnClear, bOuterOnRing ? 1 : 0, bLayoutOk ? 1 : 0);

	// Weave corridor + reward: place one outer CCW and one outer CW car side by side on the east
	// straight, then put the bike in the lane gap and exercise the same UpdateWeaveRewards() the game uses.
	for (int32 i = 0; i < Cars.Num(); ++i)
	{
		if (Cars[i].PathIndex == Path_OuterCCW && TrafficTestWeaveCarA < 0) { TrafficTestWeaveCarA = i; }
		if (Cars[i].PathIndex == Path_OuterCW && TrafficTestWeaveCarB < 0) { TrafficTestWeaveCarB = i; }
	}
	if (!Bike || !Cars.IsValidIndex(TrafficTestWeaveCarA) || !Cars.IsValidIndex(TrafficTestWeaveCarB))
	{
		UE_LOG(LogTemp, Display, TEXT("[TrafficTest] RESULT layout=%d weave=0"), bLayoutOk ? 1 : 0);
		UE_LOG(LogTemp, Display, TEXT("[TrafficTest] DONE"));
		FGenericPlatformMisc::RequestExit(false);
		return;
	}
	FTrafficCar& CA = Cars[TrafficTestWeaveCarA];
	FTrafficCar& CB = Cars[TrafficTestWeaveCarB];
	CA.S = FindNearestS(Paths[Path_OuterCCW], FVector2D(18140.f, 0.f));
	CB.S = FindNearestS(Paths[Path_OuterCW], FVector2D(17800.f, 0.f));
	Evaluate(*CA.Path, CA.S, CA.Pos, CA.Yaw);
	Evaluate(*CB.Path, CB.S, CB.Pos, CB.Yaw);
	const FVector2D Mid = (CA.Pos + CB.Pos) * 0.5f;

	Bike->State.bAirborne = false;
	const int32 BeforeWeaves = Bike->TrafficWeaves;
	const float BeforeScore = Bike->Score;

	// 1) Riding over the CCW lane center is not "between".
	Bike->SetActorLocation(FVector(CA.Pos.X, CA.Pos.Y, 70.f), false, nullptr, ETeleportType::TeleportPhysics);
	Bike->State.Speed = 900.f;
	UpdateWeaveRewards(0.016f, Bike);
	const bool bOffsetRejected = Bike->TrafficWeaves == BeforeWeaves;

	// 2) Sitting still in the gap is not a weave.
	Bike->SetActorLocation(FVector(Mid.X, Mid.Y, 70.f), false, nullptr, ETeleportType::TeleportPhysics);
	Bike->State.Speed = 0.f;
	UpdateWeaveRewards(0.016f, Bike);
	const bool bStoppedRejected = Bike->TrafficWeaves == BeforeWeaves;

	// 3) Riding through the centre at speed triggers exactly one reward (+cooldown blocks a repeat).
	Bike->State.Speed = 900.f;
	UpdateWeaveRewards(0.016f, Bike);
	const float ScoreDelta = Bike->Score - BeforeScore;
	const bool bRewarded = Bike->TrafficWeaves == BeforeWeaves + 1 && Bike->State.TrafficWeaveTime > 0.f && Bike->State.HaloBoostTime > 0.f && Bike->State.HaloBoostPending > 0.f;
	const float RewardTime = Bike->State.TrafficWeaveTime;
	UpdateWeaveRewards(0.016f, Bike);
	const bool bCooldownBlocked = Bike->TrafficWeaves == BeforeWeaves + 1;

	// Step the handling model for 0.6 s at full pedal from the fully spun-up sprint ceiling: the surge
	// must exceed the normal halo cap (1.10x) and stay under the weave cap (1.16x).
	const float BaseTop = Bike->Tuning.MaxSpeed * FMath::Max(1.f, Bike->Tuning.PedalTopSpeedFactor);
	Bike->State.PedalMomentum = 1.f;
	Bike->State.HeadingYaw = 90.f;
	Bike->State.Velocity = FVector(0.f, BaseTop, 0.f);
	Bike->State.bAirborne = false;
	for (int32 s = 0; s < 12; ++s)
	{
		SignatureBike::StepState(Bike->State, Bike->Tuning, 0.05f, 1.f, 0.f, false, false, false);
	}
	const float SurgeSpeed = Bike->State.Speed;
	const float NormalCap = Bike->State.EffectiveMaxSpeed;
	const float HaloCap = NormalCap * Bike->Tuning.HaloBoostOverspeedFactor;
	const float WeaveCap = NormalCap * Bike->Tuning.TrafficWeaveOverspeedFactor;
	const bool bSurge = SurgeSpeed > HaloCap + 5.f && SurgeSpeed <= WeaveCap + 1.f;
	const bool bWeaveOk = bOffsetRejected && bStoppedRejected && bRewarded && bCooldownBlocked && ScoreDelta > 0.f && bSurge;

	UE_LOG(LogTemp, Display, TEXT("[TrafficTest] WEAVE offsetRejected=%d stoppedRejected=%d rewarded=%d cooldownBlocked=%d scoreDelta=%.0f boostTime=%.1f cap=%.2f surgeSpeed=%.0f haloCap=%.0f weaveCap=%.0f ok=%d"),
		bOffsetRejected ? 1 : 0, bStoppedRejected ? 1 : 0, bRewarded ? 1 : 0, bCooldownBlocked ? 1 : 0,
		ScoreDelta, RewardTime, Bike->Tuning.TrafficWeaveOverspeedFactor, SurgeSpeed, HaloCap, WeaveCap, bWeaveOk ? 1 : 0);
	UE_LOG(LogTemp, Display, TEXT("[TrafficTest] RESULT layout=%d weave=%d"), bLayoutOk ? 1 : 0, bWeaveOk ? 1 : 0);
	UE_LOG(LogTemp, Display, TEXT("[TrafficTest] DONE"));
	FGenericPlatformMisc::RequestExit(false);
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
		Car.Pos = Pos;
		Car.Yaw = Yaw;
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
				if (FMath::Abs(Lateral) < Car.HalfWidth + kBikeRadius && FMath::Abs(Along) < Car.HalfLength + kBikeRadius)
				{
					Bike->OnTrafficHit(FVector(Fx, Fy, 0.f), Car.Speed, FVector(Pos.X, Pos.Y, 0.f), Car.HalfWidth, Car.HalfLength, Car.MassScale);
				}
			}
		}
	}

	// "Thread the gap" reward: only counts when the rider actually rides through the centre corridor
	// while two opposite-direction vehicles overlap on either side.
	if (Bike && !Bike->IsRunOver())
	{
		UpdateWeaveRewards(Dt, Bike);
	}
	if (bTrafficTest)
	{
		TickTrafficTest(Dt, Bike);
	}

	UpdatePolice(Dt, Bike);
	UpdatePoliceLightBar(Dt);
}
