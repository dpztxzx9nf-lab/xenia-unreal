#pragma once
#include "CoreMinimal.h"
#include "AIController.h"
#include "XeniaBotController.generated.h"

// Solo duel opponent: strafes, keeps mid range, aims with a human-ish reaction time and error.
UCLASS()
class XENIA_API AXeniaBotController : public AAIController
{
	GENERATED_BODY()
public:
	AXeniaBotController();
	virtual void Tick(float Dt) override;
private:
	class AXeniaCharacter* FindEnemy() const;
	float StrafeT = 0.f, StrafeDir = 1.f, SeenT = 0.f, BurstT = 0.f, RepathT = 0.f, JumpT = 3.f;
	FRotator AimErr = FRotator::ZeroRotator;
	FRotator Aim = FRotator::ZeroRotator;
	bool bAimInit = false, bBursting = false;
};
