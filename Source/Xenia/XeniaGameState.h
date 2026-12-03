#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "XeniaTypes.h"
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
	UPROPERTY(Replicated) bool bRange = false;   // the test range (Settings > Controls > TEST RANGE)
	UPROPERTY(Replicated) FString ServerVersion;   // v0.8.1: the build the server runs; a client on an older one updates itself
	UPROPERTY(Replicated) int32 RestartSecs = -1;   // v0.8.1: seconds until a planned restart (-1 = none); clients check for the new version right away
	UPROPERTY(Replicated) FString Banner;
	UPROPERTY(Replicated) float BannerUntil = 0.f;
	UPROPERTY(Replicated) TArray<FString> Feed;
	UPROPERTY(Replicated) TArray<float> FeedTime;

	void AddFeed(const FString& S);
	void ShowBanner(const FString& S, float Seconds);
};
