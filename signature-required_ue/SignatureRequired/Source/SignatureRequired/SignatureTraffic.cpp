// Copyright (c) dblab. Signature Required.

#include "SignatureTraffic.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "SignatureBikePawn.h"

namespace
{
	const TCHAR* kCityRoot = TEXT("/Game/SignatureRequired/City");

	// Loop geometry in cm (matches make_city_map.py: road centre lines x = 0 / 72 m, y = 0 / 72 m).
	constexpr float kCornerRadius = 500.f;
	constexpr float kCcwLane = 140.f;
	constexpr float kCwLane = 200.f;

	// Roadwork blockade on the bottom street (S1): barriers at x ~ 29.5 m, y -6..+6 m.
	// Traffic bulges up onto the north sidewalk (y ~ +8 m) to get around it.
	constexpr float kDetourX0 = 1980.f;
	constexpr float kDetourX1 = 4050.f;
	constexpr float kDetourRamp = 540.f;
	constexpr float kDetourPlateau0 = kDetourX0 + kDetourRamp; // 2520
	constexpr float kDetourPlateau1 = kDetourX1 - kDetourRamp; // 3510
	constexpr float kDetourSidewalkY = 800.f;

	float SmoothStep(float T)
	{
		T = FMath::Clamp(T, 0.f, 1.f);
		return T * T * (3.f - 2.f * T);
	}

	float DetourY(float X, float BaseY)
	{
		if (X <= kDetourX0 || X >= kDetourX1)
		{
			return BaseY;
		}
		float W = 0.f;
		if (X < kDetourPlateau0)
		{
			W = SmoothStep((X - kDetourX0) / (kDetourPlateau0 - kDetourX0));
		}
		else if (X <= kDetourPlateau1)
		{
			W = 1.f;
		}
		else
		{
			W = 1.f - SmoothStep((X - kDetourPlateau1) / (kDetourX1 - kDetourPlateau1));
		}
		return FMath::Lerp(BaseY, kDetourSidewalkY, W);
	}

	bool IsDetourPoint(const FVector2D& P)
	{
		return P.X > kDetourX0 && P.X < kDetourX1 && P.Y > -100.f && P.Y < 1600.f;
	}

	float DetourHeight(const FVector2D& P, bool bDetour)
	{
		if (!bDetour)
		{
			return 0.6f;
		}
		const float Lift = FMath::Clamp((P.Y - 250.f) / 550.f, 0.f, 1.f);
		return 0.6f + 15.f * Lift;
	}

	struct FVehicleDef
	{
		const TCHAR* Kind = TEXT("");
		TArray<FString> Parts;
		float Scale = 1.f;
		float FrontYawOffset = -90.f; // mesh front (+Y) -> root forward (+X)
	};

	FVehicleDef MakeVehicle(const TCHAR* Kind)
	{
		FVehicleDef D;
		D.Kind = Kind;
		const FString V = FString(kCityRoot) + TEXT("/Vehicles/");
		if (FCString::Stricmp(Kind, TEXT("taxi")) == 0)
		{
			for (const TCHAR* N : { TEXT("Object_4"), TEXT("Object_6"), TEXT("Object_8"), TEXT("Object_10"), TEXT("Object_12") })
			{
				D.Parts.Add(V + TEXT("taxi_checker/StaticMeshes/") + N);
			}
			D.Scale = 1.f;
			D.FrontYawOffset = -90.f;
		}
		else if (FCString::Stricmp(Kind, TEXT("truck")) == 0)
		{
			D.Parts.Add(V + TEXT("box_truck/StaticMeshes/Truck_TruckMt_0"));
			D.Parts.Add(V + TEXT("box_truck/StaticMeshes/Truck_glassmt_0"));
			D.Scale = 1.f;
			D.FrontYawOffset = -90.f;
		}
		else if (FCString::Stricmp(Kind, TEXT("bus")) == 0)
		{
			D.Parts.Add(V + TEXT("city_bus/StaticMeshes/city_bus"));
			D.Scale = 1.f;
			D.FrontYawOffset = 0.f; // bus length/front is +X
		}
		else if (FCString::Stricmp(Kind, TEXT("car_green")) == 0)
		{
			for (const TCHAR* N : { TEXT("Object_4"), TEXT("Object_6"), TEXT("Object_8"), TEXT("Object_10"), TEXT("Object_12") })
			{
				D.Parts.Add(V + TEXT("car_pack/StaticMeshes/") + N);
			}
			D.Scale = 2.4f;
			D.FrontYawOffset = -90.f;
		}
		else if (FCString::Stricmp(Kind, TEXT("car_police")) == 0)
		{
			for (const TCHAR* N : { TEXT("Object_14"), TEXT("Object_16"), TEXT("Object_18"), TEXT("Object_20"), TEXT("Object_22") })
			{
				D.Parts.Add(V + TEXT("car_pack/StaticMeshes/") + N);
			}
			D.Scale = 2.4f;
			D.FrontYawOffset = -90.f;
		}
		else if (FCString::Stricmp(Kind, TEXT("car_van")) == 0)
		{
			for (const TCHAR* N : { TEXT("Object_24"), TEXT("Object_26"), TEXT("Object_28"), TEXT("Object_30"), TEXT("Object_32"), TEXT("Object_34") })
			{
				D.Parts.Add(V + TEXT("car_pack/StaticMeshes/") + N);
			}
			D.Scale = 2.4f;
			D.FrontYawOffset = -90.f;
		}
		return D;
	}

	void AppendPoint(FSignatureTrafficPath& P, const FVector2D& Pt)
	{
		if (P.Points.Num() > 0 && FVector2D::Distance(P.Points.Last(), Pt) < 0.5f)
		{
			return;
		}
		P.Points.Add(Pt);
	}

	void AddLine(FSignatureTrafficPath& P, float X0, float Y0, float X1, float Y1)
	{
		const float Len = FVector2D::Distance(FVector2D(X0, Y0), FVector2D(X1, Y1));
		const int32 Steps = FMath::Max(1, FMath::CeilToInt(Len / 50.f));
		for (int32 i = 1; i <= Steps; ++i)
		{
			const float T = static_cast<float>(i) / static_cast<float>(Steps);
			AppendPoint(P, FVector2D(FMath::Lerp(X0, X1, T), FMath::Lerp(Y0, Y1, T)));
		}
	}

	void AddBottomLine(FSignatureTrafficPath& P, float X0, float X1, float BaseY)
	{
		const float Len = FMath::Abs(X1 - X0);
		const int32 Steps = FMath::Max(1, FMath::CeilToInt(Len / 40.f));
		for (int32 i = 1; i <= Steps; ++i)
		{
			const float T = static_cast<float>(i) / static_cast<float>(Steps);
			const float X = FMath::Lerp(X0, X1, T);
			AppendPoint(P, FVector2D(X, DetourY(X, BaseY)));
		}
	}

	void AddArc(FSignatureTrafficPath& P, float Cx, float Cy, float R, float A0Deg, float A1Deg)
	{
		const float ArcLen = FMath::Abs(FMath::DegreesToRadians(A1Deg - A0Deg)) * R;
		const int32 Steps = FMath::Max(2, FMath::CeilToInt(ArcLen / 40.f));
		for (int32 i = 1; i <= Steps; ++i)
		{
			const float T = static_cast<float>(i) / static_cast<float>(Steps);
			const float A = FMath::DegreesToRadians(FMath::Lerp(A0Deg, A1Deg, T));
			AppendPoint(P, FVector2D(Cx + FMath::Cos(A) * R, Cy + FMath::Sin(A) * R));
		}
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
	BuildPath(Paths[0], +1); // CCW: bottom +X, right +Y, top -X, left -Y
	BuildPath(Paths[1], -1); // CW:  bottom -X, left +Y, top +X, right -Y

	// CCW traffic (inner lane, 0) and CW traffic (outer lane, 1), spread around the 288 m loop.
	// start positions keep both lanes clear around the spawn point (CCW ~7900, CW ~27100) for the first ~6 s
	AddVehicle(TEXT("taxi"), 0, 2000.f, 920.f);
	AddVehicle(TEXT("truck"), 0, 13000.f, 780.f);
	AddVehicle(TEXT("bus"), 0, 20500.f, 760.f);
	AddVehicle(TEXT("car_green"), 1, 5000.f, 1000.f);
	AddVehicle(TEXT("car_van"), 1, 12000.f, 880.f);
	AddPolice();

	UE_LOG(LogTemp, Display, TEXT("[SignatureTraffic] vehicles=%d ccwLen=%.0fcm cwLen=%.0fcm police=1"), Cars.Num(), Paths[0].Length, Paths[1].Length);

	// initial placement so the first frame is already correct
	Tick(0.f);
}

void ASignatureTraffic::BuildPath(FSignatureTrafficPath& P, int32 Direction)
{
	P.Points.Reset();
	P.Dist.Reset();
	P.Length = 0.f;
	const float R = kCornerRadius;

	if (Direction > 0)
	{
		// CCW, inner lane: bottom y=140 (detours onto the north sidewalk at the roadwork), right x=7060, top y=7060, left x=140
		const float B = kCcwLane;
		const float T = 7200.f - kCcwLane;
		const float L = kCcwLane;
		const float Rr = 7200.f - kCcwLane;
		AppendPoint(P, FVector2D(L + R, B));
		AddBottomLine(P, L + R, Rr - R, B);
		AddArc(P, Rr - R, B + R, R, -90.f, 0.f);
		AddLine(P, Rr, B + R, Rr, T - R);
		AddArc(P, Rr - R, T - R, R, 0.f, 90.f);
		AddLine(P, Rr - R, T, L + R, T);
		AddArc(P, L + R, T - R, R, 90.f, 180.f);
		AddLine(P, L, T - R, L, B + R);
		AddArc(P, L + R, B + R, R, 180.f, 270.f);
	}
	else
	{
		// CW, outer lane: bottom y=-200 (same sidewalk detour), left x=-200, top y=7400, right x=7400
		const float B = -kCwLane;
		const float T = 7200.f + kCwLane;
		const float L = -kCwLane;
		const float Rr = 7200.f + kCwLane;
		AppendPoint(P, FVector2D(Rr - R, B));
		AddBottomLine(P, Rr - R, L + R, B);
		AddArc(P, L + R, B + R, R, -90.f, -180.f);
		AddLine(P, L, B + R, L, T - R);
		AddArc(P, L + R, T - R, R, 180.f, 90.f);
		AddLine(P, L + R, T, Rr - R, T);
		AddArc(P, Rr - R, T - R, R, 90.f, 0.f);
		AddLine(P, Rr, T - R, Rr, B + R);
		AddArc(P, Rr - R, B + R, R, 0.f, -90.f);
	}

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
	Car.S = FMath::Fmod(FMath::Max(0.f, StartCm), FMath::Max(1.f, Car.Path->Length));
	Car.Speed = SpeedCmPerSec;
	if (Kind.Equals(TEXT("taxi"), ESearchCase::IgnoreCase)) { Car.HalfWidth = 132.f; Car.HalfLength = 230.f; }
	else if (Kind.Equals(TEXT("truck"), ESearchCase::IgnoreCase)) { Car.HalfWidth = 142.f; Car.HalfLength = 350.f; }
	else if (Kind.Equals(TEXT("bus"), ESearchCase::IgnoreCase)) { Car.HalfWidth = 107.f; Car.HalfLength = 450.f; }
	else { Car.HalfWidth = 110.f; Car.HalfLength = 210.f; }
	Cars.Add(Car);
}

void ASignatureTraffic::AddPolice()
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
	PolicePathS = 5800.f;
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

	const FSignatureTrafficPath& Path = Paths[0]; // police always rides the CCW inner lane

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
		const float Z = DetourHeight(P, IsDetourPoint(P));
		PolicePos = FVector(P.X, P.Y, PoliceZ);
		PoliceYaw = Yaw;
		PoliceZ = FMath::FInterpTo(PoliceZ, Z, Dt, 8.f);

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
		// chase along the loop rail; hold a camera-safe gap once directly behind the rider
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
		const float Z = DetourHeight(P, IsDetourPoint(P));
		PolicePos = FVector(P.X, P.Y, PoliceZ);
		PoliceYaw = Yaw;
		PoliceZ = FMath::FInterpTo(PoliceZ, Z, Dt, 8.f);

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
		FVector2D Pos;
		float Yaw = 0.f;
		Evaluate(*Car.Path, Car.S, Pos, Yaw);
		const bool bDetour = IsDetourPoint(Pos);
		Car.S += Car.Speed * (bDetour ? 0.62f : 1.f) * Dt;
		if (Car.S >= Car.Path->Length)
		{
			Car.S -= Car.Path->Length;
		}
		Evaluate(*Car.Path, Car.S, Pos, Yaw);
		const float Z = DetourHeight(Pos, bDetour);
		Car.Root->SetWorldLocationAndRotation(FVector(Pos.X, Pos.Y, Z), FRotator(0.f, Yaw, 0.f));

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
