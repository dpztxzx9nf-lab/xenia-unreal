#include "XeniaPlayerController.h"
#include "XeniaVoxels.h"
#include "XeniaSites.h"
#include "XeniaTelemetry.h"
#include "XeniaUpdate.h"
#include "XeniaPvPTest.h"
#include "XeniaItemsTest.h"
#include "XeniaDigTest.h"
#include "XeniaCaveTest.h"
#include "XeniaPhysBench.h"
#include "XeniaStreamTest.h"
#include "XeniaPlanetTest.h"
#include "XeniaRaidTest.h"
#include "XeniaRespawnTest.h"
#include "XeniaArtTest.h"
#include "XeniaVehicleTest.h"
#include "XeniaWildlifeTest.h"
#include "XeniaToolsTest.h"
#include "XeniaLifeTest.h"
#include "XeniaWaterTest.h"
#include "XeniaWeather.h"
#include "XeniaSkiffTest.h"
#include "XeniaSeaLifeTest.h"
#include "XeniaPlacesTest.h"
#include "XeniaGuardsTest.h"
#include "XeniaWorkshopTest.h"
#include "XeniaWorldTest.h"
#include "XeniaMatterTest.h"
#include "XeniaWorld.h"
#include "XeniaPlanet.h"
#include "XeniaGunTest.h"
#include "XeniaPerfTour.h"
#include "XeniaAccount.h"
#include "XeniaSettings.h"
#include "XeniaMenu.h"
#include "XeniaCharacter.h"
#include "XeniaGameMode.h"
#include "XeniaGameState.h"
#include "XeniaRattler.h"
#include "XeniaOreNode.h"
#include "XeniaSave.h"
#include "InputCoreTypes.h"
#include "InputKeyEventArgs.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/InputComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Widgets/SWeakWidget.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/PlatformProcess.h"
#include "Misc/CommandLine.h"
#include "XeniaCave.h"
#include "XeniaBag.h"
#include "Framework/Application/SlateApplication.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaPC, Log, All);

static const TCHAR* MapPath = TEXT("/Game/XeniaSlice");

AXeniaPlayerController::AXeniaPlayerController()
{
	PrimaryActorTick.bCanEverTick = true;
}

void AXeniaPlayerController::InjectW(bool bDown)
{
	InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::W, bDown ? IE_Pressed : IE_Released, 1.0f));
}

EXeniaMode AXeniaPlayerController::CurrentMode() const
{
	if (const AXeniaGameState* GS = GetWorld()->GetGameState<AXeniaGameState>()) return GS->Mode;
	if (const AXeniaGameMode* GM = GetWorld()->GetAuthGameMode<AXeniaGameMode>()) return GM->Mode;
	return EXeniaMode::Solo;
}

// plain-English join errors: what went wrong and what to try
static bool TryJoinFallback(UWorld* W);
static void OnNetFail(UWorld* W, UNetDriver* D, ENetworkFailure::Type T, const FString& Err)
{
	if (T == ENetworkFailure::ConnectionTimeout && TryJoinFallback(W)) return;
	FString M;
	switch (T)
	{
	case ENetworkFailure::ConnectionTimeout:
		M = TEXT("No answer from the Xenia server. It may be restarting for an update: try JOIN XENIA again in a minute. Still stuck? Check your internet connection."); break;
	case ENetworkFailure::OutdatedClient: case ENetworkFailure::OutdatedServer:
		M = TEXT("Your Xenia is a different version from the server. Download the latest Xenia (the version is at the top of the main menu)."); break;
	case ENetworkFailure::PendingConnectionFailure:
		M = FString::Printf(TEXT("The Xenia server turned the connection down (%s). Try signing in again under SETTINGS > ACCOUNT."), *Err); break;
	case ENetworkFailure::ConnectionLost: case ENetworkFailure::FailureReceived:
		M = TEXT("Lost the connection to the Xenia server. If it was restarting or your internet dropped, just join again."); break;
	default:
		M = FString::Printf(TEXT("Connection problem with the Xenia server: %s"), *Err);
	}
	UXeniaSave::PendingNotice() = M;
	UE_LOG(LogTemp, Warning, TEXT("XeniaNetFail type=%d %s"), (int32)T, *M);
	XeniaUpdate::NoteNetFailure((int32)T, Err);   // v0.8.1: a restarting or updating server isn't an error: update if needed, then reconnect by itself
	XeniaTelemetry::Event(TEXT("net_fail"), { { TEXT("type"), FString::FromInt((int32)T) }, { TEXT("error"), Err.Left(160) } });
}
static int32 GJoinPath = 0;   // 0 = hostname, 1 = already tried the hidden fallback
static bool TryJoinFallback(UWorld* W)
{
	if (!W || GJoinPath != 0) return false;
	FString Cmd;
	if (FParse::Value(FCommandLine::Get(), TEXT("XeniaServerAddr="), Cmd) && !Cmd.IsEmpty()) return false;
	const FString Fallback = Xenia::ServerAddressFallback();
	if (Fallback.IsEmpty() || Fallback == Xenia::ServerAddress()) return false;
	AXeniaPlayerController* PC = Cast<AXeniaPlayerController>(W->GetFirstPlayerController());
	if (!PC || !PC->IsLocalController()) return false;
	GJoinPath = 1;
	UE_LOG(LogXeniaPC, Log, TEXT("XeniaJoin hostname unreachable; trying fallback host"));
	TWeakObjectPtr<AXeniaPlayerController> Self(PC);
	XeniaAccount::GetTicket([Self, Fallback](bool bOk, const FString& Ticket)
	{
		if (!Self.IsValid()) return;
		if (!bOk) { Self->OpenAccountScreen(); return; }
		FString A = Fallback;
		if (!A.Contains(TEXT(":"))) A += FString::Printf(TEXT(":%d"), Xenia::Port);
		UXeniaSave::SetServerSession(true);
		Self->ClientTravel(A + TEXT("?XT=") + Ticket, TRAVEL_Absolute);
	});
	return true;
}

static void OnTravelFail(UWorld* W, ETravelFailure::Type T, const FString& Err)
{
	if (TryJoinFallback(W)) return;
	UXeniaSave::PendingNotice() = FString::Printf(TEXT("Couldn't reach the Xenia server: %s. Try again in a minute."), *Err);
	UE_LOG(LogTemp, Warning, TEXT("XeniaTravelFail type=%d %s"), (int32)T, *Err);
	XeniaUpdate::NoteNetFailure(-1, Err);
	XeniaTelemetry::Event(TEXT("travel_fail"), { { TEXT("type"), FString::FromInt((int32)T) }, { TEXT("error"), Err.Left(160) } });
}

void AXeniaPlayerController::BeginPlay()
{
	Super::BeginPlay();
	if (!IsLocalController()) return;
	if (Xenia::IsServerProcess()) return;   // the headless server has no screen, menu or settings
	{ static bool bVol = false; if (!bVol) { bVol = true; XeniaSettings::ApplyStartup(); XeniaAccount::Load(); } }
	static bool bBound = false;
	if (!bBound && GEngine)
	{
		GEngine->OnNetworkFailure().AddStatic(&OnNetFail);
		GEngine->OnTravelFailure().AddStatic(&OnTravelFail);
		bBound = true;
	}
	bAuto = FParse::Param(FCommandLine::Get(), TEXT("XeniaAuto"));
	bTour = FParse::Param(FCommandLine::Get(), TEXT("XeniaMenuTour"));
	const AXeniaGameMode* GM = GetWorld()->GetAuthGameMode<AXeniaGameMode>();
	if (GetNetMode() != NM_Client) UXeniaSave::SetServerSession(false);   // back on this PC (menu or the test range)
	else XeniaUpdate::NoteJoined();   // inside the server world
	AXeniaPerfTour::MaybeStart(this);   // -XeniaPerfTour: the per-release performance tour (packaged)
	AXeniaGunTest::MaybeStart(this);   // -XeniaGunTest: automated ADS / ammo / settings checks
	AXeniaPvPTest::MaybeStart(this);
	if (FParse::Param(FCommandLine::Get(), TEXT("XeniaUpdaterTest")))   // -XeniaUpdaterTest: the hands-free updater's pure logic (no network, nothing installed)
	{
		static bool bDone = false;
		if (!bDone) { bDone = true; XeniaUpdate::SelfTest(); if (FParse::Param(FCommandLine::Get(), TEXT("XeniaTestQuit"))) UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false); }
	}
	AXeniaItemsTest::MaybeStart(this);   // -XeniaItemsTest: real items, protection, capsule, crate + bench, admin
	AXeniaDigTest::MaybeStart(this);   // -XeniaDigTest: digging, ore items, hostnames
	AXeniaCaveTest::MaybeStart(this);   // -XeniaCaveTest: walk into a real procedural cave, mine its wall, walk out
	AXeniaPhysBench::MaybeStart(this);   // -XeniaPhysBench: frame and game-thread cost of the physics (substepping)
	AXeniaStreamTest::MaybeStart(this);   // -XeniaStreamTest: cross new land fast, no frame over 33 ms
	AXeniaPlanetTest::MaybeStart(this);
	AXeniaVehicleTest::MaybeStart(this);   // -XeniaVehicleTest: world map, white salt, Dune Buggies
	AXeniaWildlifeTest::MaybeStart(this);   // -XeniaWildlifeTest: trap owners, wildlife
	AXeniaToolsTest::MaybeStart(this);      // -XeniaToolsTest: Step 3 bare hands to plasma
	AXeniaLifeTest::MaybeStart(this);       // -XeniaLifeTest: v0.24 weather, needs, noise hunt, random spawn
	AXeniaWaterTest::MaybeStart(this);      // -XeniaWaterTest: lagoon fills real ground, flush shore, underwater shots
	AXeniaSkiffTest::MaybeStart(this);
	AXeniaSeaLifeTest::MaybeStart(this);   // -XeniaSkiffTest: Rattlers vs the safe zone, the Sea Skiff
	AXeniaPlacesTest::MaybeStart(this);   // -XeniaPlacesTest: the hand-designed places
	AXeniaGuardsTest::MaybeStart(this);   // -XeniaGuardsTest: posted guards at the three places
	AXeniaWorkshopTest::MaybeStart(this);   // -XeniaWorkshopTest: public workshops and storage
	AXeniaWorldTest::MaybeStart(this);   // -XeniaWorldTest: swimming and exiting water
	AXeniaMatterTest::MaybeStart(this);   // -XeniaMatterTest: dig, support, fire, persist
	AXeniaMatterShots::MaybeStart(this);  // -XeniaMatterShots: the v0.22 visual check
	AXeniaArtTest::MaybeStart(this);   // -XeniaArtTest: the art pass (materials, grade, base parts; -XeniaShots for screenshots)
	AXeniaRespawnTest::MaybeStart(this);   // -XeniaRespawnTest: Sleeping Bag, respawn choice, starter ammo, raid alerts, gun feel, grounded pieces
	AXeniaRaidTest::MaybeStart(this);   // -XeniaRaidTest: the loot run, traps, parts, hit info, dark, updater runner   // -XeniaPlanetTest: planet, ocean, first-hour places
	XeniaTelemetry::SessionStart();
	XeniaTelemetry::MapReady(GetNetMode() == NM_Client ? FString(TEXT("server")) : (GM ? Xenia::ModeName(GM->Mode) : FString(TEXT("?"))));
	if (GM && GM->Mode == EXeniaMode::Menu)
	{
		XeniaUpdate::OnMenuReady(this);   // v0.8.1: the Updating / Reconnecting screen and the automatic rejoin carry on from here
		XeniaUpdate::StartCheck();   // automatic updates: a newer release on GitHub installs itself (the game keeps checking while it runs)
		SetupShowcase();
		OpenMenu(false);
		static bool bJoinTried = false;
		// -XeniaServerTest=email,name: sign in through a local dev accounts service, then JOIN XENIA, unattended
		FString ST;
		if (!bJoinTried && FParse::Value(FCommandLine::Get(), TEXT("XeniaServerTest="), ST, false))
		{
			bJoinTried = true;
			FString Email, Name; if (!ST.Split(TEXT(","), &Email, &Name)) Email = ST;
			FTimerHandle Th; TWeakObjectPtr<AXeniaPlayerController> Self(this);
			GetWorldTimerManager().SetTimer(Th, [Self, Email, Name]()
			{
				if (!Self.IsValid()) return;
				if (XeniaAccount::IsSignedIn()) { UE_LOG(LogTemp, Log, TEXT("XeniaServerTest already signed in as %s"), *XeniaAccount::Name()); Self->JoinServer(); return; }
				XeniaAccount::DevAutoSignIn(Email, Name, [Self](bool bOk)
				{
					UE_LOG(LogTemp, Log, TEXT("XeniaServerTest sign-in %s as %s (%s)"), bOk ? TEXT("ok") : TEXT("FAILED"), *XeniaAccount::Name(), *XeniaAccount::Status());
					if (bOk && Self.IsValid()) Self->JoinServer();
				});
			}, 3.f, false);
		}
	}
	else
	{
		SetInputMode(FInputModeGameOnly());
		SetShowMouseCursor(false);
	}
}

void AXeniaPlayerController::EndPlay(const EEndPlayReason::Type Reason)
{
	Xenia::TestFileLog(FString::Printf(TEXT("XeniaPC EndPlay reason=%d netmode=%d"), (int32)Reason, (int32)GetNetMode()));
	CloseMenu();
	UXeniaSave::FlushIfDirty(1000.f);
	Super::EndPlay(Reason);
}

void AXeniaPlayerController::AcknowledgePossession(APawn* P)
{
	Super::AcknowledgePossession(P);
	if (AXeniaCharacter* C = Cast<AXeniaCharacter>(P)) C->SendSavedLoadout();
}

void AXeniaPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	InputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &AXeniaPlayerController::TogglePause).bExecuteWhenPaused = true;
	InputComponent->BindKey(EKeys::Gamepad_Special_Right, IE_Pressed, this, &AXeniaPlayerController::TogglePause).bExecuteWhenPaused = true;
	InputComponent->BindKey(EKeys::Gamepad_Special_Left, IE_Pressed, this, &AXeniaPlayerController::ToggleMap);
	InputComponent->BindKey(EKeys::M, IE_Pressed, this, &AXeniaPlayerController::ToggleMap);
	InputComponent->BindKey(EKeys::Tab, IE_Pressed, this, &AXeniaPlayerController::ToggleInventory);   // v0.8: Tab = inventory (players list inside)
}

void AXeniaPlayerController::OpenMenu(bool bPause)
{
	if (!GEngine || !GEngine->GameViewport) return;
	CloseMenu();
	Menu = SNew(SXeniaMenu).Owner(this).bPause(bPause);
	MenuHost = SNew(SWeakWidget).PossiblyNullContent(Menu);
	GEngine->GameViewport->AddViewportWidgetContent(MenuHost.ToSharedRef(), 10);
	FInputModeUIOnly IM; IM.SetWidgetToFocus(Menu); IM.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(IM);
	SetShowMouseCursor(true);
}

void AXeniaPlayerController::CloseMenu()
{
	if (MenuHost.IsValid() && GEngine && GEngine->GameViewport) GEngine->GameViewport->RemoveViewportWidgetContent(MenuHost.ToSharedRef());
	MenuHost.Reset(); Menu.Reset();
}

void AXeniaPlayerController::TogglePause()
{
	if (CurrentMode() == EXeniaMode::Menu)
	{
		if (Menu.IsValid()) Menu->Back();
		return;
	}
	if (Menu.IsValid()) { ClosePause(); return; }
	if (bMapOpen) { bMapOpen = false; bWorldMap = false; return; }   // v0.23: Esc closes the map first
	OpenMenu(true);
	if (GetNetMode() == NM_Standalone) SetPause(true);
}

void AXeniaPlayerController::ClosePause()
{
	StationType = -1; StationActor = nullptr;
	CloseMenu();
	if (IsPaused()) SetPause(false);
	SetInputMode(FInputModeGameOnly());
	SetShowMouseCursor(false);
}

void AXeniaPlayerController::JoinServer()
{
	if (!XeniaAccount::IsSignedIn()) { OpenAccountScreen(); return; }
	XeniaUpdate::NoteJoinStarted();
	GJoinPath = 0;
	TWeakObjectPtr<AXeniaPlayerController> Self(this);
	XeniaAccount::GetTicket([Self](bool bOk, const FString& Ticket)
	{
		if (!Self.IsValid()) return;
		if (!bOk) { Self->OpenAccountScreen(); return; }
		FString A = Xenia::ServerAddress().TrimStartAndEnd();
		if (!A.Contains(TEXT(":"))) A += FString::Printf(TEXT(":%d"), Xenia::Port);
		UE_LOG(LogXeniaPC, Log, TEXT("XeniaJoin server %s (signed in)"), *A);   // the ticket itself is never logged
		UXeniaSave::SetServerSession(true);
		XeniaTelemetry::TravelStarted(); XeniaTelemetry::Event(TEXT("join"), {});
		Self->ClientTravel(A + TEXT("?XT=") + Ticket, TRAVEL_Absolute);
	});
}

void AXeniaPlayerController::OpenAccountScreen()
{
	if (!Menu.IsValid()) OpenMenu(CurrentMode() != EXeniaMode::Menu);
	if (Menu.IsValid()) Menu->Show(SXeniaMenu::EScreen::Account);
}
void AXeniaPlayerController::ToMainMenu(bool bKeepRejoin) { if (!bKeepRejoin && GetNetMode() == NM_Client) XeniaUpdate::NoteLeft();   // leaving on purpose: no automatic rejoin
	if (IsPaused()) SetPause(false); UGameplayStatics::OpenLevel(this, MapPath, true, TEXT("mode=menu")); }
void AXeniaPlayerController::QuitXenia() { UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false); }

// ---------------------------------------------------------------- showcase (main menu backdrop)

void AXeniaPlayerController::SetupShowcase()
{
	FHitResult H;
	FVector Ground(600, -200, 0);
	if (GetWorld()->LineTraceSingleByChannel(H, FVector(600, -200, 20000), FVector(600, -200, -20000), ECC_WorldStatic)) Ground = H.ImpactPoint;
	FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Preview = GetWorld()->SpawnActor<AXeniaCharacter>(AXeniaCharacter::StaticClass(), Ground + FVector(0, 0, 97), FRotator(0, 200, 0), SP);
	if (Preview)
	{
		Preview->SetReplicates(false);
		Preview->Loadout = UXeniaSave::Get()->Loadout;
		Preview->ApplyLook();
		Preview->SetPreviewPose();
	}
	ShowFocus = Ground + FVector(0, 0, 100);
	ShowCam = GetWorld()->SpawnActor<ACameraActor>(ShowFocus + FVector(-500, 0, 60), FRotator::ZeroRotator, SP);
	if (ShowCam) { ShowCam->GetCameraComponent()->SetFieldOfView(55.f); SetViewTarget(ShowCam); }
}

void AXeniaPlayerController::RefreshPreview()
{
	if (Preview) { Preview->Loadout = UXeniaSave::Get()->Loadout; Preview->ApplyLook(); Preview->SetPreviewPose(); }
	// changed from the pause menu mid-match: tell the server
	if (AXeniaCharacter* C = Cast<AXeniaCharacter>(GetPawn())) C->SendSavedLoadout();
}

void AXeniaPlayerController::TickShowcase(float Dt)
{
	if (!ShowCam) return;
	ShowT += Dt;
	// slow drift around the character; the character sits right of center, menu panels on the left
	const float A = FMath::DegreesToRadians(180.f + 25.f * FMath::Sin(ShowT * 0.15f));
	const float R = bPreviewClose ? 330.f : 560.f;
	const FVector Cam = ShowFocus + FVector(FMath::Cos(A) * R, FMath::Sin(A) * R, bPreviewClose ? 10.f : 70.f);
	const FVector Fwd = (ShowFocus - Cam).GetSafeNormal();
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Fwd).GetSafeNormal();
	const FVector Look = ShowFocus - Right * (bPreviewClose ? 95.f : 180.f) - FVector(0, 0, bPreviewClose ? 0.f : 30.f);
	const FVector Cur = ShowCam->GetActorLocation();
	ShowCam->SetActorLocation(FMath::VInterpTo(Cur, Cam, Dt, 2.5f));
	ShowCam->SetActorRotation(FMath::RInterpTo(ShowCam->GetActorRotation(), (Look - ShowCam->GetActorLocation()).Rotation(), Dt, 4.f));
}

// ---------------------------------------------------------------- map texture

void AXeniaPlayerController::ToggleMap()
{
	// v0.23 playtest: M opens and closes one map (the world map; the old basin map belonged to the baked landing).
	bMapOpen = !bMapOpen;
	bWorldMap = bMapOpen;
	if (bMapOpen && bWorldMap) GetWorldMapTexture();
}

UTexture2D* AXeniaPlayerController::GetWorldMapTexture()
{
	if (WorldMapTex) return WorldMapTex;
	if (WorldBuildRow < 0) { WorldPx.SetNumUninitialized(WorldMapRes * WorldMapRes); WorldBuildRow = 0; }
	return nullptr;
}

void AXeniaPlayerController::TickWorldMapBuild()
{
	if (WorldMapTex || WorldBuildRow < 0 || !GetWorld()) return;
	const AXeniaPlanet* Pl = AXeniaPlanet::Get(GetWorld());
	if (!Pl) return;
	const int32 N = WorldMapRes;
	const float Half = Xenia::WorldMapHalf, Step = 2.f * Half / (N - 1);
	const FVector L = FVector(0.55f, -0.45f, 0.7f).GetSafeNormal();
	const int32 R1 = FMath::Min(N, WorldBuildRow + 24);
	for (int32 r = WorldBuildRow; r < R1; ++r)
		for (int32 c = 0; c < N; ++c)
		{
			// rows run north (+X) to south, columns west (-Y) to east, like the local map
			const float X = Half - r * Step, Y = -Half + c * Step;
			const float Z = Pl->LandZ(X, Y), Sea = Pl->SeaZ(X, Y);
			FLinearColor Col;
			if (Z < Sea)
				Col = FMath::Lerp(FLinearColor(0.2f, 0.75f, 0.8f), FLinearColor(0.03f, 0.35f, 0.45f), FMath::Clamp((Sea - Z) / 2500.f, 0.f, 1.f));
			else
			{
				const FLinearColor P = XeniaWorld::Palette(X, Y);
				Col = (P.R + P.G + P.B) * 0.5f > 1.1f ? FLinearColor(0.92f, 0.93f, 0.95f) : FLinearColor(FMath::Min(1.f, P.R * 1.5f), FMath::Min(1.f, P.G * 1.5f), FMath::Min(1.f, P.B * 1.5f));
				const float E = Step;
				const float Gx = (Pl->LandZ(X + E, Y) - Pl->LandZ(X - E, Y)) / (2.f * E), Gy = (Pl->LandZ(X, Y + E) - Pl->LandZ(X, Y - E)) / (2.f * E);
				const float Shade = FMath::Clamp(FVector::DotProduct(FVector(-Gx, -Gy, 1.f).GetSafeNormal(), L), 0.f, 1.f);
				Col *= 0.45f + 0.8f * Shade;
				if (Z < Sea + 120.f) Col = FMath::Lerp(Col, FLinearColor(0.85f, 0.78f, 0.6f), 0.5f);   // beaches
			}
			if (FMath::Abs(X) < 15000.f && FMath::Abs(Y) < 15000.f) Col = FMath::Lerp(Col, FLinearColor(1.f, 0.85f, 0.5f), 0.35f);   // the landing basin
			Col.A = 1.f;
			WorldPx[r * N + c] = Col.ToFColor(true);
		}
	WorldBuildRow = R1;
	if (WorldBuildRow < N) return;
	WorldMapTex = UTexture2D::CreateTransient(N, N, PF_B8G8R8A8);
	WorldMapTex->SRGB = true;
	WorldMapTex->Filter = TF_Bilinear;
	FTexture2DMipMap& Mip = WorldMapTex->GetPlatformData()->Mips[0];
	void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
	FMemory::Memcpy(Data, WorldPx.GetData(), N * N * sizeof(FColor));
	Mip.BulkData.Unlock();
	WorldMapTex->UpdateResource();
	WorldPx.Empty();
	UE_LOG(LogTemp, Log, TEXT("XeniaMap world built %dx%d half_m=%.0f"), N, N, Half / 100.f);
}

UTexture2D* AXeniaPlayerController::GetMapTexture()
{
	if (MapTex) return MapTex;
	if (MapBuildRow < 0)
	{
		MapHgt.SetNumZeroed(MapRes * MapRes);
		MapBuildRow = 0;
	}
	return nullptr;   // still building; TickMapBuild finishes it
}

void AXeniaPlayerController::TickMapBuild()
{
	if (MapTex || MapBuildRow < 0 || !GetWorld()) return;
	const int32 N = MapRes;
	const float Half = Xenia::MapHalf, Step = 2.f * Half / (N - 1);
	FCollisionObjectQueryParams OQ(ECC_WorldStatic);
	const int32 Rows = 8;   // 96 * 8 traces a frame, ~12 frames to finish
	const int32 R1 = FMath::Min(N, MapBuildRow + Rows);
	for (int32 r = MapBuildRow; r < R1; ++r)
		for (int32 col = 0; col < N; ++col)
		{
			const float X = Half - r * Step, Y = -Half + col * Step;
			FHitResult H;
			float Z = 0.f;
			if (GetWorld()->LineTraceSingleByObjectType(H, FVector(X, Y, 30000), FVector(X, Y, -30000), OQ)) Z = H.ImpactPoint.Z;
			MapHgt[r * N + col] = Z;
		}
	MapBuildRow = R1;
	if (MapBuildRow < N) return;

	TArray<FColor> Px; Px.SetNumUninitialized(N * N);
	float Lo = 1e9f, Hi = -1e9f;
	for (float Z : MapHgt) { Lo = FMath::Min(Lo, Z); Hi = FMath::Max(Hi, Z); }
	const FVector L = FVector(0.55f, -0.45f, 0.7f).GetSafeNormal();
	auto At = [&](int32 r, int32 col) { return MapHgt[FMath::Clamp(r, 0, N - 1) * N + FMath::Clamp(col, 0, N - 1)]; };
	AXeniaPlanet* Planet = AXeniaPlanet::Get(GetWorld());
	for (int32 r = 0; r < N; ++r)
		for (int32 col = 0; col < N; ++col)
		{
			const float h = At(r, col);
			const float X = Half - r * Step, Y = -Half + col * Step;
			const float gx = (At(r - 1, col) - At(r + 1, col)) / (2 * Step);
			const float gy = (At(r, col + 1) - At(r, col - 1)) / (2 * Step);
			const FVector Nrm = FVector(-gx, -gy, 1.f).GetSafeNormal();
			const float Shade = FMath::Clamp(FVector::DotProduct(Nrm, L), 0.f, 1.f);
			const float T = FMath::Clamp((h - Lo) / FMath::Max(Hi - Lo, 1.f), 0.f, 1.f);
			FLinearColor Col = FLinearColor::LerpUsingHSV(FLinearColor(0.22f, 0.09f, 0.07f), FLinearColor(0.9f, 0.62f, 0.34f), FMath::Pow(T, 0.8f));
			const float Steep = FMath::SmoothStep(0.25f, 0.6f, (float)(1.0 - Nrm.Z));
			Col = FMath::Lerp(Col, FLinearColor(0.32f, 0.12f, 0.12f), Steep);
			if (Planet && Planet->SeaZ(X, Y) - h > 20.f)
				Col = FLinearColor::LerpUsingHSV(FLinearColor(0.05f, 0.18f, 0.28f), FLinearColor(0.12f, 0.4f, 0.52f), FMath::Clamp((Planet->SeaZ(X, Y) - h) / 600.f, 0.f, 1.f));
			Col *= 0.3f + 0.95f * Shade;
			Col = FLinearColor(Col.R * Col.R, Col.G * Col.G, Col.B * Col.B) * 1.25f;
			const int32 Band = FMath::FloorToInt(h / 250.f);
			if (Band != FMath::FloorToInt(At(r, col + 1) / 250.f) || Band != FMath::FloorToInt(At(r + 1, col) / 250.f)) Col *= 0.72f;
			const float E = FVector2D((col - N * 0.5f) / (N * 0.5f), (r - N * 0.5f) / (N * 0.5f)).Size();
			Col *= FMath::Lerp(1.f, 0.55f, FMath::SmoothStep(0.8f, 1.35f, E));
			Col.A = 1.f;
			Px[r * N + col] = Col.ToFColor(true);
		}
	MapTex = UTexture2D::CreateTransient(N, N, PF_B8G8R8A8);
	MapTex->SRGB = true;
	MapTex->Filter = TF_Bilinear;
	FTexture2DMipMap& Mip = MapTex->GetPlatformData()->Mips[0];
	void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
	FMemory::Memcpy(Data, Px.GetData(), N * N * sizeof(FColor));
	Mip.BulkData.Unlock();
	MapTex->UpdateResource();
	MapHgt.Empty();
	UE_LOG(LogTemp, Log, TEXT("XeniaMap built %dx%d"), N, N);
}

// ---------------------------------------------------------------- tick, autopilot and menu tour (automated verification)

void AXeniaPlayerController::PlayerTick(float Dt)
{
	Super::PlayerTick(Dt);
	if (!IsLocalController() || Xenia::IsServerProcess()) return;
	TickMapBuild();
	TickWorldMapBuild();
	if (MapBuildRow < 0 && GetWorld() && GetWorld()->GetTimeSeconds() > 1.5f) { MapHgt.SetNumZeroed(MapRes * MapRes); MapBuildRow = 0; }
	UXeniaSave::FlushIfDirty(Dt);
	if (GetNetMode() == NM_Client)
	{
		// the server tells us what version it runs and when it plans to restart (v0.8.1 hands-free updates)
		if (const AXeniaGameState* GS = GetWorld()->GetGameState<AXeniaGameState>()) XeniaUpdate::NoteServer(this, GS->ServerVersion, GS->RestartSecs);
	}
	if (ShowCam) TickShowcase(Dt);
	if (bAuto) TickAutopilot(Dt);
	if (bTour) TickMenuTour(Dt);
	// the base menu follows the economy (spends, crafts, production)
	if (Menu.IsValid() && Menu->Current() == SXeniaMenu::EScreen::Base)
	{
		AXeniaCharacter* C = Cast<AXeniaCharacter>(GetPawn());
		BaseMenuT -= Dt;
		if (C && (C->bBaseDirty || BaseMenuT <= 0.f)) { C->bBaseDirty = false; BaseMenuT = 2.f; Menu->Refresh(); }
	}
	// the inventory follows the server's copy of your items (re-lay out only when something changed)
	if (Menu.IsValid() && Menu->Current() == SXeniaMenu::EScreen::Inventory)
	{
		if (AXeniaCharacter* C = Cast<AXeniaCharacter>(GetPawn()))
		{
			uint32 H = HashCombine(GetTypeHash(C->HotSel), GetTypeHash(C->PackSlots));
			for (const FXeniaItem& It : C->Inv) H = HashCombine(H, HashCombine(GetTypeHash(It.Kind), HashCombine(GetTypeHash(It.Count), HashCombine(GetTypeHash(It.Uid), GetTypeHash(It.Attach + It.Gun.Rarity * 8)))));
			for (const FXeniaItem& It : C->Stash) H = HashCombine(H, HashCombine(GetTypeHash(It.Uid), GetTypeHash(It.Count)));
			for (int32 a : C->Pouch) H = HashCombine(H, GetTypeHash(a));
			if (const AXeniaBag* Bg = Cast<AXeniaBag>(StationActor.Get())) for (const FXeniaItem& It : Bg->Items) H = HashCombine(H, HashCombine(GetTypeHash(It.Uid), GetTypeHash(It.Count)));
			H = HashCombine(H, GetTypeHash(StationType));
			// v0.10 stations close when you walk away, get hurt, or the capsule is gone
			if (StationType >= 0)
			{
				AActor* SA = StationActor.Get();
				const bool bGone = !SA || SA->IsPendingKillPending();
				const bool bFar = SA && FVector::Dist(SA->GetActorLocation(), C->GetActorLocation()) > (StationType == 101 ? 1200.f : 480.f);   // v0.11 rocket pads are big
				const bool bHurt = C->LastHurtT > StationOpenedT;
				if (bGone || bFar || bHurt || C->bDead)
				{
					UE_LOG(LogTemp, Log, TEXT("XeniaStation close gone=%d far=%d hurt=%d"), bGone, bFar, bHurt);
					StationType = -1; StationActor = nullptr;
					ClosePause();
					if (bHurt) { C->BaseMsg = TEXT("Took damage: station closed"); C->bBaseMsgOk = false; C->BaseMsgT = 2.5f; }
					return;
				}
			}
			if (FSlateApplication::IsInitialized() && FSlateApplication::Get().IsDragDropping()) return;   // never re-lay out under a drag
			for (int32 t = 0; t < 4; ++t) H = HashCombine(H, GetTypeHash(C->Bank[t] + C->Carry[t]));
			H = HashCombine(H, GetTypeHash(C->Blueprint.Num()));
			InvMenuT -= Dt;
			if (H != InvSeen || InvMenuT <= 0.f) { InvSeen = H; InvMenuT = 3.f; Menu->Refresh(); }
		}
	}
}

void AXeniaPlayerController::ToggleInventory()
{
	if (CurrentMode() == EXeniaMode::Menu) return;
	if (Menu.IsValid()) { if (Menu->Current() == SXeniaMenu::EScreen::Inventory) ClosePause(); return; }
	OpenInventory();
}

void AXeniaPlayerController::OpenInventory()
{
	if (Menu.IsValid()) return;
	if (AXeniaCharacter* C = Cast<AXeniaCharacter>(GetPawn())) { C->SetFiring(false); C->SetBeam(false); C->bBuild = false; }
	OpenMenu(true);
	StationType = -1; StationActor = nullptr;
	if (Menu.IsValid()) Menu->Show(SXeniaMenu::EScreen::Inventory);
	InvSeen = 0; InvMenuT = 0.f;
}

void AXeniaPlayerController::OpenStation(int32 Type, AActor* What)
{
	if (Menu.IsValid() || !What) return;
	OpenInventory();
	StationType = Type; StationActor = What; StationOpenedT = GetWorld()->GetTimeSeconds();
	if (Menu.IsValid()) Menu->Refresh();
	UE_LOG(LogTemp, Log, TEXT("XeniaStation open type=%d actor=%s"), Type, *What->GetName());
}

void AXeniaPlayerController::OpenBaseMenu()
{
	if (Menu.IsValid()) return;
	if (AXeniaCharacter* C = Cast<AXeniaCharacter>(GetPawn())) { C->SetFiring(false); C->SetBeam(false); C->bBuild = false; C->bBaseDirty = false; }
	OpenMenu(true);
	if (Menu.IsValid()) Menu->Show(SXeniaMenu::EScreen::Base);
	BaseMenuT = 2.f;
}

void AXeniaPlayerController::TickMenuTour(float Dt)
{
	if (!Menu.IsValid()) return;
	TourT -= Dt;
	if (TourT > 0.f) return;
	TourT = 3.f;
	const SXeniaMenu::EScreen Order[] = { SXeniaMenu::EScreen::Main, SXeniaMenu::EScreen::Loadout, SXeniaMenu::EScreen::Character, SXeniaMenu::EScreen::Map, SXeniaMenu::EScreen::Main };
	if (TourStep < UE_ARRAY_COUNT(Order))
	{
		Menu->Show(Order[TourStep]);
		UE_LOG(LogXeniaPC, Log, TEXT("XeniaMenuTour step=%d screen=%d"), TourStep, (int32)Order[TourStep]);
		++TourStep;
	}
}

void AXeniaPlayerController::TickAutopilot(float Dt)
{
	AXeniaCharacter* P = Cast<AXeniaCharacter>(GetPawn());
	AutoT += Dt;
	AutoLogT -= Dt;
	int32 Others = 0, Rattlers = 0;
	for (TActorIterator<AXeniaCharacter> It(GetWorld()); It; ++It) if (*It != P) ++Others;
	for (TActorIterator<AXeniaRattler> It(GetWorld()); It; ++It) ++Rattlers;
	if (AutoLogT <= 0.f)
	{
		AutoLogT = 1.f;
		const TCHAR* RoleStr = GetNetMode() == NM_Client ? TEXT("client") : (GetNetMode() == NM_ListenServer ? TEXT("server") : TEXT("standalone"));
		UE_LOG(LogXeniaPC, Log, TEXT("XeniaAuto t=%.0f role=%s mode=%s hp=%.0f ore=%d kills=%d deaths=%d others=%d rattlers=%d fps=%.0f"), AutoT, RoleStr,
			*Xenia::ModeName(CurrentMode()), P ? P->Health : -1.f, P ? P->Ore : -1, P ? P->Kills : -1, P ? P->Deaths : -1, Others, Rattlers, 1.f / FMath::Max(Dt, 0.0001f));
	}
	if (!P || P->bDead) return;
	// pick a target: the nearest Rattler, else the nearest ore
	AActor* Target = nullptr; float BD = 1e12f; bool bEnemy = false;
	for (TActorIterator<AXeniaRattler> It(GetWorld()); It; ++It)
	{ const float D = FVector::DistSquared(It->GetActorLocation(), P->GetActorLocation()); if (D < BD && D < 4000.f * 4000.f) { BD = D; Target = *It; bEnemy = true; } }
	if (!Target)
		for (TActorIterator<AXeniaOreNode> It(GetWorld()); It; ++It)
		{ const float D = FVector::DistSquared(It->GetActorLocation(), P->GetActorLocation()); if (D < BD) { BD = D; Target = *It; } }
	P->SetFiring(false); P->SetBeam(false);
	if (!Target) return;
	const FVector T = Target->GetActorLocation() + FVector(0, 0, bEnemy ? 30.f : 60.f);
	SetControlRotation((T - P->Cam->GetComponentLocation()).Rotation());
	const float Dist = FMath::Sqrt(BD);
	if (Dist > (bEnemy ? 1200.f : 700.f)) P->AddMovementInput((T - P->GetActorLocation()).GetSafeNormal2D(), 1.f);
	if (bEnemy) P->SetFiring(Dist < 3500.f); else if (Dist < 1500.f) P->SetBeam(true);
}

// ---------------------------------------------------------------- v0.23 playtest helpers (Development only)
void AXeniaPlayerController::XWarp(const FString& Where)
{
#if !UE_BUILD_SHIPPING
	APawn* Pw = GetPawn();
	UWorld* W = GetWorld();
	if (!Pw || !W || GetNetMode() == NM_Client) { ClientMessage(TEXT("XWarp: solo or listen only")); return; }
	FVector To = FVector::ZeroVector; bool bOk = false;
	const FString K = Where.ToLower();
	TArray<FString> Parts; K.ParseIntoArrayWS(Parts);
	if (Parts.Num() == 2 && Parts[0].IsNumeric() && Parts[1].IsNumeric()) { To = FVector(FCString::Atof(*Parts[0]) * 100.f, FCString::Atof(*Parts[1]) * 100.f, 0.f); bOk = true; }
	else if (K == TEXT("landing")) bOk = true;
	if (!bOk)
		for (TActorIterator<AXeniaSite> It(W); It; ++It)
			if (FString(AXeniaSite::KindName(It->Kind)).ToLower().Contains(K)) { To = It->GetActorLocation(); bOk = true; break; }
	if (!bOk)
		for (int32 i = 0; i < Xenia::NumRegions; ++i)
			if (FString(Xenia::Region(i).Name).ToLower().Contains(K)) { To = FVector(Xenia::Region(i).Center.X, Xenia::Region(i).Center.Y, 0.f); bOk = true; break; }
	if (!bOk)
	{
		float Best = 1e18f;
		for (TActorIterator<AActor> It(W); It; ++It)
			if (*It != Pw && It->GetClass()->GetName().ToLower().Contains(K))
			{
				const float D = FVector::DistSquared(It->GetActorLocation(), Pw->GetActorLocation());
				if (D < Best) { Best = D; To = It->GetActorLocation() + FVector(300.f, 0.f, 0.f); bOk = true; }
			}
	}
	if (!bOk) { ClientMessage(FString::Printf(TEXT("XWarp: nothing called %s"), *Where)); return; }
	float Z = To.Z;
	if (const AXeniaVoxelField* V = AXeniaVoxelField::Get(W)) if (V->IsReady()) Z = FMath::Max(Z, V->SurfaceZ(To.X, To.Y));
	FHitResult H;
	if (W->LineTraceSingleByChannel(H, FVector(To.X, To.Y, Z + 60000.f), FVector(To.X, To.Y, Z - 60000.f), ECC_Visibility, FCollisionQueryParams(NAME_None, false, Pw)))
		Z = H.ImpactPoint.Z;
	const FVector Dest(To.X, To.Y, Z + 150.f);
	{ AXeniaVoxelField::FPlayerGround PlayerGround;
	if (AXeniaVoxelField* V = AXeniaVoxelField::Get(W)) V->EnsureLoadedAround(Dest, 4000.f); }
	Pw->TeleportTo(Dest, Pw->GetActorRotation());
	SetControlRotation(FRotator(-8.f, GetControlRotation().Yaw, 0.f));   // level the view after a warp
	UE_LOG(LogTemp, Log, TEXT("XeniaWarp %s -> %s"), *Where, *Dest.ToCompactString());
	ClientMessage(FString::Printf(TEXT("Warped to %s (%.0f, %.0f m)"), *Where, Dest.X / 100.f, Dest.Y / 100.f));
#endif
}

void AXeniaPlayerController::XDark(float V)
{
#if !UE_BUILD_SHIPPING
	XeniaCaves::ForceDark = V;
#endif
}

void AXeniaPlayerController::XGod(int32 On)
{
#if !UE_BUILD_SHIPPING
	bXGod = On != 0;
	if (APawn* Pw = GetPawn()) Pw->SetCanBeDamaged(!bXGod);
#endif
}

void AXeniaPlayerController::XKill()
{
#if !UE_BUILD_SHIPPING
	if (APawn* Pw = GetPawn()) { Pw->SetCanBeDamaged(true); UGameplayStatics::ApplyDamage(Pw, 100000.f, this, Pw, nullptr); }
#endif
}

void AXeniaPlayerController::XWeather(const FString& What)
{
#if !UE_BUILD_SHIPPING
	UWorld* W = GetWorld();
	if (!W || GetNetMode() == NM_Client) { ClientMessage(TEXT("XWeather: solo or listen only")); return; }
	FString S = What;
	S.TrimStartAndEndInline();
	S.ToLowerInline();
	if (S.StartsWith(TEXT("auto")) || S.StartsWith(TEXT("clearforce")) || S == TEXT("off")) { XeniaWeather::ClearForce(W); ClientMessage(TEXT("XWeather: auto")); return; }
	if (S.StartsWith(TEXT("storm"))) { XeniaWeather::Force(W, EXeniaSky::Storm); ClientMessage(TEXT("XWeather: storm")); return; }
	if (S.StartsWith(TEXT("rain"))) { XeniaWeather::Force(W, EXeniaSky::Rain); ClientMessage(TEXT("XWeather: rain")); return; }
	XeniaWeather::Force(W, EXeniaSky::Clear, 0.f); ClientMessage(TEXT("XWeather: clear"));
#endif
}
