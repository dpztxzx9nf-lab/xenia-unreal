#pragma once
#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "XeniaTypes.h"
#include "XeniaSave.generated.h"

UCLASS()
class XENIA_API UXeniaSave : public USaveGame
{
	GENERATED_BODY()
public:
	UPROPERTY() FXeniaLoadout Loadout;
	UPROPERTY() FString LastJoin;
	UPROPERTY() int32 DuelWins = 0;
	UPROPERTY() int32 DuelLosses = 0;
	UPROPERTY() TArray<FXeniaGun> Armory;   // looted guns, newest last (max 24)
	UPROPERTY() int32 CampsCleared = 0;
	// ore stockpile: every unit mined is banked here (feeds the base / crafting loop)
	UPROPERTY() TArray<int32> Stockpile;   // per Xenia::OreName tier
	UPROPERTY() int32 OreValueBanked = 0;
	UPROPERTY() int32 DeepestTier = 0;
	int32 StockpileValue() const;

	static UXeniaSave* Get();   // loads once, cached for the session
	static void Store();
	static void MarkDirty();          // store soon (mining banks ore many times a second)
	static void FlushIfDirty(float Dt);
	// message to show on the main menu after a failed join/disconnect
	static FString& PendingNotice();
};
