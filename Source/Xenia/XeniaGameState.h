#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "XeniaTypes.h"
#include "XeniaObjects.h"
#include "XeniaGameState.generated.h"

UCLASS()
class XENIA_API AXeniaGameState : public AGameStateBase
{
	GENERATED_BODY()
public:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;

	UPROPERTY(Replicated) EXeniaMode Mode = EXeniaMode::Solo;
	UPROPERTY(Replicated) int32 Humans = 1;
	UPROPERTY(Replicated) bool bPvP = false;     // open PvP outside the safe zone (the always-on world)
	UPROPERTY(Replicated) FString ServerVersion;   // v0.8.1: the build the server runs; a client on an older one updates itself
	UPROPERTY(Replicated) int32 RestartSecs = -1;   // v0.8.1: seconds until a planned restart (-1 = none); clients check for the new version right away
	UPROPERTY(Replicated) FString Banner;
	UPROPERTY(Replicated) float BannerUntil = 0.f;
	UPROPERTY(Replicated) TArray<FString> Feed;
	UPROPERTY(Replicated) TArray<float> FeedTime;
	UPROPERTY(Replicated) FXeniaObjDeltas ObjDeltas;   // v0.21: world objects that are damaged or gone (XeniaObjects.h)
	// v0.24 weather (copied from AXeniaWeather so the HUD can read it on clients)
	UPROPERTY(Replicated) uint8 WeatherKind = 0;
	UPROPERTY(Replicated) uint8 RainPct = 0;
	UPROPERTY(Replicated) uint8 WindYaw = 0;
	UPROPERTY(Replicated) uint8 WindKph = 4;
	UPROPERTY(Replicated) int8 TempC = 22;

	void AddFeed(const FString& S);
	void ShowBanner(const FString& S, float Seconds);
};
