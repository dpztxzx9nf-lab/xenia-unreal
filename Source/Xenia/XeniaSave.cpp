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

static bool GDirty = false; static float GDirtyT = 0.f;
void UXeniaSave::Store() { UGameplayStatics::SaveGameToSlot(Get(), XeniaSlotName, 0); GDirty = false; }
void UXeniaSave::MarkDirty() { if (!GDirty) { GDirty = true; GDirtyT = 2.f; } }
void UXeniaSave::FlushIfDirty(float Dt) { if (GDirty && (GDirtyT -= Dt) <= 0.f) Store(); }
int32 UXeniaSave::StockpileValue() const
{
	int32 V = 0;
	for (int32 i = 0; i < Stockpile.Num() && i < Xenia::NumOreTiers; ++i) V += Stockpile[i] * Xenia::OreValue(i);
	return V;
}

bool UXeniaSave::IsTestProfile() { return SlotName().StartsWith(TEXT("XeniaProfile_Test")); }

FString& UXeniaSave::PendingNotice() { static FString S; return S; }
