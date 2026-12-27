// Copyright (c) dblab. Signature Required.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SignatureTraffic.generated.h"

class ASignatureBikePawn;
class UPointLightComponent;

struct FSignatureTrafficPath
{
	TArray<FVector2D> Points;
	TArray<float> Dist;
	float Length = 0.f;
};

/**
 * Two-way city traffic + single-cruiser police pursuit for Lvl_City.
 *  - normal cars drive around the 288 m loop in both directions (CCW inner lane, CW outer lane)
 *  - ONE police cruiser patrols the centre loop and spots the rider from any angle within range
 *    with line of sight (short warning beat), then pursues the rider's breadcrumb trail: the
 *    drivable line the rider actually takes (corners, lane changes, U-turns, jinks), sampled while
 *    spotting/chasing. A pure-pursuit car steers along that trail and tails the rider at FollowGap
 *    with periodic lunges toward SurgeGap; contact only happens when the rider slows or turns into
 *    the car. When the rider leaves drivable road (park, ramp, sidewalk cut) the trail breaks and
 *    the cruiser falls back to its right-hand-lane road graph until the rider rejoins the road.
 *    The car-footprint check rejects any crumb or move that does not fit; a blocked car backs out
 *    and re-routes instead of stalling.
 *  - break away by breaking line of sight beyond 20 m (or stretching the gap past 85 m); the EVADE
 *    bar fills and "LOST THEM!" pays a score bonus. After a 4 s cooldown the same cruiser is
 *    dispatched back behind the rider at rolling speed and re-acquires. Never a second chase unit.
 *  - the chaser's front grill adds to a draining BUSTED meter (3 quick clips from empty fill it;
 *    sustained overlap fills it; it drains once clear). Full meter = GAME OVER (Busted).
 *  - R restarts the ride, rewinds the cruiser to its spawn mark and clears the pursuit state.
 *    The roof light bar flashes and the rider's siren loop wails during SPOTTED / CHASE.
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
		FString Kind;
		int32 PathIndex = 0;
		float S = 0.f;
		float Speed = 0.f;
		float HalfWidth = 110.f;
		float HalfLength = 210.f;
		/** Damage/knockback weight per vehicle class (car 1.0, van 1.2, truck 1.45, bus 1.65). */
		float MassScale = 1.f;
		/** Last evaluated world pose (used for the weave-between-vehicles corridor test). */
		FVector2D Pos = FVector2D::ZeroVector;
		float Yaw = 0.f;
	};

	TArray<FSignatureTrafficPath> Paths;
	TArray<FTrafficCar> Cars;

	// ---- police road graph (directed right-hand lanes between intersections)
	struct FPoliceLaneNode
	{
		FVector2D Pos = FVector2D::ZeroVector;
		TArray<int32> OutEdges;
	};

	struct FPoliceLaneEdge
	{
		int32 From = -1;
		int32 To = -1;
		int32 Reverse = -1;
		FVector2D Dir = FVector2D::ZeroVector;
		FVector2D Right = FVector2D::ZeroVector;
		float Length = 0.f;
	};

	struct FPoliceRoutePath
	{
		TArray<FVector2D> Points;
		TArray<float> Dist;
		float Length = 0.f;
	};

	enum class EPoliceRole : uint8
	{
		Patrol,
		/** Has seen the rider: short warning beat while closing before the chase launches. */
		Ready,
		Chase
	};

	struct FPoliceUnit
	{
		USceneComponent* Root = nullptr;
		FVector Pos = FVector(0.f, 0.f, 0.6f);
		float Yaw = 0.f;
		float Speed = 0.f;
		float Z = 0.6f;
		EPoliceRole Role = EPoliceRole::Patrol;

		/** Current lane-following route and distance travelled along it. */
		FPoliceRoutePath Route;
		float RouteS = 0.f;
		bool bHasRoute = false;
		/** >= 0 when the current route was built for a patrol leg; -1 for a pursuit route. */
		int32 RoutePatrolLeg = -1;

		/** Cyclic patrol beat (node ids); PatrolLeg is the leg currently being targeted. */
		TArray<int32> PatrolBeat;
		int32 PatrolLeg = 0;

		float ReplanTimer = 0.f;

		/** Runtime recovery if forward progress ever stalls. */
		float StuckTimer = 0.f;
		int32 StuckRecoveries = 0;
		float RecoverTimer = 0.f;
		/** Brief warning beat between spotting the rider and going full chase. */
		float ReadyTimer = 0.f;

		/** Contact latches. */
		bool bGrillTouching = false;
		float GrillCooldown = 0.f;

		/** Committed pursuit target (hysteresis: a new target edge must persist before switching). */
		int32 ChaseTargetEdge = INDEX_NONE;
		float ChaseTargetProgress = 0.f;
		int32 PendingTargetEdge = INDEX_NONE;
		float PendingTargetTime = 0.f;

		// ---- rider breadcrumb trail (the drivable line the rider actually took, sampled while
		// spotting/chasing). The chaser follows this directly so it copies every corner, lane
		// change, U-turn and jink instead of driving to a lane look-ahead point.
		struct FPoliceTrailPoint
		{
			FVector2D Pos = FVector2D::ZeroVector;
			float Time = 0.f;
			bool bBreakBefore = false;
		};
		TArray<FPoliceTrailPoint> Trail;
		bool bTrailSampled = false;
		FVector2D TrailLastSample = FVector2D::ZeroVector;
		float TrailTime = 0.f;
		int32 TrailSegment = 0;
		/** Monotonic cursor: the oldest crumb the chaser is still pursuing (never walks back up the trail). */
		int32 TrailCursor = 0;

		/** Pursuit driving state (trail follow, lunge, blocked / reverse recovery). */
		bool bTrailDriving = false;
		float TrailBlockedTimer = 0.f;
		float TrailReverseTimer = 0.f;
		float TrailGraphHold = 0.f;
		float SurgeCooldown = 0.f;
		float SurgeTime = 0.f;
		/** Seconds the rider has sat nearly still right in front of the chasing cruiser. */
		float StillTime = 0.f;
		float ChaseDesiredSpeed = 0.f;
		float ChaseGapNow = 0.f;
		/** Last pure-pursuit steering target / error (telemetry + headless test log). */
		FVector2D TrailTarget = FVector2D::ZeroVector;
		float TrailYawErrDeg = 0.f;
	};

	/** The one and only police cruiser. */
	FPoliceUnit Unit;

	/** Roof light bar: alternating red/blue point lights that flash during SPOTTED / CHASE. */
	UPROPERTY()
	TObjectPtr<UPointLightComponent> RedLightBar;
	UPROPERTY()
	TObjectPtr<UPointLightComponent> BlueLightBar;
	float LightFlashTime = 0.f;
	bool bRedLightOn = false;
	bool bBlueLightOn = false;
	void UpdatePoliceLightBar(float Dt);

	/** Tunables (cm, seconds, cm/s) exposed for editor/test tuning. */
	UPROPERTY(EditAnywhere, Category = "Police|Tuning")
	float SpotRange = 3500.f;
	UPROPERTY(EditAnywhere, Category = "Police|Tuning")
	float SpotHoldTime = 0.15f;
	UPROPERTY(EditAnywhere, Category = "Police|Tuning")
	float SpotBeatTime = 0.6f;
	UPROPERTY(EditAnywhere, Category = "Police|Tuning")
	float ChasePressure2Time = 10.f;
	UPROPERTY(EditAnywhere, Category = "Police|Tuning")
	float ChasePressure3Time = 20.f;
	/** Pressure-level chase top speeds: must be able to match the bike's 1675 cm/s pedal top. */
	UPROPERTY(EditAnywhere, Category = "Police|Tuning")
	float ChaseTopSpeed1 = 1800.f;
	UPROPERTY(EditAnywhere, Category = "Police|Tuning")
	float ChaseTopSpeed2 = 1880.f;
	UPROPERTY(EditAnywhere, Category = "Police|Tuning")
	float ChaseTopSpeed3 = 1960.f;
	UPROPERTY(EditAnywhere, Category = "Police|Tuning")
	float ChaseCornerSpeed1 = 1000.f;
	UPROPERTY(EditAnywhere, Category = "Police|Tuning")
	float ChaseCornerSpeed2 = 1100.f;
	UPROPERTY(EditAnywhere, Category = "Police|Tuning")
	float ChaseCornerSpeed3 = 1200.f;
	/** Extra top speed when the gap opens beyond RubberBandGap (ramps in over 10 m). */
	UPROPERTY(EditAnywhere, Category = "Police|Tuning")
	float RubberBandExtraSpeed = 400.f;
	UPROPERTY(EditAnywhere, Category = "Police|Tuning")
	float RubberBandGap = 900.f;
	/** Hard ceiling for the catch-up speed (above an Adrenaline Rush bike's 1842 cm/s). */
	UPROPERTY(EditAnywhere, Category = "Police|Tuning")
	float MaxChaseSpeed = 2300.f;
	/** Tailing distance the chaser settles at while the rider is at speed (centre-to-centre cm). */
	UPROPERTY(EditAnywhere, Category = "Police|Tuning")
	float FollowGap = 620.f;
	/** Lunge distance: periodically the chaser closes to this gap for a burst of pressure. */
	UPROPERTY(EditAnywhere, Category = "Police|Tuning")
	float SurgeGap = 340.f;
	UPROPERTY(EditAnywhere, Category = "Police|Tuning")
	float SurgeDuration = 1.1f;
	UPROPERTY(EditAnywhere, Category = "Police|Tuning")
	float SurgeCooldown = 2.8f;
	/** Braking-distance envelope used to limit closing speed toward the gap target. */
	UPROPERTY(EditAnywhere, Category = "Police|Tuning")
	float FollowBrakeDecel = 520.f;
	UPROPERTY(EditAnywhere, Category = "Police|Tuning")
	float OffRoadLaneDist = 450.f;
	UPROPERTY(EditAnywhere, Category = "Police|Tuning")
	float EvadeHiddenDist = 2000.f;
	/** Far escape: only reachable by genuinely stretching the gap (visible chases stay live). */
	UPROPERTY(EditAnywhere, Category = "Police|Tuning")
	float EvadeFarDist = 8500.f;
	UPROPERTY(EditAnywhere, Category = "Police|Tuning")
	float EvadeFillTime = 2.4f;
	UPROPERTY(EditAnywhere, Category = "Police|Tuning")
	float EvadeDrainTime = 1.25f;
	UPROPERTY(EditAnywhere, Category = "Police|Tuning")
	float EvadeGrace = 1.5f;
	UPROPERTY(EditAnywhere, Category = "Police|Tuning")
	float EvadeOffRoadMult = 1.35f;
	UPROPERTY(EditAnywhere, Category = "Police|Tuning")
	float DispatchCooldown = 4.0f;
	UPROPERTY(EditAnywhere, Category = "Police|Tuning")
	float DispatchBackDist = 3300.f;
	UPROPERTY(EditAnywhere, Category = "Police|Tuning")
	float NearMissGapMax = 365.f;
	UPROPERTY(EditAnywhere, Category = "Police|Tuning")
	float NearMissLateral = 130.f;
	UPROPERTY(EditAnywhere, Category = "Police|Tuning")
	float NearMissCooldown = 3.0f;
	UPROPERTY(EditAnywhere, Category = "Police|Tuning")
	float NearMissAdrenaline = 15.f;
	UPROPERTY(EditAnywhere, Category = "Police|Tuning")
	float AdrenalineCloseRatePerSec = 10.f;
	UPROPERTY(EditAnywhere, Category = "Police|Tuning")
	float AdrenalineFarRatePerSec = 2.f;
	UPROPERTY(EditAnywhere, Category = "Police|Tuning")
	float AdrenalineOffRoadBonus = 3.f;

	bool bChaseActive = false;
	bool bAwaitingDispatch = false;
	/** Seconds until the next dispatch/spot is allowed. */
	float PursuitCooldown = 0.f;
	/** Seconds since the current chase launched. */
	float ChaseTime = 0.f;
	/** 0..1 escape progress while chased. */
	float EvadeProgress = 0.f;
	bool bEvading = false;
	/** Continuous-sight accumulator for spotting. */
	float SightTime = 0.f;
	float NearMissCooldownLeft = 0.f;
	int32 LastRideSerial = 0;

	/** Car-legal lane graph. */
	TArray<FPoliceLaneNode> PoliceNodes;
	TArray<FPoliceLaneEdge> PoliceEdges;
	/** Transitions / straight edges that failed the car-footprint test. */
	TSet<uint64> BlockedPoliceTurns;
	TSet<int32> BlockedPoliceEdges;
	int32 PoliceTurnsTested = 0;

	// headless verification via -PoliceTest (single cruiser: clean follow -> evade -> redispatch -> busted)
	bool bPoliceDriveTest = false;
	float PoliceDriveTestTime = 0.f;
	float PoliceDriveTestLogTimer = 0.f;
	bool bPoliceTest = false;
	int32 PoliceTestStage = 0;
	float PoliceTestStageTime = 0.f;
	bool bPoliceTestLoggedChase = false;
	bool bPoliceTestLoggedClean = false;
	bool bPoliceTestLoggedEscape = false;
	bool bPoliceTestLoggedRedispatch = false;
	bool bPoliceTestLoggedClip1 = false;
	bool bPoliceTestLoggedDrain = false;
	bool bPoliceTestLoggedClip2 = false;
	bool bPoliceTestDone = false;
	float PoliceTestCleanClipStart = 0.f;
	float PoliceTestDrainStartMeter = 0.f;
	float PoliceTestEscapeScoreStart = 0.f;

	// headless moving-pursuit verification via -PolicePursuitTest
	bool bPolicePursuitTest = false;
	int32 PursuitTestStage = 0;
	float PursuitTestStageTime = 0.f;
	int32 PursuitTestSeg = 0;
	FVector2D PursuitTestPos = FVector2D::ZeroVector;
	float PursuitTestYaw = 0.f;
	float PursuitTestGapMax = 0.f;
	float PursuitTestGapMin = 1e9f;
	float PursuitTestStallTime = 0.f;
	float PursuitTestClipsStart = 0.f;
	float PursuitTestEscapeScoreStart = 0.f;
	float PursuitTestLogTimer = 0.f;
	bool bPursuitTestDone = false;
	bool bPursuitTestEscapeLogged = false;
	bool bPursuitTestRedispatchLogged = false;

	/** Traffic weave reward state: cooldowns per car pair / per car, reset each run. */
	TArray<float> WeavePairCooldown;
	TArray<float> WeaveCarLock;
	float TrafficElapsed = 0.f;

	// headless verification via -TrafficTest (layout + weave corridor reward)
	bool bTrafficTest = false;
	int32 TrafficTestStage = 0;
	float TrafficTestTime = 0.f;
	int32 TrafficTestWeaveCarA = -1;
	int32 TrafficTestWeaveCarB = -1;

	void BuildPath(FSignatureTrafficPath& Out, const TArray<FVector2D>& Tour, bool bReverse);
	float FindNearestS(const FSignatureTrafficPath& P, const FVector2D& WorldXY) const;
	USceneComponent* BuildVehicleRoot(const FString& Kind);
	void AddVehicle(const FString& Kind, int32 PathIndex, float StartCm, float SpeedCmPerSec);
	void Evaluate(const FSignatureTrafficPath& Path, float S, FVector2D& OutPos, float& OutYawDeg) const;
	/** Rewards the rider for threading the gap between two passing vehicles (one per pair, with cooldowns). */
	void UpdateWeaveRewards(float Dt, ASignatureBikePawn* Bike);
	bool TryWeaveCorridor(const FTrafficCar& CCW, const FTrafficCar& CW, const FVector2D& BikePos, float& OutCorridorCm) const;
	void TickTrafficTest(float Dt, ASignatureBikePawn* Bike);

	// ---- police graph + routing
	void BuildPoliceGraph();
	void ValidatePoliceGraph();
	int32 FindOrAddPoliceNode(const FVector2D& Pos);
	void AddPoliceRoad(const FVector2D& A, const FVector2D& B);
	int32 FindPoliceEdge(int32 FromNode, int32 ToNode) const;
	FVector2D LanePoint(int32 EdgeIdx, float Progress) const;
	FVector2D LaneForward(int32 EdgeIdx) const;
	FVector2D LaneRight(int32 EdgeIdx) const;
	bool IsInsideNodeZone(const FVector2D& P) const;
	bool ProjectToLane(const FVector2D& P, const FVector2D& PreferDir, bool bUseDir,
		int32& OutEdge, float& OutProgress, float& OutDist) const;
	bool FindCurrentStraight(const FPoliceUnit& U, int32& OutEdge, float& OutProgress) const;
	bool PlanPoliceRoute(int32 StartEdge, int32 GoalEdge, TArray<int32>& OutEdges) const;
	bool BuildPoliceRoute(const FPoliceUnit& U, int32 StartEdge, float StartProgress,
		int32 GoalEdge, float GoalProgress, FPoliceRoutePath& OutPath) const;
	void AppendPoliceLine(FPoliceRoutePath& Path, const FVector2D& To, float Step = 55.f) const;
	void AppendTurn(FPoliceRoutePath& Path, int32 InEdge, int32 OutEdge) const;
	void FinalizePoliceRoute(FPoliceRoutePath& Path) const;
	void EvaluatePoliceRoute(const FPoliceRoutePath& Path, float S, FVector2D& OutPos, float& OutYawDeg) const;
	bool ValidateCarPose(const FVector2D& Pos, float YawDeg) const;

	// ---- single-cruiser pursuit state machine
	void AddPolice();
	void SetupPoliceBeats();
	void ResetPolicePursuit(const FVector2D& PawnXY);
	void SetUnitPose(FPoliceUnit& U, const FVector2D& P, float YawDeg, float SpeedCmPerSec);
	void ResetPoliceTrail();
	void UpdatePoliceTrail(float Dt, const FVector2D& BikePos, const FVector2D& BikeVel, const FVector2D& BikeFwd);
	bool IsTrailPointDrivable(const FVector2D& Pos, float YawDeg) const;
	float DistanceToLaneNetwork(const FVector2D& Pos) const;
	bool CollectTrailPath(const FVector2D& CarPos, const FVector2D& BikePos, bool bBikeDrivable,
		TArray<FVector2D>& OutPath, float& OutNearestDist, bool& bOutEndsAtBike);
	bool FindNewestTrailEntry(const FVector2D& CarPos, FVector2D& OutEntry, float& OutDist) const;
	float GetChaseTopSpeed(float Gap) const;
	float TrailCornerSpeedLimit(const FPoliceUnit& U, const TArray<FVector2D>& Path, float CornerSpeed) const;
	void DriveTrailPursuit(FPoliceUnit& U, float Dt, float DesiredSpeed, float Accel, float BrakeDecel,
		float CornerSpeed, const TArray<FVector2D>& Path);
	bool ComputeBikeLaneTarget(const FVector2D& BikePos, const FVector2D& BikeVel, const FVector2D& BikeFwd,
		int32& OutEdge, float& OutProgress, bool& bOutOffRoad) const;
	bool ComputeDispatchPose(const FVector2D& BikePos, const FVector2D& BikeVel, const FVector2D& BikeFwd,
		FVector2D& OutPos, float& OutYaw) const;
	void SpotUnit(ASignatureBikePawn* Bike, const TCHAR* Reason);
	void StartChase(ASignatureBikePawn* Bike, const TCHAR* Reason);
	void EndChase(ASignatureBikePawn* Bike, const TCHAR* Reason);
	int32 GetPressureLevel() const;
	void GetPressureSpeeds(float& OutTopSpeed, float& OutCornerSpeed) const;
	void DispatchUnit(ASignatureBikePawn* Bike);
	void UpdateDetection(float Dt, const FVector& PawnLoc, ASignatureBikePawn* Bike);
	void UpdatePatrolUnit(FPoliceUnit& U, float Dt);
	void UpdateReadyUnit(FPoliceUnit& U, float Dt, ASignatureBikePawn* Bike);
	void UpdateChaseUnit(FPoliceUnit& U, float Dt, ASignatureBikePawn* Bike, float CornerSpeed,
		bool& bOutCanSee, float& OutDist, bool& bOutOffRoad);
	float CornerSpeedLimitForUnit(const FPoliceUnit& U, float CornerSpeed) const;
	void DriveUnit(FPoliceUnit& U, float Dt, float DesiredSpeed, float Accel, float BrakeDecel, bool bUseCornerLimit, float CornerSpeed);
	void TickPoliceTest(float Dt, ASignatureBikePawn* Bike, const FVector& PawnLoc);
	void TickPolicePursuitTest(float Dt, ASignatureBikePawn* Bike, const FVector& PawnLoc);
	void UpdatePolice(float Dt, class ASignatureBikePawn* Bike);
	bool HasLineOfSight(const FVector& From, const FVector& To, const AActor* IgnoreA, const AActor* IgnoreB) const;
};
