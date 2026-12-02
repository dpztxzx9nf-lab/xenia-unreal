#include "XeniaSave.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Parse.h"
#include "Misc/CommandLine.h"

// -XeniaProfile=Name uses a separate save slot (XeniaProfile_Name) so automated test runs
// never touch the real profile.
static const FString& SlotName()
{
	static FString S;
	if (S.IsEmpty())
	{
		FString P;
		S = FParse::Value(FCommandLine::Get(), TEXT("XeniaProfile="), P) && !P.IsEmpty() ? TEXT("XeniaProfile_") + P : TEXT("XeniaProfile");
	}
	return S;
}
#define XeniaSlotName (*SlotName())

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
