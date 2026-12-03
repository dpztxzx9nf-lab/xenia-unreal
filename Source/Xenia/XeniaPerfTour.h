#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XeniaPerfTour.generated.h"

// v0.21 performance pass (-XeniaPerfTour): the same five scenes every release, measured in a packaged build.
// Landing, Gilder's Rest, out at sea among the wildlife, a guarded camp, and the buggy at full speed.
// Logs "XeniaPerf scene=<name> frames= fps= p99_ms= frame_ms= game_ms= render_ms= gpu_ms=" per scene and marks
// each scene in the csvprofile capture, then quits.
UCLASS()
class XENIA_API AXeniaPerfTour : public AActor
{
	GENERATED_BODY()
public:
	AXeniaPerfTour();
	virtual void Tick(float Dt) override;
	static void MaybeStart(class APlayerController* PC);
private:
	void BeginScene(int32 I);
	void EndScene();
	int32 Scene = -1;
	float T = 0.f, SceneT = 0.f, Yaw = 0.f, Boot = 6.f;
	TArray<float> Frame, Game, Render, Gpu;
	TWeakObjectPtr<class AXeniaBuggy> Ride;
};
