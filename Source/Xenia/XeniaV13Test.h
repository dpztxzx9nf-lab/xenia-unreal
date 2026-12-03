#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XeniaV13Test.generated.h"

// v0.13 automated checks (-XeniaV13Test -XeniaBootSecs=4, standalone, -userdir isolated): the art pass. The world
// materials load and have the new parameters, the terrain and the planet use the textured land material, the sea
// uses the dark water (not the glow), the grade is muted (fog, sun, post, rock colours), the ink outline is gone,
// base pieces have their new parts, version. With -XeniaShots (a rendering run, e.g. -RenderOffscreen) it also
// saves screenshots of a few fixed views to Saved/Screenshots for a visual check.
// Logs "XeniaV13Test PASS/FAIL <check> <detail>" and "XeniaV13Test DONE pass=N fail=M"; -XeniaV06Quit exits afterwards.
UCLASS()
class XENIA_API AXeniaV13Test : public AActor
{
	GENERATED_BODY()
public:
	AXeniaV13Test();
	virtual void Tick(float Dt) override;
	static void MaybeStart(class APlayerController* PC);
private:
	void Check(const TCHAR* Name, bool bOk, const FString& Detail);
	int32 Step = 0, Pass = 0, Fail = 0, Shot = 0;
	float T = 0.f, Wait = 0.f;
	UPROPERTY() TObjectPtr<class ACameraActor> Cam;
	UPROPERTY() TArray<TObjectPtr<AActor>> Props;
};
