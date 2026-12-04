#include "XeniaGameState.h"
#include "Net/UnrealNetwork.h"

void AXeniaGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AXeniaGameState, Mode);
	DOREPLIFETIME(AXeniaGameState, Humans);
	DOREPLIFETIME(AXeniaGameState, bPvP);
	DOREPLIFETIME(AXeniaGameState, ServerVersion);
	DOREPLIFETIME(AXeniaGameState, RestartSecs);
	DOREPLIFETIME(AXeniaGameState, Banner);
	DOREPLIFETIME(AXeniaGameState, BannerUntil);
	DOREPLIFETIME(AXeniaGameState, Feed);
	DOREPLIFETIME(AXeniaGameState, FeedTime);
	DOREPLIFETIME(AXeniaGameState, ObjDeltas);
	DOREPLIFETIME(AXeniaGameState, WeatherKind);
	DOREPLIFETIME(AXeniaGameState, RainPct);
	DOREPLIFETIME(AXeniaGameState, WindYaw);
	DOREPLIFETIME(AXeniaGameState, WindKph);
	DOREPLIFETIME(AXeniaGameState, TempC);
}

void AXeniaGameState::AddFeed(const FString& S)
{
	Feed.Add(S); FeedTime.Add(GetServerWorldTimeSeconds());
	UE_LOG(LogTemp, Log, TEXT("XeniaFeed %s"), *S);
	while (Feed.Num() > 4) { Feed.RemoveAt(0); FeedTime.RemoveAt(0); }
}

void AXeniaGameState::ShowBanner(const FString& S, float Seconds)
{
	UE_LOG(LogTemp, Log, TEXT("XeniaBanner %s"), *S);
	Banner = S; BannerUntil = GetServerWorldTimeSeconds() + Seconds;
}
