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

	static UXeniaSave* Get();   // loads once, cached for the session
	static void Store();
	// message to show on the main menu after a failed join/disconnect
	static FString& PendingNotice();
};
