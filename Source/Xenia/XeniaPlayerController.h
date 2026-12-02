#pragma once
#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "XeniaPlayerController.generated.h"

UCLASS()
class XENIA_API AXeniaPlayerController : public APlayerController
{
	GENERATED_BODY()
public:
	void InjectW(bool bDown);
};
