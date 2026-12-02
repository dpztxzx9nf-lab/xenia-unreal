#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XeniaRange.generated.h"

class UStaticMeshComponent; class UMaterialInstanceDynamic;

// Test range target: a post with a plate and a head. Never dies; flashes and shows the last hit.
UCLASS()
class XENIA_API AXeniaTarget : public AActor
{
	GENERATED_BODY()
public:
	AXeniaTarget();
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;
	virtual float TakeDamage(float Amount, struct FDamageEvent const& Ev, AController* Inst, AActor* Causer) override;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Post;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Plate;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Head;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Mat;
	int32 Meters = 10;
	float Flash = 0.f, Swing = 0.f;
	int32 Hits = 0;
};

// v0.6 automated checks: -XeniaV06Test (standalone), then -XeniaV06Verify (a second run: settings came back from disk),
// and -XeniaV06Net (a client joined to a server: the server turns down empty-magazine fire).
// Logs "XeniaV06Test PASS/FAIL <check>" lines and "XeniaV06Test DONE pass=N fail=M"; -XeniaV06Quit exits afterwards.
UCLASS()
class XENIA_API AXeniaV06Test : public AActor
{
	GENERATED_BODY()
public:
	AXeniaV06Test();
	virtual void Tick(float Dt) override;
	static void MaybeStart(class APlayerController* PC);
private:
	void Check(const TCHAR* Name, bool bOk, const FString& Detail);
	int32 Step = 0, Pass = 0, Fail = 0;
	float T = 0.f, Wait = 0.f;
	bool bNet = false, bVerify = false;
	int32 ShotsAtStart = 0, SentAtStart = 0, TakenAtStart = 0, RoundsAtStart = 0;
	float Fov0 = 90.f;
};
