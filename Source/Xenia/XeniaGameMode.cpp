#include "XeniaGameMode.h"
#include "XeniaWildlife.h"
#include "XeniaBuggy.h"
#include "XeniaWorld.h"
#include "Engine/StaticMeshActor.h"
#include "XeniaExtract.h"
#include "XeniaPOI.h"
#include "XeniaUpdate.h"
#include "XeniaGunTest.h"
#include "XeniaCharacter.h"
#include "XeniaRattler.h"
#include "XeniaOreNode.h"
#include "XeniaHUD.h"
#include "XeniaGameState.h"
#include "XeniaSave.h"
#include "XeniaCamp.h"
#include "XeniaSites.h"
#include "XeniaWorkshop.h"
#include "XeniaLoot.h"
#include "XeniaCave.h"
#include "XeniaBase.h"
#include "XeniaBag.h"
#include "XeniaAccount.h"
#include "XeniaItems.h"
#include "XeniaVoxels.h"
#include "XeniaPlanet.h"
#include "XeniaWeather.h"
#include "XeniaRattlerAI.h"
#include "Misc/FileHelper.h"
#include "HAL/FileManager.h"
#include "Engine/OverlapResult.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/PlayerState.h"
#include "Camera/CameraComponent.h"
#include "XeniaPlayerController.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationSystem.h"
#include "NavigationPath.h"
#include "NavigationData.h"
#include "RenderingThread.h"
#include "TimerManager.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/PlatformTime.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Engine/NetDriver.h"

DEFINE_LOG_CATEGORY_STATIC(LogXenia, Log, All);

AXeniaGameMode::AXeniaGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork; // runs after the pawn moved this frame
	DefaultPawnClass = AXeniaCharacter::StaticClass();
	PlayerControllerClass = AXeniaPlayerController::StaticClass();
	HUDClass = AXeniaHUD::StaticClass();
	GameStateClass = AXeniaGameState::StaticClass();
	bUseSeamlessTravel = false;
}

AXeniaGameState* AXeniaGameMode::XGS() const { return GetGameState<AXeniaGameState>(); }

void AXeniaGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	const FString M = UGameplayStatics::ParseOption(Options, TEXT("mode"));
	const bool bTest = FParse::Param(FCommandLine::Get(), TEXT("XeniaDemo")) || FParse::Param(FCommandLine::Get(), TEXT("XeniaCampTest")) || FParse::Param(FCommandLine::Get(), TEXT("XeniaCaveTest")) || FParse::Param(FCommandLine::Get(), TEXT("XeniaLagTest")) || FParse::Param(FCommandLine::Get(), TEXT("XeniaBaseTest")) || FParse::Param(FCommandLine::Get(), TEXT("XeniaGunTest")) || FParse::Param(FCommandLine::Get(), TEXT("XeniaGunVerify")) || FParse::Param(FCommandLine::Get(), TEXT("XeniaPvPTest")) || FParse::Param(FCommandLine::Get(), TEXT("XeniaItemsTest")) || FParse::Param(FCommandLine::Get(), TEXT("XeniaDigTest")) || FParse::Param(FCommandLine::Get(), TEXT("XeniaPlanetTest")) || FParse::Param(FCommandLine::Get(), TEXT("XeniaRaidTest")) || FParse::Param(FCommandLine::Get(), TEXT("XeniaRespawnTest")) || FParse::Param(FCommandLine::Get(), TEXT("XeniaArtTest")) || FParse::Param(FCommandLine::Get(), TEXT("XeniaWorldTest")) || FParse::Param(FCommandLine::Get(), TEXT("XeniaMatterTest")) || FParse::Param(FCommandLine::Get(), TEXT("XeniaMatterShots")) || FParse::Param(FCommandLine::Get(), TEXT("XeniaPerfTour"));
	bQuietTest = (FParse::Param(FCommandLine::Get(), TEXT("XeniaGunTest")) || FParse::Param(FCommandLine::Get(), TEXT("XeniaGunVerify")) || FParse::Param(FCommandLine::Get(), TEXT("XeniaPvPTest")) || FParse::Param(FCommandLine::Get(), TEXT("XeniaItemsTest")) || FParse::Param(FCommandLine::Get(), TEXT("XeniaDigTest")) || FParse::Param(FCommandLine::Get(), TEXT("XeniaPlanetTest")) || FParse::Param(FCommandLine::Get(), TEXT("XeniaRaidTest")) || FParse::Param(FCommandLine::Get(), TEXT("XeniaRespawnTest")) || FParse::Param(FCommandLine::Get(), TEXT("XeniaArtTest"))) && !Xenia::IsServerProcess();
	// v0.22: no solo/offline play. A local world only exists for the automated tests and dev tools (-XeniaMode=solo).
	if (M == TEXT("solo") && bTest) Mode = EXeniaMode::Solo;
	else if (M == TEXT("coop")) Mode = EXeniaMode::Coop;
	else Mode = bTest ? EXeniaMode::Solo : EXeniaMode::Menu;
	bServerWorld = Xenia::IsServerProcess();
	if (bServerWorld) Mode = EXeniaMode::Coop;   // the always-on world is one shared co-op map
	FString CmdMode;
	if (FParse::Value(FCommandLine::Get(), TEXT("XeniaMode="), CmdMode))
	{
		if (CmdMode == TEXT("coop")) Mode = EXeniaMode::Coop; else if (CmdMode == TEXT("solo")) Mode = EXeniaMode::Solo;
	}
	XENIA_TLOG(LogXenia, Log, TEXT("XeniaMode %s options=%s"), *Xenia::ModeName(Mode), *Options);
}

// the headless server's own (invisible) local controller is not a player
bool AXeniaGameMode::IsHeadlessHost(const AController* C) const
{
	const APlayerController* PC = Cast<APlayerController>(C);
	return bServerWorld && PC && PC->IsLocalController();
}

bool AXeniaGameMode::PlayerCanRestart_Implementation(APlayerController* Player)
{
	if (IsHeadlessHost(Player)) return false;   // no body for the server itself
	return Super::PlayerCanRestart_Implementation(Player);
}

int32 AXeniaGameMode::HumanCount() const
{
	int32 N = 0;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It) if (It->IsValid() && !IsHeadlessHost(It->Get())) ++N;
	return FMath::Max(1, N);
}

void AXeniaGameMode::WriteAllLedgers()
{
	if (!bServerWorld) return;
	for (TActorIterator<AXeniaCharacter> It(GetWorld()); It; ++It) It->WriteLedger();
}

void AXeniaGameMode::PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
	Super::PreLogin(Options, Address, UniqueId, ErrorMessage);
	if (!ErrorMessage.IsEmpty() || !bServerWorld) return;
	FString Id, Name, Why;
	if (!XeniaTicket::Check(UGameplayStatics::ParseOption(Options, TEXT("XT")), Id, Name, Why)) { ErrorMessage = Why; UE_LOG(LogXenia, Log, TEXT("XeniaServer refused a join: %s"), *Why); return; }
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		if (const AXeniaPlayerController* PC = Cast<AXeniaPlayerController>(It->Get()); PC && PC->AccountId == Id) { ErrorMessage = TEXT("You're already in the Xenia server on another PC."); return; }
	if (const FString* Ban = UXeniaSave::Get()->Bans.Find(Id)) { ErrorMessage = FString::Printf(TEXT("This account is banned from the Xenia server%s"), Ban->IsEmpty() ? TEXT(".") : *FString::Printf(TEXT(": %s"), **Ban)); UE_LOG(LogXenia, Log, TEXT("XeniaServer refused banned account %s"), *Name); return; }
}

FString AXeniaGameMode::InitNewPlayer(APlayerController* NewPlayerController, const FUniqueNetIdRepl& UniqueId, const FString& Options, const FString& Portal)
{
	const FString R = Super::InitNewPlayer(NewPlayerController, UniqueId, Options, Portal);
	if (bServerWorld && R.IsEmpty())
		if (AXeniaPlayerController* PC = Cast<AXeniaPlayerController>(NewPlayerController); PC && !PC->IsLocalController())
		{
			FString Id, Name, Why;
			if (XeniaTicket::Check(UGameplayStatics::ParseOption(Options, TEXT("XT")), Id, Name, Why)) { PC->AccountId = Id; PC->AccountName = Name; UE_LOG(LogXenia, Log, TEXT("XeniaServer %s signed in"), *Name); }
			else return Why;
		}
	return R;
}

void AXeniaGameMode::TickRestart(float Dt)
{
	if (RestartLeft < 0.f)
	{
		if ((RestartCheckT -= Dt) > 0.f) return;
		RestartCheckT = 1.f;
		FString Dir; if (!FParse::Value(FCommandLine::Get(), TEXT("XeniaControlDir="), Dir)) Dir = FPaths::ProjectSavedDir();
		const FString F = Dir / TEXT("restart-request");
		if (!IFileManager::Get().FileExists(*F)) return;
		FString Txt; FFileHelper::LoadFileToString(Txt, *F); IFileManager::Get().Delete(*F, false, true, true);
		const int32 Sec = FCString::Atoi(*Txt.TrimStartAndEnd());
		RestartLeft = (float)FMath::Clamp(Sec > 0 ? Sec : 60, 5, 600);
		RestartWarned = 1 << 30;
		UE_LOG(LogXenia, Log, TEXT("XeniaServer restart requested in %.0f s"), RestartLeft);
	}
	// warnings: when it starts (60 s by default), then at 30 s and 10 s
	auto Warn = [this](int32 Sec)
	{
		if (AXeniaGameState* GS = XGS()) { GS->ShowBanner(FString::Printf(TEXT("SERVER RESTARTING IN %d s - your progress is saved"), Sec), 5.f); GS->AddFeed(FString::Printf(TEXT("Server restart in %d s"), Sec)); }
		UE_LOG(LogXenia, Log, TEXT("XeniaServer restart warning %d s"), Sec);
	};
	if (RestartWarned == (1 << 30)) { RestartWarned = FMath::CeilToInt(RestartLeft); Warn(RestartWarned); }
	RestartLeft -= Dt;
	if (AXeniaGameState* GS = XGS()) GS->RestartSecs = FMath::Max(0, FMath::CeilToInt(RestartLeft));   // v0.8.1: clients check for the new version and get ready
	for (const int32 M : { 30, 10 })
		if (RestartLeft <= M && RestartWarned > M) { RestartWarned = M; Warn(M); break; }
	if (RestartLeft <= 0.f)
	{
		SealAllCapsules(); WriteAllLedgers(); if (AXeniaBase* B = AXeniaBase::Get(GetWorld())) B->SaveNow(); if (AXeniaVoxelField* V = AXeniaVoxelField::Get(GetWorld())) { V->WriteSave(UXeniaSave::Get()->VoxelWorld); } UXeniaSave::Store();
		UE_LOG(LogXenia, Log, TEXT("XeniaServer restarting now (world saved)"));
		RestartLeft = 1e9f;   // once
		FPlatformMisc::RequestExit(false, TEXT("XeniaServer restart"));
	}
}

int32 AXeniaGameMode::RealHumans() const
{
	int32 N = 0;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It) if (It->IsValid() && !IsHeadlessHost(It->Get())) ++N;
	return N;
}

// once a minute: "XeniaHealth players=N tick_ms=avg tick_max_ms=spike frame_ms=avg frame_max_ms=spike mem_mb=RSS ..."
// tick = the game thread's own work per frame (the frame minus the time it slept under t.MaxFPS); frame = wall time per frame.
// /opt/xenia/ops/xenia-status.sh picks these fields up for the box-side health log.
void AXeniaGameMode::TickHealth(float Dt)
{
	const double FrameMs = Dt * 1000.0;
	const double WorkMs = FMath::Max(0.0, FrameMs - FApp::GetIdleTime() * 1000.0);
	HealthWorkSum += WorkMs; HealthWorkMax = FMath::Max(HealthWorkMax, WorkMs);
	HealthFrameSum += FrameMs; HealthFrameMax = FMath::Max(HealthFrameMax, FrameMs);
	++HealthFrames;
	if ((HealthT -= Dt) > 0.f) return;
	HealthT = 60.f;
	const FPlatformMemoryStats M = FPlatformMemory::GetStats();
	int32 Rattlers = 0, Raiders = 0;
	for (TActorIterator<AXeniaRattler> It(GetWorld()); It; ++It) { ++Rattlers; if (It->bRaid) ++Raiders; }
	int32 Conns = 0; if (const UNetDriver* ND = GetWorld()->GetNetDriver()) Conns = ND->ClientConnections.Num();
	const int32 N = FMath::Max(1, HealthFrames);
	UE_LOG(LogXenia, Log, TEXT("XeniaHealth players=%d tick_ms=%.1f tick_max_ms=%.1f frame_ms=%.1f frame_max_ms=%.1f mem_mb=%llu fps=%.1f fps_cap=%d rattlers=%d raiders=%d actors=%d conns=%d version=%s"),
		RealHumans(), HealthWorkSum / N, HealthWorkMax, HealthFrameSum / N, HealthFrameMax, (unsigned long long)(M.UsedPhysical / (1024 * 1024)),
		HealthFrames / FMath::Max(1.0, HealthFrameSum / 1000.0), IdleFpsCap > 0 ? IdleFpsCap : 30, Rattlers, Raiders, GetWorld()->GetActorCount(), Conns, Xenia::Version);
	HealthWorkSum = HealthWorkMax = HealthFrameSum = HealthFrameMax = 0.0; HealthFrames = 0;
}

// Nobody on for 60 s: tick at 10/s instead of 30/s and clear out roaming Rattlers (camps, raids and base production keep
// running). The first player back brings the normal rate back at once (PostLogin calls this with Dt = 0).
void AXeniaGameMode::TickIdle(float Dt)
{
	const bool bEmpty = RealHumans() == 0;
	EmptyT = bEmpty ? EmptyT + Dt : 0.f;
	const int32 Want = (bEmpty && EmptyT > 60.f) ? 10 : 30;
	if (Want == IdleFpsCap) return;
	if (IConsoleVariable* CV = IConsoleManager::Get().FindConsoleVariable(TEXT("t.MaxFPS"))) CV->Set((float)Want, ECVF_SetByConsole);
	UE_LOG(LogXenia, Log, TEXT("XeniaIdle %s fps_cap=%d"), Want < 30 ? TEXT("world empty: resting") : TEXT("full rate"), Want);
	if (Want < 30)
		for (TActorIterator<AXeniaRattler> It(GetWorld()); It; ++It) if (It->CampIndex < 0 && !It->IsPosted() && !It->bRaid) It->Destroy();
	IdleFpsCap = Want;
}

void AXeniaGameMode::EndPlay(const EEndPlayReason::Type Reason)
{
	if (bServerWorld) { SealAllCapsules(); WriteAllLedgers(); if (AXeniaBase* B = AXeniaBase::Get(GetWorld())) B->SaveNow(); if (AXeniaVoxelField* V = AXeniaVoxelField::Get(GetWorld())) V->WriteSave(UXeniaSave::Get()->VoxelWorld); UXeniaSave::Store(); UE_LOG(LogXenia, Log, TEXT("XeniaServer saved the world on shutdown")); }
	Super::EndPlay(Reason);
}

float AXeniaGameMode::RattlerScale() const { return 1.f + 0.35f * (HumanCount() - 1); }

APawn* AXeniaGameMode::SpawnDefaultPawnFor_Implementation(AController* NewPlayer, AActor* StartSpot)
{
	if (Mode == EXeniaMode::Menu) return nullptr;   // the menu uses a showcase camera instead
	if (IsHeadlessHost(NewPlayer)) return nullptr;
	AXeniaVoxelField::FPlayerGround PlayerGround;   // a player is being placed: the lean server builds ground for them
	FVector Loc; float Yaw = 0.f;
	if (!IsAutomatedTest() && FindSafeSpawn(Loc, Yaw)) { /* v0.24 random safe land */ }
	else
	{
		FVector G; GroundAt(FVector2D(0, SpawnIndex * 320.f), G);
		Loc = G + FVector(0, 0, 110);
	}
	++SpawnIndex;
	FActorSpawnParameters SP; SP.Instigator = GetInstigator(); SP.ObjectFlags |= RF_Transient;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	return GetWorld()->SpawnActor<APawn>(DefaultPawnClass, Loc, FRotator(0, Yaw, 0), SP);
}

void AXeniaGameMode::PostLogin(APlayerController* NewPlayer)
{
	Super::PostLogin(NewPlayer);
	if (AXeniaGameState* GS = XGS())
	{
		GS->Humans = HumanCount();
		if (bServerWorld && !IsHeadlessHost(NewPlayer))
		{
			const AXeniaPlayerController* XPC = Cast<AXeniaPlayerController>(NewPlayer);
			if (AXeniaCharacter* Ch = Cast<AXeniaCharacter>(NewPlayer->GetPawn()); Ch && XPC && !XPC->AccountId.IsEmpty() && !Ch->bServerLedger) Ch->LoadLedger(XPC->AccountId, XPC->AccountName);
			GS->AddFeed(FString::Printf(TEXT("%s landed"), XPC && !XPC->AccountName.IsEmpty() ? *XPC->AccountName : TEXT("A player")));
			if (AXeniaCharacter* Ch = Cast<AXeniaCharacter>(NewPlayer->GetPawn()); Ch && XPC) SendRaidNews(Ch, XPC->AccountId);
		}
		else if (GS->Humans > 1) GS->AddFeed(TEXT("A second player joined"));
	}
	if (bServerWorld) { EmptyT = 0.f; TickIdle(0.f); }
	UE_LOG(LogXenia, Log, TEXT("XeniaNet login humans=%d"), HumanCount());
}

void AXeniaGameMode::Logout(AController* Exiting)
{
	AXeniaCharacter* Leaver = Exiting ? Cast<AXeniaCharacter>(Exiting->GetPawn()) : nullptr;
	if (Leaver && bServerWorld)
	{
		if (const AXeniaPlayerController* LPC = Cast<AXeniaPlayerController>(Exiting); LPC && !LPC->AccountId.IsEmpty()) UXeniaSave::Get()->LastSeen.Add(LPC->AccountId, FDateTime::UtcNow().ToUnixTimestamp());
		Leaver->WriteLedger(); UXeniaSave::Store();
	}
	const FString Who = Leaver ? Leaver->DisplayName() : FString(TEXT("The other player"));
	Super::Logout(Exiting);
	if (AXeniaGameState* GS = XGS())
	{
		GS->Humans = FMath::Max(1, HumanCount() - (Cast<APlayerController>(Exiting) ? 1 : 0));
		if (const APlayerController* XPC = Cast<APlayerController>(Exiting); XPC && !XPC->IsLocalController()) GS->AddFeed(FString::Printf(TEXT("%s left"), *Who));
	}
}

void AXeniaGameMode::OnCharacterKilled(AXeniaCharacter* Victim, AActor* Causer)
{
	AXeniaGameState* GS = XGS();
	AXeniaCharacter* Killer = Cast<AXeniaCharacter>(Causer);
	if (!GS || !Victim) return;
	if (Killer && Killer != Victim)
	{
		Killer->AddKill();
		GS->AddFeed(FString::Printf(TEXT("%s  >  %s"), *Killer->DisplayName(), *Victim->DisplayName()));
	}
	else
	{
		GS->AddFeed(FString::Printf(TEXT("%s was downed"), *Victim->DisplayName()));
	}
}

// v0.12 raid alerts: the raids since this account was last online (first visit: the last day's), then mark them seen
void AXeniaGameMode::SendRaidNews(AXeniaCharacter* Ch, const FString& Acct)
{
	UXeniaSave* S = UXeniaSave::Get();
	if (!Ch || !S || Acct.IsEmpty()) return;
	const int64 Now = FDateTime::UtcNow().ToUnixTimestamp();
	const int64* Seen = S->LastSeen.Find(Acct);
	const int64 Since = Seen ? *Seen : Now - 86400;
	TArray<int64> U; TArray<uint8> H; TArray<int32> Br, St;
	for (const FXeniaRaidNews& R : S->RaidNews) if (R.Utc > Since) { U.Add(R.Utc); H.Add(R.Held); Br.Add(R.Broken); St.Add(R.Stolen); }
	S->LastSeen.Add(Acct, Now);
	UE_LOG(LogXenia, Log, TEXT("XeniaRaidAlert acct=%s raids=%d"), *Acct, U.Num());
	if (U.Num()) Ch->ClientRaidAlert(U, H, Br, St);
}

void AXeniaGameMode::RespawnSpot(AXeniaCharacter* Who, FVector& OutLoc, float& OutYaw)
{
	AXeniaVoxelField::FPlayerGround PlayerGround;   // a player is being placed: the lean server builds ground for them
	// co-op: next to a living teammate if there is one, else the landing site.
	// Open PvP (the always-on world): never next to another player - it may be the one who just got you.
	const AXeniaGameState* PvPGS = XGS();
	const bool bPvP = PvPGS && PvPGS->bPvP;
	if (!bPvP) for (TActorIterator<AXeniaCharacter> It(GetWorld()); It; ++It)
		if (*It != Who && !It->bDead && !It->bIsBot)
		{
			FVector G; GroundAt(FVector2D(It->GetActorLocation()) + FVector2D(250, 250), G);
			OutLoc = G + FVector(0, 0, 110); OutYaw = It->GetActorRotation().Yaw; return;
		}
	// otherwise: back at your base if you have one (your bag is out where you fell)
	if (const AXeniaBase* B = AXeniaBase::Get(GetWorld()))
		if (B->bClaimed)
		{
			FVector G; GroundAt(FVector2D(B->CellWorld(-1, -1)), G);
			OutLoc = G + FVector(0, 0, 130); OutYaw = 45.f; return;
		}
	if (!IsAutomatedTest() && FindSafeSpawn(OutLoc, OutYaw)) return;
	FVector G; GroundAt(FVector2D(0, 0), G);
	OutLoc = G + FVector(0, 0, 110); OutYaw = 0.f;
}

bool AXeniaGameMode::GroundAt(const FVector2D& XY, FVector& Out) const
{
	// the ground there may not be streamed in yet (a first spawn, a respawn far from everyone): load it first, so the
	// trace finds real collision instead of nothing (which used to put people at Z=0, deep inside the new terrain)
	AXeniaVoxelField* VF = AXeniaVoxelField::Get(GetWorld());
	const bool bField = VF && VF->IsReady() && VF->ContainsXY(XY.X, XY.Y);
	if (bField) VF->EnsureLoadedAround(FVector(XY.X, XY.Y, 0.f), 2500.f);
	FHitResult H;
	FCollisionQueryParams Q(TEXT("XeniaGround"), false);
	// ground only (by object type): the menu's spectator pawn and other movers block the WorldStatic channel too
	if (GetWorld()->LineTraceSingleByObjectType(H, FVector(XY.X, XY.Y, 20000), FVector(XY.X, XY.Y, -20000), FCollisionObjectQueryParams(ECC_WorldStatic), Q))
	{
		Out = H.ImpactPoint;
		return true;
	}
	// no collision yet: the top of the real matter, else the land height (never somewhere under it)
	if (bField)
	{
		const float Cell = (float)AXeniaVoxelField::CellCm, Surf = VF->SurfaceZ(XY.X, XY.Y);
		for (float Z = Surf + 4.f * Cell; Z > Surf - 10.f * Cell; Z -= Cell)
			if (XeniaMatter::IsSolid(VF->AtWorld(FVector(XY.X, XY.Y, Z)))) { Out = FVector(XY.X, XY.Y, FMath::FloorToFloat(Z / Cell) * Cell + Cell); return true; }
	}
	// nothing built yet (the very first spawn can come before the planet): the generator's own land height, on the curve
	const float R = AXeniaPlanet::RadiusCm + XeniaWorld::LandHeight(XY.X, XY.Y);
	Out = FVector(XY.X, XY.Y, -AXeniaPlanet::RadiusCm + FMath::Sqrt(FMath::Max(0.f, R * R - (XY.X * XY.X + XY.Y * XY.Y))));
	return false;
}

bool AXeniaGameMode::IsAutomatedTest() const
{
	const TCHAR* C = FCommandLine::Get();
	static const TCHAR* Flags[] = {
		TEXT("XeniaGunTest"), TEXT("XeniaPvPTest"), TEXT("XeniaItemsTest"), TEXT("XeniaDigTest"),
		TEXT("XeniaPlanetTest"), TEXT("XeniaVehicleTest"), TEXT("XeniaWildlifeTest"), TEXT("XeniaSkiffTest"),
		TEXT("XeniaSeaLifeTest"), TEXT("XeniaPlacesTest"), TEXT("XeniaGuardsTest"), TEXT("XeniaWorkshopTest"),
		TEXT("XeniaWorldTest"), TEXT("XeniaMatterTest"), TEXT("XeniaMatterShots"), TEXT("XeniaArtTest"),
		TEXT("XeniaRespawnTest"), TEXT("XeniaRaidTest"), TEXT("XeniaLifeTest"), TEXT("XeniaWaterTest"), TEXT("XeniaCampTest"),
		TEXT("XeniaCaveTest"), TEXT("XeniaBaseTest"), TEXT("XeniaLagTest"), TEXT("XeniaDemo"), TEXT("XeniaPerfTour"), TEXT("XeniaToolsTest")
	};
	for (const TCHAR* F : Flags) if (FParse::Param(C, F)) return true;
	return bQuietTest || bCampTest || bCaveTest || bBaseTest;
}

bool AXeniaGameMode::FindSafeSpawn(FVector& OutLoc, float& OutYaw) const
{
	UWorld* W = GetWorld();
	const AXeniaPlanet* Pl = AXeniaPlanet::Get(W);
	if (!W) return false;
	auto Hostile = [&](const FVector& At) -> bool
	{
		for (TActorIterator<AXeniaCamp> It(W); It; ++It)
			if (!It->bCleared && FVector::Dist2D(It->GetActorLocation(), At) < 7000.f) return true;
		for (TActorIterator<AXeniaRattler> It(W); It; ++It)
			if (It->Health > 0.f && FVector::Dist2D(It->GetActorLocation(), At) < 4000.f) return true;
		return false;
	};
	// the real ground is the matter field (generated rock, 3D caves and every dig), not the elevation formula:
	// the top solid cell of the column, with open air above it and solid rock under it (no cave mouth, no thin crust)
	AXeniaVoxelField* VF = AXeniaVoxelField::Get(W);
	const float Cell = (float)AXeniaVoxelField::CellCm;
	auto RealTop = [&](float X, float Y, float& OutZ) -> bool
	{
		if (!VF || !VF->IsReady() || !VF->ContainsXY(X, Y)) return false;
		const float Surf = VF->SurfaceZ(X, Y);
		for (float Z = Surf + 4.f * Cell; Z > Surf - 10.f * Cell; Z -= Cell)
			if (XeniaMatter::IsSolid(VF->AtWorld(FVector(X, Y, Z)))) { OutZ = FMath::FloorToFloat(Z / Cell) * Cell + Cell; return true; }
		return false;   // no ground within a few metres of the surface: an open shaft or a cave mouth
	};
	auto SolidBelow = [&](float X, float Y, float Top) -> bool
	{
		for (float D = 0.5f * Cell; D < 600.f; D += Cell)
			if (!XeniaMatter::IsSolid(VF->AtWorld(FVector(X, Y, Top - D)))) return false;   // a cave right under the feet
		for (float U = 0.5f * Cell; U < 260.f; U += Cell)
			if (XeniaMatter::IsSolid(VF->AtWorld(FVector(X, Y, Top + U)))) return false;    // an overhang or cave roof
		return true;
	};
	// stream the ground in so the player lands on real collision, then check it the same way the old spawn did
	auto Finish = [&](FVector G) -> bool
	{
		VF->EnsureLoadedAround(G, 2500.f);
		FHitResult H; FCollisionQueryParams Q(TEXT("XeniaSpawnGround"), false);
		if (W->LineTraceSingleByChannel(H, G + FVector(0, 0, 3000), G - FVector(0, 0, 3000), ECC_WorldStatic, Q))
		{
			if (FMath::Abs(H.ImpactPoint.Z - G.Z) > 150.f) return false;   // the collision disagrees with the matter: something is in the way
			G = H.ImpactPoint;
		}
		if (Pl && Pl->WaterDepthAt(G) > 25.f) return false;
		if (XeniaCaves::Underground(W, G + FVector(0, 0, 80))) return false;
		OutLoc = G + FVector(0, 0, 110);
		return true;
	};
	// a fresh start needs water: prefer land with wading water a short walk away; dry land only if none turns up
	TArray<FVector> Dry;
	FRandomStream R(FMath::Rand());
	OutYaw = R.FRandRange(0.f, 360.f);
	// Step 3: you start out in the living world - first try a short walk from a grazing herd (they live on open, level, dry
	// ground by world rules), then anywhere on the planet
	TArray<FVector2D> Herds;
	if (const AXeniaWildlife* Wild = AXeniaWildlife::Get(W))
		for (const AXeniaWildlife::FHerd& H : Wild->Herds)
		{
			const XeniaWild::FSpecies& Sp = XeniaWild::Species(H.Species);
			if (!Sp.bPredator && !Sp.bSea && !Sp.bSky && !Sp.bCave) Herds.Add(FVector2D(H.Center));
		}
	for (int32 Try = 0; Try < 220; ++Try)
	{
		if (Try == 110 && Herds.Num() > 0) { for (const FVector& G : Dry) if (Finish(G)) return true; Dry.Reset(); }   // by a herd, even without water, beats far away
		const bool bByHerd = Herds.Num() > 0 && Try < 110;
		const float Ang = R.FRand() * 2.f * PI;
		const float Rad = bByHerd ? R.FRandRange(12000.f, 35000.f) : R.FRandRange(2000.f, 240000.f);
		const FVector2D XY = (bByHerd ? Herds[R.RandRange(0, Herds.Num() - 1)] : FVector2D::ZeroVector) + FVector2D(FMath::Cos(Ang), FMath::Sin(Ang)) * Rad;
		if (XY.Size() > XeniaWorld::WorldHalf - 8000.f) continue;
		float Top = 0.f;
		if (!RealTop(XY.X, XY.Y, Top)) continue;
		if (FMath::Abs(Top - VF->SurfaceZ(XY.X, XY.Y)) > 2.f * Cell) continue;   // standing on a cave floor or a dug pit, not the land
		if (!SolidBelow(XY.X, XY.Y, Top)) continue;
		const float Sea = Pl ? Pl->SeaZ(XY.X, XY.Y) : AXeniaPlanet::SeaLevelCm;
		if (Top < Sea + 60.f) continue;
		// gentle ground around the spot, measured on the real field too
		bool bSteep = false;
		for (const FVector2D& O : { FVector2D(400, 0), FVector2D(-400, 0), FVector2D(0, 400), FVector2D(0, -400) })
		{
			float Z2 = 0.f;
			if (!RealTop(XY.X + O.X, XY.Y + O.Y, Z2) || FMath::Abs(Z2 - Top) > 180.f) { bSteep = true; break; }
		}
		if (bSteep) continue;
		const FVector G(XY.X, XY.Y, Top);
		if (Hostile(G)) continue;
		if (!WadingWaterNear(G, SpawnWaterRange))
		{
			if (Dry.Num() < 6) Dry.Add(G);
			continue;
		}
		if (Finish(G)) return true;
	}
	for (const FVector& G : Dry) if (Finish(G)) return true;
	return false;
}

bool AXeniaGameMode::WadingWaterNear(const FVector& At, float Range, FVector* OutWater) const
{
	const AXeniaPlanet* Pl = AXeniaPlanet::Get(GetWorld());
	if (!Pl) return false;
	// walk out along 16 bearings over the ground: knee-to-waist water reached without crossing deep water or a cliff
	const float Stp = 400.f;
	float BestD = 1e9f;
	for (int32 a = 0; a < 16; ++a)
	{
		const FVector2D Dir(FMath::Cos(a * PI / 8.f), FMath::Sin(a * PI / 8.f));
		float PrevZ = Pl->GroundZ(At.X, At.Y);
		for (float D = Stp; D <= Range && D < BestD; D += Stp)
		{
			const FVector2D P = FVector2D(At) + Dir * D;
			const float Gz = Pl->GroundZ(P.X, P.Y);
			if (FMath::Abs(Gz - PrevZ) > 250.f) break;   // a cliff in the way
			PrevZ = Gz;
			const float Depth = Pl->ColumnHasWater(P.X, P.Y) ? Pl->SeaZ(P.X, P.Y) - Gz : 0.f;
			if (Depth > 90.f) break;   // you would have to swim
			if (Depth > 30.f) { BestD = D; if (OutWater) *OutWater = FVector(P.X, P.Y, Gz); break; }
		}
	}
	return BestD < 1e9f;
}

void AXeniaGameMode::SpawnVoxelField()
{
	if (AXeniaVoxelField::Get(GetWorld())) return;
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AXeniaVoxelField* V = GetWorld()->SpawnActor<AXeniaVoxelField>(AXeniaVoxelField::StaticClass(), FTransform::Identity, SP);
	if (!V) return;
	UXeniaSave* S = UXeniaSave::Get();
	if (S && V->CompatibleSave(S->VoxelWorld))
	{
		V->LoadSave(S->VoxelWorld);
		return;
	}
	V->SetupAroundLanding(41771);
	if (S) { V->WriteSave(S->VoxelWorld); UXeniaSave::MarkDirty(); }
}

void AXeniaGameMode::SpawnRattler(bool bFar)
{
	TArray<AXeniaCharacter*> Humans;
	for (TActorIterator<AXeniaCharacter> It(GetWorld()); It; ++It) if (!It->bIsBot && !It->bDead) Humans.Add(*It);
	FVector Center = Humans.Num() ? Humans[FMath::RandRange(0, Humans.Num() - 1)]->GetActorLocation() : FVector::ZeroVector;
	if (bFar && Humans.Num())
	{
		// DESIGN item 1: the player with the most room under their own cap gets the next roamer, so the ones far out
		// draw more of them than the ones near town
		int32 Best = -1, BestRoom = 0;
		for (int32 h = 0; h < Humans.Num(); ++h)
		{
			int32 Near = 0;
			for (TActorIterator<AXeniaRattler> It(GetWorld()); It; ++It)
				if (It->CampIndex < 0 && !It->IsPosted() && FVector::DistSquared2D(It->GetActorLocation(), Humans[h]->GetActorLocation()) < FMath::Square(9000.f)) ++Near;
			const int32 Room = RoamerCap(Humans[h]->GetActorLocation()) - Near;
			if (Room > BestRoom) { BestRoom = Room; Best = h; }
		}
		if (Best < 0) return;
		Center = Humans[Best]->GetActorLocation();
	}
	auto SpawnOne = [&](const FVector& G, ERattlerKind K, float Scale)
	{
		const FTransform T(FRotator(0, FMath::FRand() * 360, 0), G + FVector(0, 0, 80));
		if (AXeniaRattler* R = GetWorld()->SpawnActorDeferred<AXeniaRattler>(AXeniaRattler::StaticClass(), T, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding))
		{
			R->Setup(K, Scale, nullptr, -1);
			R->FinishSpawning(T);
			return !R->IsPendingKillPending();
		}
		return false;
	};
	for (int32 Try = 0; Try < 10; ++Try)
	{
		const FVector2D XY = bFar
			? FVector2D(Center) + FVector2D(FRotator(0, FMath::FRand() * 360, 0).Vector()) * FMath::FRandRange(3500.f, 6000.f)
			: FVector2D(FMath::FRandRange(-9000.f, 9000.f), FMath::FRandRange(-9000.f, 9000.f));
		if (bFar ? XY.Size() > XeniaWorld::WorldHalf * 0.97f : (FMath::Abs(XY.X) > 11000 || FMath::Abs(XY.Y) > 11000)) continue;
		if (!bFar && FVector2D::Distance(XY, FVector2D(Center)) < 3500.f) continue;
		FVector G;
		if (!GroundAt(XY, G)) continue;
		// DESIGN item 1: farther from town they are tougher, more often Spitters, and come in packs
		const float FarK = bFar ? FMath::Min(1.f, AXeniaSite::FarOut(GetWorld(), G) + 0.4f * XeniaWorld::BiomeDanger(G.X, G.Y)) : 0.f;   // and in the dangerous biomes
		const float Scale = RattlerScale() * (1.f + 0.6f * FarK);
		const ERattlerKind K = FMath::FRand() < 0.1f + 0.35f * FarK ? ERattlerKind::Spitter : ERattlerKind::Biter;
		if (!SpawnOne(G, K, Scale)) continue;
		const int32 Pack = (FarK > 0.4f ? 1 : 0) + (FarK > 0.8f ? 1 : 0);
		for (int32 m = 0; m < Pack; ++m)
		{
			FVector GM;
			if (GroundAt(FVector2D(G) + FVector2D(FRotator(0, FMath::FRand() * 360, 0).Vector()) * FMath::FRandRange(300.f, 600.f), GM)) SpawnOne(GM, ERattlerKind::Biter, Scale);
		}
		UE_LOG(LogXenia, Log, TEXT("XeniaRoamer far=%.2f kind=%d scale=%.2f pack=%d"), FarK, (int32)K, Scale, 1 + Pack);
		return;
	}
}

// DESIGN item 1: how many roamers may be around a player at this spot: 3 next to town, up to 9 far out
int32 AXeniaGameMode::RoamerCap(const FVector& At) const
{
	// distance from town, plus the biome's own danger (the Cinder Wastes are deadly even near the edge of town's reach)
	return 3 + FMath::RoundToInt(6.f * AXeniaSite::FarOut(GetWorld(), At) + 3.f * XeniaWorld::BiomeDanger(At.X, At.Y));
}

void AXeniaGameMode::StartPlay()
{
	Super::StartPlay();
	if (AXeniaGameState* GS = XGS())
	{
		GS->Mode = Mode;
		GS->Humans = HumanCount();
		GS->ServerVersion = XeniaUpdate::MyVersion();   // v0.8.1: clients on an older build update themselves
		GS->bPvP = (bServerWorld || FParse::Param(FCommandLine::Get(), TEXT("XeniaPvP")) || FParse::Param(FCommandLine::Get(), TEXT("XeniaPvPTest")) || FParse::Param(FCommandLine::Get(), TEXT("XeniaItemsTest")) || FParse::Param(FCommandLine::Get(), TEXT("XeniaRaidTest")) || FParse::Param(FCommandLine::Get(), TEXT("XeniaRespawnTest")) || FParse::Param(FCommandLine::Get(), TEXT("XeniaArtTest")) || FParse::Param(FCommandLine::Get(), TEXT("XeniaWildlifeTest")));
	}
	SpawnPlanet();
	if ((Mode == EXeniaMode::Solo || Mode == EXeniaMode::Coop || bServerWorld)) SpawnVoxelField();
	if (Mode != EXeniaMode::Menu)
	{
		AXeniaBedroll::SpawnSaved(GetWorld());
		AXeniaSite::SpawnAll(GetWorld());       // Step 2: the town, the wreck and the spire from the world rules
		AXeniaWorkshop::SpawnAll(GetWorld());   // at the spire outpost and in the town
		SpawnLootRun();                         // pads, the Vault and ruins, clear of the places
		if (!FParse::Param(FCommandLine::Get(), TEXT("XeniaNoWildlife"))) AXeniaWildlife::SpawnAll(GetWorld());
		AXeniaBuggy::SpawnWorldVehicles(GetWorld());   // Step 2: buggies, skiffs and darts from the world rules
	}
	XeniaWeather::Spawn(GetWorld());
	if (IsAutomatedTest() && !FParse::Param(FCommandLine::Get(), TEXT("XeniaLifeTest"))) XeniaWeather::Force(GetWorld(), EXeniaSky::Clear, 0.f);
	const bool bLag = FParse::Param(FCommandLine::Get(), TEXT("XeniaLagTest"));
	bDemo = FParse::Param(FCommandLine::Get(), TEXT("XeniaDemo"));
	bCampTest = FParse::Param(FCommandLine::Get(), TEXT("XeniaCampTest"));
	bCaveTest = FParse::Param(FCommandLine::Get(), TEXT("XeniaCaveTest"));
	if (bCampTest || bCaveTest) bDemo = true;
	if ((Mode == EXeniaMode::Solo || Mode == EXeniaMode::Coop) && !bQuietTest)
	{
		// No hand-placed camps in the procedural rebuild; spawn base manager when ready
		CampSpawnI = -1;
		bDeferBase = true;
	}
	bBaseTest = FParse::Param(FCommandLine::Get(), TEXT("XeniaBaseTest"));
	bRaidTest = bBaseTest && FParse::Param(FCommandLine::Get(), TEXT("XeniaRaidTest"));
	AXeniaRattler::bRaidIgnorePlayers = bRaidTest;
	if (Mode == EXeniaMode::Menu)
	{
		// a couple of distant Rattlers wander for atmosphere
		for (int32 r = 0; r < 2; ++r) SpawnRattler(false);
	}
	else if (!bLag && !bDemo && !bQuietTest)
	{
		RattlerLeft = FMath::Max(0, TargetRattlers - 2);
		RattlerPair = 2;
	}
	Phase = bLag ? EPhase::Warmup : EPhase::Off;
	UE_LOG(LogXenia, Log, TEXT("XeniaSliceReady lagtest=%d"), bLag ? 1 : 0);
	if (bServerWorld) UE_LOG(LogXenia, Log, TEXT("XeniaServerReady version=%s port=%d netmode=%d used_mb=%d saved=%s"), Xenia::Version, GetWorld()->URL.Port, (int32)GetNetMode(), (int32)(FPlatformMemory::GetStats().UsedPhysical >> 20), *FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()));
}

void AXeniaGameMode::SpawnLootRun()
{
	// Step 2: the loot run from the world rules (seeded): rocket pads on wide open flats far apart, the Ashfall Vault
	// on remote flat high ground (it raises its own portal), and a ruin in each different kind of country
	UWorld* W = GetWorld();
	const AXeniaPlanet* Pl = AXeniaPlanet::Get(W);
	if (!W || !Pl || AXeniaVault::Get(W)) return;
	FRandomStream R(XeniaWorld::GetSeed() ^ 0x10077);
	const float Lim = XeniaWorld::WorldHalf * 0.85f;
	auto Rand = [&]() { const float A = R.FRandRange(0.f, 2.f * PI), Rad = FMath::Sqrt(R.FRandRange(0.01f, 1.f)) * Lim; return FVector2D(FMath::Cos(A) * Rad, FMath::Sin(A) * Rad); };
	// height spread of the ground over a footprint (9 points); 1e9 if any of it is wet or near the waterline
	auto Spread = [&](const FVector2D& C, float HX, float HY, float* Top)
	{
		float Lo = 1e9f, Hi = -1e9f;
		for (int32 j = 0; j < 9; ++j)
		{
			const float X = C.X + ((j % 3) - 1) * HX, Y = C.Y + ((j / 3) - 1) * HY;
			const float Z = Pl->LandZ(X, Y);   // cheap analytic height for screening; the final spot uses the exact ground
			if (Z < Pl->SeaZ(X, Y) + 150.f) return 1e9f;
			Lo = FMath::Min(Lo, Z); Hi = FMath::Max(Hi, Z);
		}
		if (Top) *Top = Hi;
		return Hi - Lo;
	};
	TArray<FVector2D> Taken;
	for (TActorIterator<AXeniaSite> It(W); It; ++It) Taken.Add(FVector2D(It->GetActorLocation()));
	auto Clear = [&](const FVector2D& C, float Gap) { for (const FVector2D& T : Taken) if (FVector2D::Distance(T, C) < Gap) return false; return true; };
	FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	// rocket pads: the flattest open ground among many tries, the two far apart so a launch is a journey
	int32 Pads = 0;
	for (int32 i = 0; i < AXeniaRocketPad::NumPads; ++i)
	{
		FVector2D Best = FVector2D::ZeroVector; float BestS = 1e9f;
		for (int32 k = 0; k < 400; ++k)
		{
			const FVector2D C = Rand();
			if (!Clear(C, i == 0 ? 15000.f : 60000.f)) continue;
			const float S = Spread(C, 900.f, 900.f, nullptr);
			if (S < BestS) { BestS = S; Best = C; }
			if (BestS < 40.f) break;
		}
		if (BestS > 1e8f) { UE_LOG(LogXenia, Warning, TEXT("XeniaLootRun no ground for pad %d"), i); continue; }
		const FVector At(Best, Pl->GroundZ(Best.X, Best.Y));
		const FTransform T(FRotator(0, R.FRandRange(0.f, 360.f), 0), At);
		if (AXeniaRocketPad* Pd = W->SpawnActorDeferred<AXeniaRocketPad>(AXeniaRocketPad::StaticClass(), T, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
		{
			Pd->PadIndex = (uint8)i;
			UGameplayStatics::FinishSpawningActor(Pd, T);
			Taken.Add(Best); ++Pads;
			UE_LOG(LogXenia, Log, TEXT("XeniaLootRun pad %d at=%s spread=%.0f"), i, *At.ToCompactString(), BestS);
		}
	}
	// the Ashfall Vault: high, remote and flat enough to stand on; the floor sits on the highest ground under it
	{
		FVector2D Best = FVector2D::ZeroVector; float BestScore = -1e9f, BestTop = 0.f;
		for (int32 k = 0; k < 700; ++k)
		{
			const FVector2D C = Rand();
			if (!Clear(C, 40000.f)) continue;
			float Top = 0.f;
			const float S = Spread(C, 1900.f, 1400.f, &Top);
			if (S > 500.f) continue;
			const float Score = Top - 3.f * S;   // high ground, but a steep footing loses
			if (Score > BestScore) { BestScore = Score; Best = C; BestTop = Top; }
		}
		if (BestScore > -1e8f)
		{
			for (int32 j = 0; j < 9; ++j) BestTop = FMath::Max(BestTop, Pl->GroundZ(Best.X + ((j % 3) - 1) * 1900.f, Best.Y + ((j / 3) - 1) * 1400.f));   // the exact ground
			W->SpawnActor<AXeniaVault>(AXeniaVault::StaticClass(), FVector(Best.X, Best.Y, BestTop + 10.f), FRotator(0, R.FRandRange(0.f, 360.f), 0), SP);
			Taken.Add(Best);
			UE_LOG(LogXenia, Log, TEXT("XeniaLootRun vault at=%s"), *FVector(Best, BestTop).ToCompactString());
		}
		else UE_LOG(LogXenia, Warning, TEXT("XeniaLootRun no ground for the vault"));
	}
	// ruins: one in each different country (biome) the rules turn up, a gentle footing and well spread out
	int32 Ruins = 0;
	TSet<uint8> Seen;
	for (int32 k = 0; k < 1500 && Ruins < 6; ++k)
	{
		const FVector2D C = Rand();
		const EXeniaBiome B = XeniaWorld::BiomeAt(C.X, C.Y);
		if (B == EXeniaBiome::Ocean || Seen.Contains((uint8)B) || !Clear(C, 25000.f)) continue;
		if (Spread(C, 900.f, 900.f, nullptr) > 250.f) continue;
		const FVector At(C, Pl->GroundZ(C.X, C.Y));
		const FTransform T(FRotator(0, R.FRandRange(0.f, 360.f), 0), At + FVector(0, 0, 5.f));
		if (AXeniaRuinKit* Rk = W->SpawnActorDeferred<AXeniaRuinKit>(AXeniaRuinKit::StaticClass(), T, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
		{
			Rk->Kind = (uint8)(Ruins % AXeniaRuinKit::NumKinds);
			UGameplayStatics::FinishSpawningActor(Rk, T);
			Seen.Add((uint8)B); Taken.Add(C); ++Ruins;
			UE_LOG(LogXenia, Log, TEXT("XeniaLootRun ruin %s at=%s biome=%d"), AXeniaRuinKit::KindName(Rk->Kind), *At.ToCompactString(), (int32)B);
		}
	}
	UE_LOG(LogXenia, Log, TEXT("XeniaLootRun ready pads=%d vault=%d ruins=%d"), Pads, AXeniaVault::Get(W) ? 1 : 0, Ruins);
}

void AXeniaGameMode::SpawnPlanet()
{
	if (AXeniaPlanet::Get(GetWorld())) return;
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	GetWorld()->SpawnActor<AXeniaPlanet>(AXeniaPlanet::StaticClass(), FTransform::Identity, SP);
}

void AXeniaGameMode::TickDeferredSpawn()
{
	if (CampSpawnI >= 0 && CampSpawnI < Xenia::NumCamps)
	{
		const int32 i = CampSpawnI++;
		FVector G;
		if (Xenia::CampInCave(i)) XeniaCaves::CaveFloor(GetWorld(), Xenia::CaveNestSpot(i), G);
		else if (!GroundAt(Xenia::CampSpot(i), G)) G = FVector(Xenia::CampSpot(i), 0.f);
		const FTransform T(FRotator(0, i * 70.f, 0), G);
		if (AXeniaCamp* C = GetWorld()->SpawnActorDeferred<AXeniaCamp>(AXeniaCamp::StaticClass(), T, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
		{
			C->CampIndex = i;
			C->FinishSpawning(T);
			UE_LOG(LogXenia, Log, TEXT("XeniaCamps camp=%s at=%s"), Xenia::CampName(i), *G.ToCompactString());
		}
		if (CampSpawnI >= Xenia::NumCamps) UE_LOG(LogXenia, Log, TEXT("XeniaCamps spawned=%d"), Xenia::NumCamps);
		return; // one camp per tick
	}
	if (bDeferBase)
	{
		bDeferBase = false;
		FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		GetWorld()->SpawnActor<AXeniaBase>(AXeniaBase::StaticClass(), FTransform::Identity, SP);
		return;
	}
	if (RattlerLeft > 0)
	{
		SpawnRattler(false);
		--RattlerLeft;
		return;
	}
	if (RattlerPair > 0)
	{
		const int32 r = 2 - RattlerPair;
		--RattlerPair;
		FVector G; GroundAt(FVector2D(4200.f, -600.f + r * 1200.f), G);
		FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
		GetWorld()->SpawnActor<AXeniaRattler>(G + FVector(0, 0, 80), FRotator(0, 180, 0), SP);
	}
}

void AXeniaGameMode::Tick(float Dt)
{
	Super::Tick(Dt);
	TickDeferredSpawn();
	if (bServerWorld)
	{
		// the always-on world saves itself: player ledgers every 30 s, and the world file whenever something changed
		if ((LedgerT -= Dt) <= 0.f) { LedgerT = 30.f; WriteAllLedgers(); }
		TickRestart(Dt);
		TickAdmin(Dt);
		TickHealth(Dt);
		TickIdle(Dt);
		UXeniaSave::FlushIfDirty(Dt);
	}
	if (bBaseTest) { if (AXeniaGameState* GS = XGS()) GS->Humans = HumanCount(); TickBaseTest(Dt); }
	if (bCampTest) { TickCampTest(Dt); return; }
	if (bCaveTest) return;   // -XeniaCaveTest: AXeniaCaveTest drives the player (XeniaCaveTest.cpp)
	if (bDemo) { TickDemo(Dt); return; }
	if (AXeniaGameState* GS = XGS()) GS->Humans = HumanCount();
	if (Mode == EXeniaMode::Menu || bQuietTest || (bServerWorld && RealHumans() == 0)) TargetRattlers = 0;
	else   // DESIGN item 1: each player adds their own cap, bigger the farther they are from town
	{
		TargetRattlers = 0;
		for (TActorIterator<AXeniaCharacter> It(GetWorld()); It; ++It) if (!It->bIsBot && !It->bDead && It->IsPlayerControlled()) TargetRattlers += RoamerCap(It->GetActorLocation());
	}
	if (Phase == EPhase::Off || Phase == EPhase::Done)
	{
		if (Phase == EPhase::Off)
		{
			RespawnT -= Dt;
			if (RespawnT <= 0.f)
			{
				RespawnT = 4.f;
				int32 N = 0;
				for (TActorIterator<AXeniaRattler> It(GetWorld()); It; ++It) if (It->CampIndex < 0 && !It->IsPosted()) ++N;   // camp packs and posted site guards don't count as roamers
				if (N < TargetRattlers) SpawnRattler(true);
			}
		}
		return;
	}
	AXeniaPlayerController* PC = Cast<AXeniaPlayerController>(GetWorld()->GetFirstPlayerController());
	ACharacter* C = PC ? Cast<ACharacter>(PC->GetPawn()) : nullptr;
	if (!C) return;
	if (Phase == EPhase::Warmup)
	{
		Warm -= Dt;
		if (Warm <= 0.f) { Phase = EPhase::IdleWait; IdleLeft = 2; }
		return;
	}
	if (Phase == EPhase::Armed)
	{
		if (!C->GetActorLocation().Equals(RestLocation, 0.0f))
		{
			FlushRenderingCommands();
			SamplesMs.Add((FPlatformTime::Seconds() - LagT0) * 1000.0);
			PC->InjectW(false);
			C->GetCharacterMovement()->StopMovementImmediately();
			C->SetActorLocation(RestLocation);
			IdleLeft = 3;
			Phase = EPhase::IdleWait;
			if (SamplesMs.Num() >= 100) { WriteLagResults(); Phase = EPhase::Done; }
		}
		return;
	}
	if (Phase == EPhase::IdleWait)
	{
		if (IdleLeft-- > 0) return;
		Phase = EPhase::ArmPending;
		RestLocation = C->GetActorLocation();
		GetWorldTimerManager().SetTimerForNextTick([this, PC]()
		{
			if (Phase != EPhase::ArmPending) return;
			LagT0 = FPlatformTime::Seconds();
			bMoved = false;
			Phase = EPhase::Armed;
			PC->InjectW(true);
		});
	}
}

void AXeniaGameMode::WriteLagResults()
{
	double Sum = 0.0, Min = TNumericLimits<double>::Max(), Max = 0.0;
	for (double V : SamplesMs) { Sum += V; Min = FMath::Min(Min, V); Max = FMath::Max(Max, V); }
	const int32 N = SamplesMs.Num();
	const double Avg = N > 0 ? Sum / N : 0.0;
	UE_LOG(LogXenia, Log, TEXT("XeniaLagDone avg=%.3f min=%.3f max=%.3f samples=%d"), Avg, Min, Max, N);
	const FString Json = FString::Printf(
		TEXT("{\n  \"inputLagAvgMs\": %.3f,\n  \"inputLagMs\": {\n    \"average\": %.3f,\n    \"min\": %.3f,\n    \"max\": %.3f,\n    \"samples\": %d\n  }\n}\n"),
		Avg, Avg, Min, Max, N);
	FFileHelper::SaveStringToFile(Json, *(FPaths::ProjectSavedDir() / TEXT("input_lag.json")));
}

// -XeniaDemo: scripted bot that exercises mining, the beam and combat, logging results (for automated verification)
void AXeniaGameMode::TickDemo(float Dt)
{
	DemoT += Dt;
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	AXeniaCharacter* P = PC ? Cast<AXeniaCharacter>(PC->GetPawn()) : nullptr;
	if (!P) return;
	auto AimAt = [&](const FVector& T)
	{
		const FVector From = P->Cam->GetComponentLocation();
		PC->SetControlRotation((T - From).Rotation());
	};
	auto Nearest = [&](UClass* Cls) -> AActor*
	{
		AActor* Best = nullptr; float BD = 1e12f;
		for (TActorIterator<AActor> It(GetWorld(), Cls); It; ++It)
		{
			const float D = FVector::DistSquared(It->GetActorLocation(), P->GetActorLocation());
			if (D < BD) { BD = D; Best = *It; }
		}
		return Best;
	};
	P->SetFiring(false); P->SetBeam(false);
	if (DemoT > 2.f && DemoT < 10.f)
	{
		if (AActor* O = Nearest(AXeniaOreNode::StaticClass()))
		{
			AimAt(O->GetActorLocation() + FVector(0, 0, 60));
			if (DemoT < 3.f) P->SetFiring(true); else P->SetBeam(true);
		}
	}
	if (DemoT > 10.f && DemoT - Dt <= 10.f)
	{
		for (int32 r = 0; r < 3; ++r)
		{
			const FVector2D XY = FVector2D(P->GetActorLocation()) + FVector2D(FRotator(0, PC->GetControlRotation().Yaw + (r - 1) * 25.f, 0).Vector()) * 1800.f;
			FVector G; GroundAt(XY, G);
			FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
			GetWorld()->SpawnActor<AXeniaRattler>(G + FVector(0, 0, 80), FRotator::ZeroRotator, SP);
		}
	}
	if (DemoT > 12.f && DemoT < 30.f)
	{
		if (AActor* Rt = Nearest(AXeniaRattler::StaticClass()))
		{
			AimAt(Rt->GetActorLocation());
			P->SetFiring(true);
		}
	}
	DemoLogT -= Dt;
	if (DemoLogT <= 0.f)
	{
		DemoLogT = 1.f;
		int32 N = 0; for (TActorIterator<AXeniaRattler> It(GetWorld()); It; ++It) ++N;
		UE_LOG(LogXenia, Log, TEXT("XeniaDemo t=%.1f ore=%d kills=%d hp=%.0f rattlers=%d fps=%.0f"), DemoT, P->Ore, P->Kills, P->Health, N, 1.f / FMath::Max(Dt, 0.0001f));
	}
}

void AXeniaGameMode::SpawnCamps()
{
}

void AXeniaGameMode::SpawnCaves()
{
}

void AXeniaGameMode::ReportNoise(const FVector& Loc, float Radius, AActor* Source)
{
	for (TActorIterator<AXeniaCamp> It(GetWorld()); It; ++It) It->HearNoise(Loc, Radius, Source);
	if (AXeniaWildlife* Wild = AXeniaWildlife::Get(GetWorld())) Wild->HearNoise(Loc, Radius, Source);
	// v0.24: rattlers away from camp still hear a loud dig or a gunshot and come to look
	for (TActorIterator<AXeniaRattler> It(GetWorld()); It; ++It)
	{
		if (It->Health <= 0.f) continue;
		const float D = FVector::Dist2D(It->GetActorLocation(), Loc);
		if (D >= Radius) continue;
		if (AXeniaRattlerAI* AI = Cast<AXeniaRattlerAI>(It->GetController()))
		{
			if (AActor* S = Source) AI->Alert(S);
			AI->Investigate(Loc);
		}
	}
}

// -XeniaCampTest: an autopilot that walks into each camp, fights, picks up its loot, and logs it.
void AXeniaGameMode::TickCampTest(float Dt)
{
	DemoT += Dt;
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	AXeniaCharacter* P = PC ? Cast<AXeniaCharacter>(PC->GetPawn()) : nullptr;
	if (!P) return;
	P->SetFiring(false); P->SetBeam(false);
	AXeniaCamp* Camp = nullptr;
	for (TActorIterator<AXeniaCamp> It(GetWorld()); It; ++It) if (It->CampIndex == TestCamp) Camp = *It;
	if (!Camp) return;
	if (P->bDead) { bTestWasDead = true; return; }
	if (bTestWasDead) { bTestWasDead = false; TestIdleT = 1.f; UE_LOG(LogXenia, Log, TEXT("XeniaCampTest respawned, heading back")); }
	// stuck on a rock or an ore cluster: hop
	TestStuckT += Dt;
	if (TestStuckT > 1.5f) { if (FVector::Dist2D(P->GetActorLocation(), TestLastPos) < 60.f) P->Jump(); TestLastPos = P->GetActorLocation(); TestStuckT = 0.f; }
	auto Ground = [&](const FVector& At) { FVector G; GroundAt(FVector2D(At), G); return G; };
	const bool bReady = DemoT > 3.f && (Mode != EXeniaMode::Coop || HumanCount() >= 2 || DemoT > 45.f);   // co-op: wait for the second player
	if ((bReady && !bTestStarted) || (TestIdleT > 0.f && (TestIdleT -= Dt) <= 0.f))
	{
		// drop in 2.2 km from the camp, facing it
		const FVector C = Camp->GetActorLocation();
		const FVector Dir = (FVector(0, 0, 0) - C).GetSafeNormal2D();
		const FVector At = Ground(C + Dir * 2200.f) + FVector(0, 0, 120);
		P->TeleportTo(At, (C - At).Rotation());
		PC->SetControlRotation(FRotator(0, (C - At).Rotation().Yaw, 0));
		bTestStarted = true;
		UE_LOG(LogXenia, Log, TEXT("XeniaCampTest go camp=%s humans=%d"), Xenia::CampName(TestCamp), HumanCount());
	}
	if (!bTestStarted || TestIdleT > 0.f) return;
	const FVector Me = P->GetActorLocation();
	// walk along a navmesh path (straight lines get stuck on camp rocks)
	auto Steer = [&](const FVector& T) -> FVector
	{
		UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(this, Me, T);
		if (Path && Path->IsValid())
			for (const FVector& Pt : Path->PathPoints) if (FVector::Dist2D(Pt, Me) > 90.f) return (Pt - Me).GetSafeNormal2D();
		return (T - Me).GetSafeNormal2D();
	};
	auto MoveTo = [&](const FVector& T) { const FVector D = Steer(T); P->AddMovementInput(D, 1.f); PC->SetControlRotation(FRotator(0, D.Rotation().Yaw, 0)); };
	// fight: the nearest rattler in range, the Alpha first if it is close
	AXeniaRattler* Best = nullptr; float BD = 3200.f;
	for (TActorIterator<AXeniaRattler> It(GetWorld()); It; ++It)
	{
		if (It->Health <= 0.f) continue;
		float D = FVector::Dist(It->GetActorLocation(), Me);
		if (It->Kind == ERattlerKind::Alpha) D *= 0.6f;
		if (D < BD) { BD = D; Best = *It; }
	}
	if (Best)
	{
		const FVector From = P->Cam->GetComponentLocation();
		const FVector Aim = Best->GetActorLocation() + Best->GetActorForwardVector() * (Best->Kind == ERattlerKind::Alpha ? 70.f : 25.f);
		PC->SetControlRotation((Aim - From).Rotation());
		FHitResult H; FCollisionQueryParams Q(TEXT("CampTestLOS"), false, P); Q.AddIgnoredActor(Best);
		const bool bSee = !GetWorld()->LineTraceSingleByChannel(H, From, Best->GetActorLocation(), ECC_Visibility, Q);
		P->SetFiring(bSee);
		if (BD > 1100.f || !bSee) P->AddMovementInput(Steer(Best->GetActorLocation()), 1.f);
	}
	else
	{
		// loot meant for us
		AXeniaLootDrop* Loot = nullptr; float LD = 4000.f;
		for (TActorIterator<AXeniaLootDrop> It(GetWorld()); It; ++It)
			if (!It->For || It->For == P) { const float D = FVector::Dist2D(It->GetActorLocation(), Me); if (D < LD) { LD = D; Loot = *It; } }
		if (Loot) MoveTo(Loot->GetActorLocation());
		else if (!Camp->bCleared) MoveTo(Camp->GetActorLocation());
		else if (TestCleared <= TestCamp)
		{
			TestCleared = TestCamp + 1;
			if (TestCamp + 1 < Xenia::NumSurfaceCamps) { TestCamp++; TestIdleT = 4.f; }
		}
	}
	DemoLogT -= Dt;
	if (DemoLogT <= 0.f)
	{
		DemoLogT = 1.f;
		int32 Fleeing = 0, Alive = 0; int32 AlphaPct = -1;
		for (TActorIterator<AXeniaRattler> It(GetWorld()); It; ++It)
			if (It->CampIndex == TestCamp && It->Health > 0.f) { ++Alive; if (It->bFleeing) ++Fleeing; if (It->Kind == ERattlerKind::Alpha) AlphaPct = It->HealthPct; }
		if (FMath::RoundToInt(DemoT) % 10 == 0)
		{
			FString Diag;
			for (TActorIterator<AXeniaRattler> It(GetWorld()); It; ++It)
				if (It->CampIndex == TestCamp && It->Health > 0.f)
					Diag += FString::Printf(TEXT(" [%s k=%d hp=%d d=%.0f z=%.0f chase=%d]"), *It->GetName(), (int32)It->Kind, It->HealthPct, FVector::Dist2D(It->GetActorLocation(), Me), It->GetActorLocation().Z, It->bChasing ? 1 : 0);
			UE_LOG(LogXenia, Log, TEXT("XeniaCampDiag t=%.0f me=%s target=%s%s"), DemoT, *Me.ToCompactString(), *GetNameSafe(Best), *Diag);
		}
		UE_LOG(LogXenia, Log, TEXT("XeniaCampTest t=%.0f camp=%s alert=%d alive=%d alpha=%d fleeing=%d cleared=%d hp=%.0f kills=%d armory=%d weapon=\"%s\" loot_live=%d fps=%.0f"),
			DemoT, Xenia::CampName(TestCamp), Camp->bAlert ? 1 : 0, Alive, AlphaPct, Fleeing, TestCleared, P->Health, P->Kills,
			UXeniaSave::Get()->Armory.Num(), *P->WeaponLabel(), AXeniaLootDrop::LiveCount(GetWorld()), 1.f / FMath::Max(Dt, 0.0001f));
	}
}

// screenshot spot: a clear patch of ground a little outside the plot, looking back at the core
void AXeniaGameMode::BaseView(AXeniaCharacter* P, APlayerController* PC, AXeniaBase* B)
{
	const int32 R = XeniaBase::PlotHalf(B->CoreTier) + 4;
	FVector Best = B->CellWorld(-R, -R);
	for (int32 a = 0; a < 16; ++a)
	{
		const float Ang = a * PI / 8.f + PI * 1.25f;
		const FVector Try = (FVector)B->Center + FVector(FMath::Cos(Ang), FMath::Sin(Ang), 0) * R * XeniaBase::Cell;
		FVector G; if (!GroundAt(FVector2D(Try), G)) continue;
		TArray<FOverlapResult> Ov; FCollisionQueryParams Q(TEXT("XeniaView"), false, P);
		GetWorld()->OverlapMultiByChannel(Ov, G + FVector(0, 0, 200), FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(350.f), Q);
		bool bClear = true;
		for (const FOverlapResult& O : Ov)
		{
			const UStaticMeshComponent* SM = Cast<UStaticMeshComponent>(O.GetComponent());
			const FString N = SM && SM->GetStaticMesh() ? SM->GetStaticMesh()->GetName() : TEXT("?");
			if (!N.Contains(TEXT("Terrain"))) { bClear = false; break; }
		}
		for (TActorIterator<AXeniaOreNode> It(GetWorld()); It && bClear; ++It) if (FVector::Dist2D(It->GetActorLocation(), G) < 700.f) bClear = false;
		if (bClear) { Best = G; break; }
	}
	P->TeleportTo(Best + FVector(0, 0, 120), FRotator::ZeroRotator);
	FRotator Look = ((FVector)B->Center - Best).Rotation(); Look.Pitch = -14.f;
	P->SetActorRotation(FRotator(0, Look.Yaw, 0)); PC->SetControlRotation(Look);
	UE_LOG(LogXenia, Log, TEXT("XeniaBaseTest view at=%s"), *Best.ToCompactString());
}

// -XeniaBaseTest: claims a plot at the first good site, builds a small base, crafts, upgrades,
// lets the drills work, collects, checks a turret kill and (with two players) the pair builds.
// A second run on the same test profile (optionally -XeniaOfflineSim=1800) checks offline production.
void AXeniaGameMode::TickBaseTest(float Dt)
{
	using namespace XeniaBase;
	BaseT += Dt; BaseStepT -= Dt;
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	AXeniaCharacter* P = PC ? Cast<AXeniaCharacter>(PC->GetPawn()) : nullptr;
	AXeniaBase* B = AXeniaBase::Get(GetWorld());
	if (!P || !B || P->bDead || BaseT < 4.f || BaseStepT > 0.f || (BaseStep >= 1000 && BaseStep < 1900)) return;
	BaseStepT = 0.6f;
	FString Msg;
	auto Log = [&](const TCHAR* What, bool bOk) { UE_LOG(LogXenia, Log, TEXT("XeniaBaseTest step=%d t=%.0f %s ok=%d msg=\"%s\" bank=%d,%d,%d,%d"), BaseStep, BaseT, What, bOk ? 1 : 0, *Msg, P->Bank[0], P->Bank[1], P->Bank[2], P->Bank[3]); };
	auto Stand = [&](int32 X, int32 Y, float Yaw)
	{
		FVector G = B->CellWorld(X, Y); FVector Gr; if (GroundAt(FVector2D(G), Gr)) G.Z = FMath::Max(Gr.Z, B->Center.Z + 10.f);
		P->TeleportTo(G + FVector(0, 0, 110), FRotator(0, Yaw, 0)); PC->SetControlRotation(FRotator(-12, Yaw, 0));
	};
	auto Build = [&](uint8 T, int32 X, int32 Y, uint8 R) { const bool bOk = B->TryBuild(P, T, X, Y, R, Msg); Log(*FString::Printf(TEXT("build %s %d,%d r%d"), Def(T).Name, X, Y, R), bOk); return bOk; };
	if (BaseStep >= 1900) { TickRaidTest(P, PC, B); return; }
	if (BaseStep >= 500 && BaseStep < 1000)
	{
		// second run: the base came back from the save; walk the producers to collect what piled up offline
		TArray<AXeniaPiece*> Prod;
		for (AXeniaPiece* Pc : B->Pieces) if (Pc && IsProducer(Pc->Type)) Prod.Add(Pc);
		const int32 I = (BaseStep - 500) / 6;
		if (BaseStep == 500) { for (AXeniaPiece* Pc : Prod) { Msg = FString::Printf(TEXT("%s lv%d stored=%.1f"), Def(Pc->Type).Name, Pc->Level, Pc->StoredTotal()); Log(TEXT("reloaded"), true); } Msg = B->OfflineReport; Log(TEXT("offline report"), !B->OfflineReport.IsEmpty()); }
		if (I < Prod.Num()) { if ((BaseStep - 500) % 6 == 0) Stand(Prod[I]->CellX + 1, Prod[I]->CellY, 180.f); ++BaseStep; return; }
		Msg = FString::Printf(TEXT("tier=%d pieces=%d"), B->CoreTier, B->Pieces.Num()); Log(TEXT("reload done"), true);
		BaseView(P, PC, B);
		UE_LOG(LogXenia, Log, TEXT("XeniaBaseTest done"));
		BaseStep = 1000; return;
	}
	switch (BaseStep)
	{
	case 0:
		if (UXeniaSave::IsTestProfile())
		{
			const int32 Want[4] = { 4000, 2000, 900, 300 };
			for (int32 t = 0; t < 4; ++t) if (P->Bank[t] < Want[t]) P->GrantOre(t, Want[t] - P->Bank[t]);
		}
		Msg = FString::Printf(TEXT("sites=%d claimed=%d"), B->Sites.Num(), B->bClaimed ? 1 : 0);
		Log(TEXT("start"), true);
		BaseStep = B->bClaimed ? 500 : 1;
		return;
	case 1:
	{
		if (B->Sites.Num() == 0) { Msg = TEXT("no claim sites"); Log(TEXT("claim"), false); BaseStep = 1000; return; }
		const FVector S = B->Sites[0];
		P->TeleportTo(S + FVector(-900, 0, 150), FRotator::ZeroRotator);
		const bool bOk = B->TryClaim(P, S, Msg); Log(TEXT("claim"), bOk);
		BaseStep = bOk ? 2 : 1000;
		return;
	}
	}
	// the build list: a 3x3 room with a door and a workbench, turrets, a drill; then the core grows
	struct FStep { uint8 T; int8 X, Y, R; };
	static const FStep Room[] = {
		{P_Floor,1,-1,0},{P_Floor,2,-1,0},{P_Floor,3,-1,0},{P_Floor,1,0,0},{P_Floor,2,0,0},{P_Floor,3,0,0},{P_Floor,1,1,0},{P_Floor,2,1,0},{P_Floor,3,1,0},
		{P_Wall,1,-1,3},{P_Wall,2,-1,3},{P_Wall,3,-1,3},{P_Wall,1,1,1},{P_Wall,2,1,1},{P_Wall,3,1,1},
		{P_Wall,3,-1,0},{P_Wall,3,0,0},{P_Wall,3,1,0},{P_Wall,1,-1,2},{P_Door,1,0,2},{P_Wall,1,1,2},
		{P_Workbench,2,0,0},{P_Turret,-2,3,0},{P_Turret,-2,-3,0},{P_Drill,-1,3,0},
	};
	const int32 NRoom = UE_ARRAY_COUNT(Room);
	if (BaseStep >= 2 && BaseStep < 2 + NRoom)
	{
		const FStep& S = Room[BaseStep - 2];
		if (S.T == P_Workbench || S.T == P_Drill) Stand(0, -2, 0.f);
		Build(S.T, S.X, S.Y, (uint8)S.R);
		++BaseStep;
		return;
	}
	const int32 K = BaseStep - (2 + NRoom);
	switch (K)
	{
	case 0: { const bool bOk = B->TryCoreUp(P, Msg); Log(TEXT("core up"), bOk); break; }
	case 1: Build(P_Refinery, -1, -3, 0); break;
	case 2: Build(P_Drill, 0, 4, 0); break;
	case 3: { const bool bOk = B->TryCoreUp(P, Msg); Log(TEXT("core up"), bOk); break; }
	case 4: Build(P_Tandem, -3, 0, 0); break;   // solo: refused (pair only)
	case 5: Stand(2, 0, 180.f); P->DoCraft(0, 0, 1); Msg = TEXT("forge uncommon rifle"); Log(TEXT("craft"), true); break;
	case 6: P->DoCraft(0, 1, 2); Msg = TEXT("forge rare scattergun"); Log(TEXT("craft"), true); break;
	case 7: P->DoCraft(0, 2, 3); Msg = TEXT("forge epic dmr"); Log(TEXT("craft"), true); break;
	case 8: P->DoCraft(1, 0, 0); P->DoCraft(1, 0, 0); Msg = TEXT("rounds x2"); Log(TEXT("craft"), true); break;
	case 9: P->DoUseAmmo(); Msg = FString::Printf(TEXT("ember=%.0f"), P->EmberT); Log(TEXT("use rounds"), P->EmberT > 0.f); break;
	case 10: P->DoCraft(2, 0, 0); P->DoCraft(2, 1, 0); P->DoCraft(2, 2, 0); Msg = FString::Printf(TEXT("plating=%d beam=%d tuning=%d maxhp=%.0f"), P->Loadout.UpPlating, P->Loadout.UpBeam, P->Loadout.UpTuning, P->MaxHealth); Log(TEXT("gear"), true); break;
	case 11: case 12: case 13:
		for (AXeniaPiece* Pc : B->Pieces) if (Pc && Pc->Type == P_Drill) { const bool bOk = B->TryUpgrade(P, Pc, Msg); Log(TEXT("upgrade drill"), bOk); break; }
		break;
	case 14:
		for (AXeniaPiece* Pc : B->Pieces) if (Pc && Pc->Type == P_Refinery) { const bool bOk = B->TryUpgrade(P, Pc, Msg); Log(TEXT("upgrade refinery"), bOk); break; }
		break;
	case 15:
	{
		// pair build (needs a second player on the plot)
		int32 Moved = 0;
		for (TActorIterator<AXeniaCharacter> It(GetWorld()); It; ++It)
			if (*It != P && !It->bIsBot && It->IsPlayerControlled()) { It->TeleportTo(B->CellWorld(-1, 0) + FVector(0, 0, 150), FRotator::ZeroRotator); ++Moved; }
		if (Moved == 0 && GetNetMode() == NM_ListenServer && BaseT < 75.f) return;   // co-op run: wait for the client to join
		Msg = FString::Printf(TEXT("partners=%d humans=%d"), Moved, HumanCount()); Log(TEXT("pair gather"), Moved > 0);
		break;
	}
	case 16: { const bool bOk = B->TryCoreUp(P, Msg); Log(TEXT("pair core up T4"), bOk); break; }
	case 17: Build(P_Tandem, -3, 0, 0); break;
	case 18:
	{
		// a Rattler wanders up to the turrets
		const FVector At = B->CellWorld(-6, 3);
		FVector G; GroundAt(FVector2D(At), G);
		const FTransform T(FRotator::ZeroRotator, G + FVector(0, 0, 90));
		if (AXeniaRattler* R = GetWorld()->SpawnActorDeferred<AXeniaRattler>(AXeniaRattler::StaticClass(), T, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding))
		{ R->Setup(ERattlerKind::Biter, 1.f, nullptr, -1); R->FinishSpawning(T); }
		Msg = TEXT("rattler spawned near the turrets"); Log(TEXT("turret bait"), true);
		Stand(-1, 0, 0.f);   // at the door, looking in at the workbench
		break;
	}
	default:
		if (bRaidTest && K == 19) { BaseStep = 1900; return; }   // -XeniaRaidTest: raid, repairs and the death bag instead
		if (K < 19 + 75) { ++BaseStep; return; }   // ~45 s: production builds up, turrets work
		// walk to each producer to collect
		if (K == 19 + 75) { for (AXeniaPiece* Pc : B->Pieces) if (Pc && Pc->Type == P_Drill) { Msg = FString::Printf(TEXT("stored=%.1f"), Pc->StoredTotal()); Log(TEXT("drill before collect"), true); Stand(Pc->CellX + 1, Pc->CellY, 180.f); break; } }
		if (K == 19 + 80) { for (AXeniaPiece* Pc : B->Pieces) if (Pc && Pc->Type == P_Refinery) { Stand(Pc->CellX + 1, Pc->CellY, 180.f); break; } }
		if (K == 19 + 85)
		{
			for (AXeniaPiece* Pc : B->Pieces) if (Pc && IsProducer(Pc->Type)) { Msg = FString::Printf(TEXT("%s lv%d stored=%.1f"), Def(Pc->Type).Name, Pc->Level, Pc->StoredTotal()); Log(TEXT("after collect"), true); }
			float Inc[4]; Msg = FString::Printf(TEXT("income=%.1f next=\"%s\" pieces=%d tier=%d"), B->Income(Inc), *B->NextGoal(P->Bank), B->Pieces.Num(), B->CoreTier); Log(TEXT("summary"), true);
			B->SaveNow(); UXeniaSave::Store();
			// vantage for screenshots
			BaseView(P, PC, B);
			UE_LOG(LogXenia, Log, TEXT("XeniaBaseTest done"));
			BaseStep = 1000; return;
		}
		break;
	}
	if (BaseStep < 1000) ++BaseStep;
}

// -XeniaBaseTest -XeniaRaidTest: after the base is built, a raid (raiders ignore the player so the siege is visible),
// then beam repair + REPAIR ALL, then the death bag: carry ore + a gun off the plot, die, recover the bag, bank it.
void AXeniaGameMode::TickRaidTest(AXeniaCharacter* P, APlayerController* PC, AXeniaBase* B)
{
	using namespace XeniaBase;
	auto Pieces = [B]() { int32 N = 0, Hurt = 0; float MinF = 1.f; for (AXeniaPiece* X : B->Pieces) if (X) { ++N; const float F = X->HPFrac(); if (F < 0.999f) ++Hurt; MinF = FMath::Min(MinF, F); } return FString::Printf(TEXT("pieces=%d damaged=%d minhp=%.0f%%"), N, Hurt, MinF * 100.f); };
	auto L = [&](const FString& M) { UE_LOG(LogXenia, Log, TEXT("XeniaRaidTest step=%d t=%.0f %s carry=%d,%d,%d,%d bank=%d,%d,%d,%d"), BaseStep, BaseT, *M, P->Carry[0], P->Carry[1], P->Carry[2], P->Carry[3], P->Bank[0], P->Bank[1], P->Bank[2], P->Bank[3]); };
	auto StandAt = [&](const FVector& At, const FVector& Look)
	{
		FVector G; GroundAt(FVector2D(At), G);
		P->TeleportTo(G + FVector(0, 0, 120), FRotator::ZeroRotator);
		FRotator R = (Look - (G + FVector(0, 0, 120))).Rotation(); R.Pitch = FMath::Clamp(R.Pitch, -25.f, 10.f);
		P->SetActorRotation(FRotator(0, R.Yaw, 0)); PC->SetControlRotation(R);
	};
	const int32 S = BaseStep;
	// first-session objective chain on a fresh profile: mine -> (camp) -> claim -> build -> raid
	if (S < 2000)
	{
		if (S == 1900) { P->Tut = 0; P->TutMined = 0; P->AddOre(45, 0); L(TEXT("tut reset, mined 45")); }
		if (S == 1902) { L(FString::Printf(TEXT("tut after mining=%d (want 1)"), P->Tut)); P->TutEvent(1); }
		if (S == 1905) { L(FString::Printf(TEXT("tut after camp+claim+build=%d (want 4)"), P->Tut)); BaseStep = 2000; return; }
		++BaseStep; return;
	}
	if (S == 2000) { BaseView(P, PC, B); L(TEXT("before raid ") + Pieces()); B->StartRaidWarning(8.f); ++BaseStep; return; }
	if (S < 2900)
	{
		if (B->RaidState == 0 && !B->RaidResult.IsEmpty()) { L(FString::Printf(TEXT("raid over result=\"%s\" raids=%d %s tut=%d"), *B->RaidResult, B->RaidNum, *Pieces(), P->Tut)); BaseStep = 2900; return; }
		if ((S - 2001) % 10 == 0) L(FString::Printf(TEXT("raid state=%d wave=%d/%d left=%d night=%.2f %s"), B->RaidState, B->RaidWave, B->RaidWaves, B->RaidLeft, B->Night, *Pieces()));
		if (S - 2001 > 420) { L(TEXT("raid timeout (test)")); BaseStep = 2900; return; }
		++BaseStep; return;
	}
	if (S == 2900)
	{
		AXeniaPiece* Worst = nullptr;
		for (AXeniaPiece* X : B->Pieces) if (X && (!Worst || X->HPFrac() < Worst->HPFrac())) Worst = X;
		RepairPiece = Worst;
		if (Worst) { StandAt(Worst->GetActorLocation() + FVector(-500, -300, 0), Worst->GetActorLocation()); L(FString::Printf(TEXT("repair target %s hp=%.0f/%.0f"), Def(Worst->Type).Name, Worst->HP, Worst->MaxHP())); }
		++BaseStep; return;
	}
	if (S < 2906) { if (AXeniaPiece* X = RepairPiece.Get()) { B->BeamRepair(P, X, 0.6f); } ++BaseStep; return; }
	if (S == 2906)
	{
		if (AXeniaPiece* X = RepairPiece.Get()) L(FString::Printf(TEXT("beam repaired %s hp=%.0f/%.0f"), Def(X->Type).Name, X->HP, X->MaxHP()));
		FString Msg; const int32 Cost = B->RepairAllCost(); const bool bOk = B->TryRepairAll(P, Msg);
		L(FString::Printf(TEXT("repair all cost=%d ok=%d msg=\"%s\" %s"), Cost, bOk ? 1 : 0, *Msg, *Pieces()));
		BaseStep = 3000; return;
	}
	// ---- the death bag
	const FVector Off = (FVector)B->Center + FVector(0, 6500, 0);
	switch (S)
	{
	case 3000: StandAt(Off, Off + FVector(1000, 0, 0)); BankBefore = P->Bank[0]; L(TEXT("off the plot")); break;
	case 3001: P->AddOre(40, 0); P->AddOre(12, 1); AXeniaLootDrop::DropFor(GetWorld(), P->GetActorLocation() + FVector(60, 0, -60), 2, 1, 1.f, TEXT("bagtest")); L(TEXT("mined 40 Fe + 12 Co, gun dropped at feet")); break;
	case 3004: L(FString::Printf(TEXT("carrying guns=%d"), P->CarryGuns.Num())); UGameplayStatics::ApplyDamage(P, 99999.f, nullptr, nullptr, nullptr); break;
	case 3005: { int32 N = 0; FString W; for (TActorIterator<AXeniaBag> It(GetWorld()); It; ++It) { ++N; W = It->Contents(); } L(FString::Printf(TEXT("died bags=%d contents=\"%s\" marker=%d dead=%d"), N, *W, P->BagUntil > 0.f ? 1 : 0, P->bDead ? 1 : 0));
		if (FParse::Param(FCommandLine::Get(), TEXT("XeniaBagQuit"))) { UE_LOG(LogXenia, Log, TEXT("XeniaBaseTest done (bag left out for the restore check)")); BaseStep = 1000; return; }
		break; }
	case 3012: L(FString::Printf(TEXT("respawned at=%s onplot=%d"), *P->GetActorLocation().ToCompactString(), B->OnPlot(P->GetActorLocation(), 300.f) ? 1 : 0)); StandAt((FVector)P->BagAt + FVector(-1400, 300, 0), (FVector)P->BagAt); break;   // look at the bag (screenshot)
	case 3020: StandAt((FVector)P->BagAt, (FVector)P->BagAt + FVector(500, 0, 0)); break;
	case 3023: { int32 N = 0; for (TActorIterator<AXeniaBag> It(GetWorld()); It; ++It) ++N; L(FString::Printf(TEXT("recovered bags_left=%d guns=%d marker=%d"), N, P->CarryGuns.Num(), P->BagUntil > 0.f ? 1 : 0)); break; }
	case 3024: StandAt(B->CellWorld(0, -2), B->Center); break;
	case 3027: L(FString::Printf(TEXT("deposited fe_gain=%d guns=%d"), P->Bank[0] - BankBefore, P->CarryGuns.Num())); BaseView(P, PC, B); UE_LOG(LogXenia, Log, TEXT("XeniaBaseTest done")); BaseStep = 1000; return;
	}
	++BaseStep;
}

// ------------------------------------------------------------------ v0.8 admin console + capsules on shutdown
FString AXeniaGameMode::ControlDir() const
{
	FString Dir; if (!FParse::Value(FCommandLine::Get(), TEXT("XeniaControlDir="), Dir)) Dir = FPaths::ProjectSavedDir();
	return Dir;
}

void AXeniaGameMode::SealAllCapsules()
{
	// a restart must never eat a loot capsule: everything still lying out goes home first
	TArray<AXeniaBag*> Bags;
	for (TActorIterator<AXeniaBag> It(GetWorld()); It; ++It) if (It->Items.Num() > 0) Bags.Add(*It);
	for (AXeniaBag* B : Bags) B->SealAndReturn();
	if (Bags.Num()) UE_LOG(LogXenia, Log, TEXT("XeniaServer sealed %d loot capsules before saving"), Bags.Num());
}

void AXeniaGameMode::TickAdmin(float Dt)
{
	if ((AdminCheckT -= Dt) > 0.f) return;
	AdminCheckT = 1.f;
	const FString F = ControlDir() / TEXT("admin-cmd");
	if (!IFileManager::Get().FileExists(*F)) return;
	FString Txt; FFileHelper::LoadFileToString(Txt, *F); IFileManager::Get().Delete(*F, false, true, true);
	TArray<FString> Lines; Txt.ParseIntoArrayLines(Lines);
	FString Out;
	for (const FString& L0 : Lines)
	{
		const FString L = L0.TrimStartAndEnd();
		if (L.IsEmpty() || L.StartsWith(TEXT("#"))) continue;
		const FString R = RunAdmin(L);
		UE_LOG(LogXenia, Log, TEXT("XeniaAdmin %s -> %s"), *L.Left(120), *R);
		Out += FString::Printf(TEXT("[%s] %s\n  %s\n"), *FDateTime::UtcNow().ToIso8601(), *L.Left(200), *R.Replace(TEXT("\n"), TEXT("\n  ")));
	}
	FFileHelper::SaveStringToFile(Out, *(ControlDir() / TEXT("admin-out")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
	UXeniaSave::Store();
}

AXeniaCharacter* AXeniaGameMode::FindPlayer(const FString& Who) const
{
	for (TActorIterator<AXeniaCharacter> It(GetWorld()); It; ++It)
		if (!It->bIsBot && It->IsPlayerControlled() && (It->DisplayName().Equals(Who, ESearchCase::IgnoreCase) || It->AccountId == Who)) return *It;
	return nullptr;
}

FString AXeniaGameMode::RunAdmin(const FString& Line)
{
	TArray<FString> A; Line.ParseIntoArrayWS(A);
	if (A.Num() == 0) return TEXT("empty");
	const FString Cmd = A[0].ToLower();
	auto Rest = [&A](int32 From) { FString S; for (int32 i = From; i < A.Num(); ++i) S += (S.IsEmpty() ? TEXT("") : TEXT(" ")) + A[i]; return S; };
	AXeniaGameState* GS = XGS();
	if (Cmd == TEXT("players"))
	{
		FString S;
		for (TActorIterator<AXeniaCharacter> It(GetWorld()); It; ++It)
			if (!It->bIsBot && It->IsPlayerControlled())
			{
				FString Inv;
				for (int32 i = 0; i < It->Inv.Num(); ++i) if (!It->Inv[i].IsEmpty()) Inv += FString::Printf(TEXT(" [%d]%s"), i, *Xenia::ItemLog(It->Inv[i]));
				S += FString::Printf(TEXT("%s acct=%s hp=%.0f protect=%.0f stash=%d inv:%s\n"), *It->DisplayName(), *It->AccountId, It->Health, It->ProtectLeft, It->Stash.Num(), *Inv);
			}
		return S.IsEmpty() ? FString(TEXT("nobody online")) : S;
	}
	if (Cmd == TEXT("announce"))
	{
		const FString Msg = Rest(1).Left(160);
		if (Msg.IsEmpty() || !GS) return TEXT("usage: announce <text>");
		GS->ShowBanner(Msg, 8.f); GS->AddFeed(Msg);
		return TEXT("ok");
	}
	if (Cmd == TEXT("unban"))
	{
		if (A.Num() < 2) return TEXT("usage: unban <account id>");
		return UXeniaSave::Get()->Bans.Remove(A[1]) ? FString(TEXT("unbanned")) : FString(TEXT("not banned"));
	}
	if (Cmd == TEXT("bans"))
	{
		FString S; for (const auto& B : UXeniaSave::Get()->Bans) S += FString::Printf(TEXT("%s  %s\n"), *B.Key, *B.Value);
		return S.IsEmpty() ? FString(TEXT("no bans")) : S;
	}
	if (A.Num() < 2) return TEXT("commands: players | kick <name> [reason] | ban <name or account id> [reason] | unban <account id> | bans | give <name> <item> [count or rarity] | remove <name> <slot 1-16> | restore <name> login|death | announce <text>");
	AXeniaCharacter* P = FindPlayer(A[1]);
	if (Cmd == TEXT("ban"))
	{
		FString Acct = P ? P->AccountId : A[1];
		if (Acct.IsEmpty()) return TEXT("that player has no account id");
		const FString Why = Rest(2).Left(120);
		UXeniaSave::Get()->Bans.Add(Acct, Why);
		if (P) if (APlayerController* PC = Cast<APlayerController>(P->GetController())) { P->WriteLedger(); PC->ClientWasKicked(FText::FromString(TEXT("Banned from the Xenia server"))); PC->Destroy(); }
		return FString::Printf(TEXT("banned %s%s"), *Acct, P ? TEXT(" (kicked)") : TEXT(""));
	}
	if (!P) return FString::Printf(TEXT("no player online called %s"), *A[1]);
	if (Cmd == TEXT("kick"))
	{
		APlayerController* PC = Cast<APlayerController>(P->GetController());
		if (!PC) return TEXT("no controller");
		P->WriteLedger();
		const FString Why = Rest(2);
		PC->ClientWasKicked(FText::FromString(Why.IsEmpty() ? FString(TEXT("Kicked from the Xenia server")) : Why.Left(120)));
		PC->Destroy();
		return TEXT("kicked");
	}
	if (Cmd == TEXT("give"))
	{
		if (A.Num() < 3) return TEXT("usage: give <name> <medkit|stim|shield|grenade|cover|rifle|smg|shotgun|...> [count or rarity 0-4]");
		const FString K = A[2].ToLower();
		const int32 N = A.Num() > 3 ? FCString::Atoi(*A[3]) : 1;
		FXeniaItem It;
		for (int32 k = Xenia::IT_MedKit; k < Xenia::NumItemKinds; ++k)
			if (FString(Xenia::ItemName(k)).Replace(TEXT(" "), TEXT("")).ToLower() == K) It = Xenia::MakeItem(k, FMath::Clamp(N, 1, Xenia::ItemStack(k)));
		if (It.IsEmpty())
			for (int32 w = 0; w < Xenia::NumWeapons; ++w)
				if (FString(Xenia::Weapon(w).Name).ToLower().Contains(K))
				{
					const int32 Rar = FMath::Clamp(N, 0, Xenia::NumRarities - 1);
					if (Rar <= 0 || A.Num() < 4) It = Xenia::MakeStockGun(w);
					else { FRandomStream R(FMath::Rand()); FXeniaGun G = Xenia::RollGun(R, Rar, 0); G.Type = (uint8)w; G.Rarity = (uint8)Rar; It = Xenia::MakeGunItem(G); }
					It.Mag = -1;
					break;
				}
		if (It.IsEmpty()) return FString::Printf(TEXT("unknown item %s"), *K);
		if (!P->bItems) return TEXT("that player isn't on real items");
		if (!P->AddItem(It, TEXT("admin_give"))) { if (!P->StashAdd(It)) return TEXT("no room in inventory or crate"); XeniaItems::Log(P, TEXT("admin_give_crate"), It); return FString::Printf(TEXT("inventory full: put %s in their crate"), *Xenia::ItemLabel(It)); }
		P->ClientBaseMsg(FString::Printf(TEXT("An admin gave you: %s"), *Xenia::ItemLabel(It)), true);
		return FString::Printf(TEXT("gave %s"), *Xenia::ItemLabel(It));
	}
	if (Cmd == TEXT("remove"))
	{
		const int32 Slot = A.Num() > 2 ? FCString::Atoi(*A[2]) - 1 : -1;
		if (!P->Inv.IsValidIndex(Slot) || P->Inv[Slot].IsEmpty()) return TEXT("usage: remove <name> <slot 1-16> (an occupied slot; see players)");
		P->SyncHeldMag();
		const FXeniaItem It = P->Inv[Slot];
		XeniaItems::Log(P, TEXT("admin_remove"), It);
		P->Inv[Slot] = FXeniaItem();
		P->EquippedUid = Slot == P->HotSel ? 0 : P->EquippedUid;
		P->EquipSlot(P->HotSel);
		return FString::Printf(TEXT("removed %s"), *Xenia::ItemLog(It));
	}
	if (Cmd == TEXT("restore"))
	{
		const bool bDeath = A.Num() > 2 && A[2].ToLower() == TEXT("death");
		const int32 N = P->RestoreInv(bDeath);
		if (N < 0) return TEXT("that player isn't on real items");
		P->ClientBaseMsg(TEXT("An admin restored your inventory"), true);
		return FString::Printf(TEXT("restored %d items from %s"), N, bDeath ? TEXT("before their last death") : TEXT("login"));
	}
	return FString::Printf(TEXT("unknown command %s"), *Cmd);
}
