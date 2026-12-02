#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "XeniaGameMode.generated.h"

UCLASS()
class XENIA_API AXeniaGameMode : public AGameModeBase
{
	GENERATED_BODY()
public:
	AXeniaGameMode();
	virtual void StartPlay() override;
	virtual void Tick(float DeltaSeconds) override;
private:
	bool GroundAt(const FVector2D& XY, FVector& Out) const;
	void SpawnRattler(bool bFar);
	void WriteLagResults();

	void TickDemo(float Dt);
	bool bDemo = false;
	float DemoT = 0.f, DemoLogT = 0.f;
	float RespawnT = 0.f;
	float NavCheckT = 6.f;
	int32 TargetRattlers = 6;
	// optional input-lag self test (-XeniaLagTest), same method as the earlier engine test
	enum class EPhase : uint8 { Off, Warmup, IdleWait, ArmPending, Armed, Done };
	EPhase Phase = EPhase::Off;
	int32 IdleLeft = 2;
	float Warm = 2.f;
	bool bMoved = false;
	double LagT0 = 0.0;
	FVector RestLocation = FVector::ZeroVector;
	TArray<double> SamplesMs;
};
