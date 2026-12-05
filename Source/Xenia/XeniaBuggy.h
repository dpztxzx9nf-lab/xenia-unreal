// v0.14 VEHICLES, stage 1: the Dune Buggy. Anyone can hop in (E), drive (WASD, Space = handbrake), and get out (E).
// The driver's own machine drives it (so it feels instant) and sends where it is to the server, which checks the
// speed before it believes it; everyone else sees the server's copy. It floats (slowly) on the sea, so the Bone
// Isles and the far coasts are a drive away. Ramming a Rattler at speed hurts it.
#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XeniaBuggy.generated.h"

class UBoxComponent; class UStaticMeshComponent; class UPointLightComponent;

UCLASS()
class XENIA_API AXeniaBuggy : public AActor
{
	GENERATED_BODY()
public:
	AXeniaBuggy();
	virtual void Tick(float Dt) override;
	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void PostNetReceiveLocationAndRotation() override;
	virtual void OnRep_ReplicatedMovement() override;

	static constexpr float MaxSpeed = 2600.f;     // 94 km/h on land
	static constexpr float WaterSpeed = 750.f;    // floating
	static constexpr float UseRange = 420.f;
	static constexpr float BoatSpeed = 2100.f;    // v0.16: the Sea Skiff, 76 km/h on open water
	static constexpr float BoatBeached = 120.f;   // it only scrapes along the sand
	static constexpr float BoatMaxAboveSea = 100.f; // the ground it may sit on, above the waterline (anti-cheat and sim agree)

	// v0.16 VEHICLES stage 2: the same class is also the Sea Skiff (Craft = 1): a boat for the southern sea.
	// v0.17: Craft 2 is the Sea Dart, a fast sleek boat that is clearly quicker than the skiff.
	UPROPERTY(Replicated) uint8 Craft = 0;   // 0 Dune Buggy, 1 Sea Skiff, 2 Sea Dart
	static constexpr float DartSpeed = 3700.f;    // v0.17: 133 km/h on open water
	bool IsBoat() const { return Craft >= 1; }
	bool IsDart() const { return Craft == 2; }
	float TopSpeed() const { return IsDart() ? DartSpeed : (IsBoat() ? BoatSpeed : MaxSpeed); }
	const TCHAR* CraftName() const { return IsDart() ? TEXT("Sea Dart") : (IsBoat() ? TEXT("Sea Skiff") : TEXT("Dune Buggy")); }
	// a spot of open water (deeper than MinDepth) near XY, searching outward; false when there is none within 'Reach'
	static bool WaterSpotNear(const UWorld* W, const FVector2D& XY, float MinDepth, float Reach, FVector& Out);
	// Step 2: vehicles come from world rules (seeded): buggies on open, level, dry country; skiffs moored off real shores; darts out at sea
	static void SpawnWorldVehicles(UWorld* W);
	static int32 NumBuggies;
	static int32 NumSkiffs;
	static int32 NumDarts;
	// a parked vehicle waits, frozen, until the ground under it has streamed in (else it would fall through the unbuilt world)
	bool GroundReady() const;
	bool bAwaitGround = false;
	FTimerHandle GroundPoll;
	void PollGround();

	UPROPERTY(ReplicatedUsing = OnRep_Driver) TObjectPtr<class AXeniaCharacter> Driver;
	UPROPERTY(Replicated) uint8 Paint = 0;
	UFUNCTION() void OnRep_Driver();

	// server
	bool Enter(class AXeniaCharacter* C);
	void Exit(bool bForced);
	// driver's machine
	void SetInput(float Throttle, float Steer, bool bBrake) { InThrottle = Throttle; InSteer = Steer; bInBrake = bBrake; }
	float SpeedKmh() const { return FVector(Vel.X, Vel.Y, 0.f).Size() * 0.036f; }
	bool IsFloating() const { return bFloating; }
	bool LocallyDriven() const;
	UFUNCTION(Server, Unreliable) void ServerSync(FVector_NetQuantize10 Loc, float Yaw, float Pitch, float Roll, FVector_NetQuantize10 V);
	UFUNCTION(Server, Reliable) void ServerRam(AActor* R, float Speed);   // a Rattler or (v0.15) an animal

	static float TestThrottle;   // net test: hold the throttle without a keyboard
	// test hook: drive for Dt seconds with this input (any machine)
	void Simulate(float Dt);
	void SimulateBoat(float Dt);
	FVector Vel = FVector::ZeroVector;
	// v0.21 Chaos: who simulates, and test hooks that drive through the real physics over time
	bool ShouldSimulate() const;
	void StopDead();
	void TestDrive(float Throttle, float Steer, bool bBrake, float Secs);
	bool IsSimulating() const;
	void WakeSim();   // v0.22: turn Tick back on when a driver, a hit or a test needs the body

private:
	void Build();
	void BuildBoat();
	void BuildDart();
	void SettleOnGround();
	void SetupBody(bool bSim);
	UFUNCTION() void OnBoxHit(UPrimitiveComponent* Me, AActor* Other, UPrimitiveComponent* OtherComp, FVector Impulse, const FHitResult& Hit);
	UFUNCTION() void OnBoxWake(UPrimitiveComponent* WakingComp, FName Bone);
	FVector NetLoc = FVector::ZeroVector, NetVel = FVector::ZeroVector, PrevVel = FVector::ZeroVector;
	FRotator NetRot = FRotator::ZeroRotator;
	FVector Anchor = FVector::ZeroVector;
	float NetAge = 0.f, DbgT = 0.f, ParkT = 0.f, TestT = 0.f, TestTh = 0.f, TestSt = 0.f, FlipT = 0.f;
	float Comp[4] = { 0.f, 0.f, 0.f, 0.f };
	bool bNet = false, bTestBr = false;
	UPROPERTY() TObjectPtr<UBoxComponent> Box;
	UPROPERTY() TObjectPtr<USceneComponent> Body;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Wheels;
	UPROPERTY() TObjectPtr<UPointLightComponent> Lamp;
	UPROPERTY() TObjectPtr<class UAudioComponent> Hum;
	float InThrottle = 0.f, InSteer = 0.f; bool bInBrake = false;
	bool bFloating = false, bGrounded = false;
	float WakeT = 0.f, SyncT = 0.f, WheelSpin = 0.f, LastSyncAt = -1.f, RamCd = 0.f, IdleT = 0.f, NoiseT = 0.f;
	FVector LastServerLoc = FVector::ZeroVector;
};
