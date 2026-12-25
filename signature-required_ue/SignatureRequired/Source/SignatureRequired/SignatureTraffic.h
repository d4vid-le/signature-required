// Copyright (c) dblab. Signature Required.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SignatureTraffic.generated.h"

struct FSignatureTrafficPath
{
	TArray<FVector2D> Points;
	TArray<float> Dist;
	float Length = 0.f;
};

/**
 * Two-way city traffic + police pursuit for Lvl_City.
 *  - normal cars drive around the 288 m loop in both directions (CCW inner lane, CW outer lane),
 *    detouring up onto the north sidewalk around the roadwork blockade on the bottom street
 *  - the police car cruises the CCW inner lane; when the rider overtakes it (or rides into view ahead)
 *    it switches to chase mode and accelerates after the rider until the rider pulls far enough ahead
 *    or breaks line of sight, or slows down and gets busted.
 */
UCLASS()
class SIGNATUREREQUIRED_API ASignatureTraffic : public AActor
{
	GENERATED_BODY()

public:
	ASignatureTraffic();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	struct FTrafficCar
	{
		USceneComponent* Root = nullptr;
		const FSignatureTrafficPath* Path = nullptr;
		float S = 0.f;
		float Speed = 0.f;
		float HalfWidth = 110.f;
		float HalfLength = 210.f;
	};

	TArray<FSignatureTrafficPath> Paths;
	TArray<FTrafficCar> Cars;

	// police unit
	USceneComponent* PoliceRoot = nullptr;
	FVector PolicePos = FVector(0.f, 0.f, 0.6f);
	float PoliceYaw = 0.f;
	float PoliceSpeed = 700.f;
	float PolicePathS = 10600.f;
	float PoliceZ = 0.6f;
	int32 PoliceMode = 0; // 0 = patrol, 1 = chase
	float PoliceLostTimer = 0.f;
	float PoliceCooldown = 0.f;
	float PoliceCaughtTimer = 0.f;

	void BuildPath(FSignatureTrafficPath& Out, bool bReverse);
	float FindNearestS(const FSignatureTrafficPath& P, const FVector2D& WorldXY) const;
	USceneComponent* BuildVehicleRoot(const FString& Kind);
	void AddVehicle(const FString& Kind, int32 Direction, float StartCm, float SpeedCmPerSec);
	void AddPolice(float StartCm);
	void Evaluate(const FSignatureTrafficPath& Path, float S, FVector2D& OutPos, float& OutYawDeg) const;
	void UpdatePolice(float Dt, class ASignatureBikePawn* Bike);
	bool HasLineOfSight(const FVector& From, const FVector& To, const AActor* IgnoreA, const AActor* IgnoreB) const;
};
