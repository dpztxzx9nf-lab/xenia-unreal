#include "XeniaSave.h"
#include "Kismet/GameplayStatics.h"

static const TCHAR* XeniaSlotName = TEXT("XeniaProfile");

UXeniaSave* UXeniaSave::Get()
{
	static UXeniaSave* Cached = nullptr;
	if (!Cached)
	{
		Cached = Cast<UXeniaSave>(UGameplayStatics::LoadGameFromSlot(XeniaSlotName, 0));
		if (!Cached) Cached = Cast<UXeniaSave>(UGameplayStatics::CreateSaveGameObject(UXeniaSave::StaticClass()));
		Cached->AddToRoot();
	}
	return Cached;
}

void UXeniaSave::Store() { UGameplayStatics::SaveGameToSlot(Get(), XeniaSlotName, 0); }

FString& UXeniaSave::PendingNotice() { static FString S; return S; }
