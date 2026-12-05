#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XeniaPhysBench.generated.h"

// -XeniaPhysBench: what the physics costs. Drops 6 buggies, 24 loot cases and stone debris beside the player and
// keeps them moving (re-dropped every 3 s), then logs one line:
// "XeniaPhysBench frames= fps= frame_ms= frame_p99_ms= game_ms= game_p99_ms= substepping= max_substeps= substep_dt="
UCLASS()
class XENIA_API AXeniaPhysBench : public AActor
{
	GENERATED_BODY()
public:
	AXeniaPhysBench();
	virtual void Tick(float Dt) override;
	static void MaybeStart(class APlayerController* PC);
private:
	float T = 0.f, DropT = 0.f;
	bool bSpawned = false;
	FVector Home = FVector::ZeroVector;
	TArray<TWeakObjectPtr<AActor>> Bodies;
	TArray<float> Frame, Game;
	TArray<FVector> DebrisAt;
};
