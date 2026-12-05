#include "XeniaSave.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Parse.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"

// -XeniaProfile=Name uses a separate save slot (XeniaProfile_Name) so automated test runs
// never touch the real profile.
static const FString& SlotName()
{
	static FString S;
	if (S.IsEmpty())
	{
		FString P;
		S = FParse::Value(FCommandLine::Get(), TEXT("XeniaProfile="), P) && !P.IsEmpty() ? TEXT("XeniaProfile_") + P : TEXT("XeniaProfile");
		// the always-on server keeps the world (base, plots, every player's ledger) in its own slot
		if (Xenia::IsServerProcess() && P.IsEmpty()) S = TEXT("XeniaWorld");
		// tests that claim a plot or dig where plots may be get their own slot, wiped at start, so they never inherit a claim
		// (and its no-dig zone) from an earlier run
		const TCHAR* Own = FParse::Param(FCommandLine::Get(), TEXT("XeniaWorkshopTest")) ? TEXT("_Workshop") : (FParse::Param(FCommandLine::Get(), TEXT("XeniaToolsTest")) ? TEXT("_Tools") : nullptr);
		if (S.StartsWith(TEXT("XeniaProfile_Test")) && Own)
		{
			S += Own;
			const FString File = FPaths::ProjectSavedDir() / TEXT("SaveGames") / S;
			for (const TCHAR* Ext : { TEXT(".sav"), TEXT(".sav.bak"), TEXT(".sav.tmp") }) IFileManager::Get().Delete(*(File + Ext), false, true, true);
		}
	}
	return S;
}
#define XeniaSlotName (*SlotName())

// Crash-safe saving: the profile is serialized to memory, written to <slot>.sav.tmp, the previous good file is kept as
// <slot>.sav.bak, and only then is the tmp file moved over the real one. A crash or power cut in the middle of a write can
// therefore never leave the only copy half-written; Get() falls back to the .bak if the main file does not load.
static FString SlotFile() { return FPaths::ProjectSavedDir() / TEXT("SaveGames") / (SlotName() + TEXT(".sav")); }

static UXeniaSave* LoadFromFile(const FString& Path)
{
	TArray<uint8> Bytes;
	if (!IFileManager::Get().FileExists(*Path) || !FFileHelper::LoadFileToArray(Bytes, *Path) || Bytes.Num() == 0) return nullptr;
	return Cast<UXeniaSave>(UGameplayStatics::LoadGameFromMemory(Bytes));
}

static UXeniaSave* GServerCopy = nullptr;
void UXeniaSave::SetServerSession(bool bOn)
{
	if (bOn == (GServerCopy != nullptr)) return;
	if (!bOn) { GServerCopy->RemoveFromRoot(); GServerCopy = nullptr; return; }
	UXeniaSave* Real = Get();
	GServerCopy = Cast<UXeniaSave>(UGameplayStatics::CreateSaveGameObject(UXeniaSave::StaticClass()));
	GServerCopy->AddToRoot();
	GServerCopy->Loadout = Real->Loadout;            // looks and stock weapon choice come along
	GServerCopy->Loadout.bLootGun = false;           // loot guns and gear come from the server's record
	GServerCopy->Loadout.UpPlating = GServerCopy->Loadout.UpBeam = GServerCopy->Loadout.UpTuning = 0;
}
bool UXeniaSave::InServerSession() { return GServerCopy != nullptr; }

UXeniaSave* UXeniaSave::Get()
{
	if (GServerCopy) return GServerCopy;
	static UXeniaSave* Cached = nullptr;
	if (!Cached)
	{
		Cached = Cast<UXeniaSave>(UGameplayStatics::LoadGameFromSlot(XeniaSlotName, 0));
		if (!Cached)
		{
			// main file missing or unreadable: try the backup from the previous successful save
			if (UXeniaSave* B = LoadFromFile(SlotFile() + TEXT(".bak")))
			{
				UE_LOG(LogTemp, Warning, TEXT("XeniaSave: main profile unreadable, recovered from backup (%s)"), *SlotName());
				Cached = B;
			}
		}
		if (!Cached) Cached = Cast<UXeniaSave>(UGameplayStatics::CreateSaveGameObject(UXeniaSave::StaticClass()));
		Cached->AddToRoot();
		// integrity: a sealed profile whose numbers no longer match its seal was edited outside the game
		if (!Cached->Seal.IsEmpty() && (Cached->Seal == TEXT("TAMPERED") || Cached->Seal != Xenia::SealOf(Cached->MakeClaim())))
		{
			Cached->bTampered = true; Cached->Seal = TEXT("TAMPERED");
			UE_LOG(LogTemp, Warning, TEXT("XeniaSave: profile failed its integrity check (%s); co-op hosts will not trust its stockpile or loot"), *SlotName());
		}
		// a new generated world: voxel edits, damaged objects, sleeping bags and the base plot were made on old terrain
		if (Cached->WorldVersion < UXeniaSave::CurrentWorldVersion)
		{
			const bool bHad = Cached->VoxelWorld.Seed != 0 || Cached->VoxelWorld.Edits.Num() > 0 || Cached->VoxelWorld.Areas.Num() > 0
				|| Cached->WorldObjects.Num() > 0 || Cached->Bedrolls.Num() > 0 || Cached->Base.bClaimed || Cached->Base.Pieces.Num() > 0;
			Cached->VoxelWorld = FXeniaVoxelSave();
			Cached->WorldObjects.Reset();
			Cached->Bedrolls.Reset();
			Cached->Base = FXeniaBaseSave();
			if (Cached->BagLeft > 0.f) Cached->bBagFromOldWorld = true;   // its spot means nothing in the new world
			Cached->WorldVersion = UXeniaSave::CurrentWorldVersion;
			Cached->bWorldReset = bHad;
			if (bHad) UE_LOG(LogTemp, Warning, TEXT("XeniaSave: world-tied data from an older world dropped (%s); accounts and items kept"), *SlotName());
		}
	}
	return Cached;
}

static bool GDirty = false; static float GDirtyT = 0.f;
void UXeniaSave::Store()
{
	GDirty = false;
	if (GServerCopy) return;   // server play: nothing to write here
	if (!Get()->bTampered) Get()->Seal = Xenia::SealOf(Get()->MakeClaim());
	TArray<uint8> Bytes;
	if (!UGameplayStatics::SaveGameToMemory(Get(), Bytes) || Bytes.Num() == 0) return;
	IFileManager& FM = IFileManager::Get();
	const FString Path = SlotFile(), Tmp = Path + TEXT(".tmp"), Bak = Path + TEXT(".bak");
	if (!FFileHelper::SaveArrayToFile(Bytes, *Tmp) || FM.FileSize(*Tmp) != Bytes.Num())
	{
		// disk full or locked: fall back to the engine's own writer so progress is not silently lost
		FM.Delete(*Tmp, false, true, true);
		UGameplayStatics::SaveGameToSlot(Get(), XeniaSlotName, 0);
		return;
	}
	if (FM.FileExists(*Path)) FM.Copy(*Bak, *Path, true, true);   // keep the last good copy
	if (!FM.Move(*Path, *Tmp, true, true, true))                   // replace the profile
	{
		FM.Delete(*Tmp, false, true, true);
		UGameplayStatics::SaveGameToSlot(Get(), XeniaSlotName, 0);
	}
}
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

FXeniaProfileClaim UXeniaSave::MakeClaim() const
{
	FXeniaProfileClaim C;
	C.Stock = Stockpile; C.Carried = Carried; C.BagOre = BagOre;
	C.Stock.SetNumZeroed(Xenia::NumOreTiers); C.Carried.SetNumZeroed(Xenia::NumOreTiers); C.BagOre.SetNumZeroed(Xenia::NumOreTiers);
	C.Armory = Armory; C.CarriedGuns = CarriedGuns; C.BagGuns = BagGuns;
	return C;
}

FString UXeniaSave::CurrentSeal() const
{
	if (bTampered) return TEXT("TAMPERED");
	if (FParse::Param(FCommandLine::Get(), TEXT("XeniaTamperSeal"))) return TEXT("deadbeef");   // test hook: act like an edited save
	if (Seal.IsEmpty()) return TEXT("LEGACY");   // saved by v0.3; sealed from the next save on
	return Xenia::SealOf(MakeClaim());
}
