#include "XeniaPlayerController.h"
#include "XeniaRange.h"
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
#include "SocketSubsystem.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/PlatformProcess.h"
#include "IPAddress.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Misc/CommandLine.h"
#include "XeniaCave.h"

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

FString AXeniaPlayerController::JoinTarget;

// plain-English join errors: what went wrong and what to try
static void OnNetFail(UWorld* W, UNetDriver* D, ENetworkFailure::Type T, const FString& Err)
{
	const FString Who = AXeniaPlayerController::JoinTarget.IsEmpty() ? FString(TEXT("the host")) : AXeniaPlayerController::JoinTarget;
	FString M;
	switch (T)
	{
	case ENetworkFailure::ConnectionTimeout:
		M = FString::Printf(TEXT("No answer from %s. Check: 1) your friend clicked HOST CO-OP and is in the game, 2) the address is exactly what their Invite screen shows, 3) on their PC, Invite Friend > ALLOW XENIA (firewall), 4) not on the same Wi-Fi? Use JOIN THE XENIA SERVER on the main menu instead. If that is the one failing, the server may be restarting: try again in a minute."), *Who); break;
	case ENetworkFailure::OutdatedClient: case ENetworkFailure::OutdatedServer:
		M = TEXT("Different Xenia versions. Both of you need the same download (check the version at the bottom of the main menu)."); break;
	case ENetworkFailure::PendingConnectionFailure:
		M = FString::Printf(TEXT("%s turned the connection down (%s). Make sure they're hosting (HOST CO-OP), not playing solo."), *Who, *Err); break;
	case ENetworkFailure::ConnectionLost: case ENetworkFailure::FailureReceived:
		M = FString::Printf(TEXT("Lost the connection to %s. If they closed the game or their internet dropped, just join again."), *Who); break;
	default:
		M = FString::Printf(TEXT("Connection problem with %s: %s"), *Who, *Err);
	}
	UXeniaSave::PendingNotice() = M;
	UE_LOG(LogTemp, Warning, TEXT("XeniaNetFail type=%d %s"), (int32)T, *M);
}
static void OnTravelFail(UWorld* W, ETravelFailure::Type T, const FString& Err)
{
	UXeniaSave::PendingNotice() = FString::Printf(TEXT("Couldn't join %s: %s. Check the address and that your friend is hosting."), *AXeniaPlayerController::JoinTarget, *Err);
	UE_LOG(LogTemp, Warning, TEXT("XeniaTravelFail type=%d %s"), (int32)T, *Err);
}

void AXeniaPlayerController::BeginPlay()
{
	Super::BeginPlay();
	if (!IsLocalController()) return;
	if (Xenia::IsServerProcess()) return;   // the headless server has no screen, menu or settings
	{ static bool bVol = false; if (!bVol) { bVol = true; XeniaSettings::ApplyStartup(); XeniaAccount::Load(); } }
	XeniaCaves::SpawnDecor(GetWorld());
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
	if (GetNetMode() != NM_Client) UXeniaSave::SetServerSession(false);   // back on this PC (menu, solo, hosting)
	AXeniaV06Test::MaybeStart(this);   // -XeniaV06Test: automated ADS / ammo / settings checks
	if (GM && GM->Mode == EXeniaMode::Menu)
	{
		SetupShowcase();
		OpenMenu(false);
		// -XeniaJoinTest=1.2.3.4: join from the menu once, unattended (error-message check)
		static bool bJoinTried = false;
		FString JT;
		if (!bJoinTried && FParse::Value(FCommandLine::Get(), TEXT("XeniaJoinTest="), JT))
		{
			bJoinTried = true;
			FTimerHandle Th; TWeakObjectPtr<AXeniaPlayerController> Self(this);
			GetWorldTimerManager().SetTimer(Th, [Self, JT]() { if (Self.IsValid()) { UE_LOG(LogTemp, Log, TEXT("XeniaJoinTest joining %s"), *JT); Self->Join(JT); } }, 3.f, false);
		}
		// -XeniaServerTest=email,name: sign in through a local dev accounts service, then JOIN XENIA SERVER, unattended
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
	InputComponent->BindKey(EKeys::Tab, IE_Pressed, this, &AXeniaPlayerController::ScoresDown);
	InputComponent->BindKey(EKeys::Tab, IE_Released, this, &AXeniaPlayerController::ScoresUp);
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
	OpenMenu(true);
	if (GetNetMode() == NM_Standalone) SetPause(true);
}

void AXeniaPlayerController::ClosePause()
{
	CloseMenu();
	if (IsPaused()) SetPause(false);
	SetInputMode(FInputModeGameOnly());
	SetShowMouseCursor(false);
}

void AXeniaPlayerController::PlaySolo() { UGameplayStatics::OpenLevel(this, MapPath, true, TEXT("mode=solo")); }
void AXeniaPlayerController::PlayRange() { if (IsPaused()) SetPause(false); UGameplayStatics::OpenLevel(this, MapPath, true, TEXT("mode=solo?range=1")); }
void AXeniaPlayerController::PlayDuelBot() { UGameplayStatics::OpenLevel(this, MapPath, true, TEXT("mode=duel")); }
void AXeniaPlayerController::HostCoop() { UGameplayStatics::OpenLevel(this, MapPath, true, TEXT("listen?mode=coop")); }
void AXeniaPlayerController::JoinServer()
{
	if (!XeniaAccount::IsSignedIn()) { OpenAccountScreen(); return; }
	TWeakObjectPtr<AXeniaPlayerController> Self(this);
	XeniaAccount::GetTicket([Self](bool bOk, const FString& Ticket)
	{
		if (!Self.IsValid()) return;
		if (!bOk) { Self->OpenAccountScreen(); return; }
		FString A = Xenia::ServerAddress().TrimStartAndEnd();
		if (!A.Contains(TEXT(":"))) A += FString::Printf(TEXT(":%d"), Xenia::Port);
		JoinTarget = TEXT("the Xenia server");
		UE_LOG(LogXeniaPC, Log, TEXT("XeniaJoin server %s (signed in)"), *A);   // the ticket itself is never logged
		UXeniaSave::SetServerSession(true);
		Self->ClientTravel(A + TEXT("?XT=") + Ticket, TRAVEL_Absolute);
	});
}

void AXeniaPlayerController::OpenAccountScreen()
{
	if (!Menu.IsValid()) OpenMenu(CurrentMode() != EXeniaMode::Menu);
	if (Menu.IsValid()) Menu->Show(SXeniaMenu::EScreen::Account);
}
void AXeniaPlayerController::HostDuel() { UGameplayStatics::OpenLevel(this, MapPath, true, TEXT("listen?mode=duel")); }
void AXeniaPlayerController::ToMainMenu() { if (IsPaused()) SetPause(false); UGameplayStatics::OpenLevel(this, MapPath, true, TEXT("mode=menu")); }
void AXeniaPlayerController::QuitXenia() { UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false); }

void AXeniaPlayerController::Join(const FString& Address)
{
	FString A = Address.TrimStartAndEnd();
	if (A.IsEmpty()) return;
	// people paste the whole invite line: pull the first address-looking word out of it
	{
		TArray<FString> Words; A.ParseIntoArrayWS(Words);
		for (FString Wd : Words)
		{
			Wd = Wd.TrimChar(TEXT('(')).TrimChar(TEXT(')')).TrimChar(TEXT(',')).TrimChar(TEXT('.'));
			int32 Dots = 0; for (TCHAR Ch : Wd) Dots += Ch == TEXT('.');
			if (Dots == 3 && Wd.Len() >= 7 && FChar::IsDigit(Wd[0])) { A = Wd; break; }
		}
	}
	if (!A.Contains(TEXT(":"))) A += FString::Printf(TEXT(":%d"), Xenia::Port);
	JoinTarget = A;
	UXeniaSave::Get()->LastJoin = Address.TrimStartAndEnd();
	UXeniaSave::Store();
	UE_LOG(LogXeniaPC, Log, TEXT("XeniaJoin %s"), *A);
	ClientTravel(A, TRAVEL_Absolute);
}

FString AXeniaPlayerController::LocalAddress() const
{
	ISocketSubsystem* SS = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	if (!SS) return TEXT("unknown");
	bool bCanBind = false;
	TSharedRef<FInternetAddr> Addr = SS->GetLocalHostAddr(*GLog, bCanBind);
	return Addr->IsValid() ? FString::Printf(TEXT("%s:%d"), *Addr->ToString(false), Xenia::Port) : TEXT("unknown");
}

static double GFwFixAt = 0.0, GFwCheckedAt = 0.0;
int32 AXeniaPlayerController::FirewallState(bool bRecheck)
{
	static int32 State = -1;
#if PLATFORM_WINDOWS
	const double Now = FPlatformTime::Seconds();
	// after ALLOW XENIA, look again every few seconds for a minute and a half (until the UAC prompt is answered)
	if (State != 1 && GFwFixAt > 0.0 && Now - GFwFixAt < 90.0 && Now - GFwCheckedAt > 3.0) bRecheck = true;
	if (State < 0 || bRecheck)
	{
		GFwCheckedAt = Now;
		int32 Code = -1; FString Out, Err;
		FPlatformProcess::ExecProcess(TEXT("netsh.exe"), TEXT("advfirewall firewall show rule name=\"Xenia game\""), &Code, &Out, &Err);
		State = (Code == 0 && Out.Contains(TEXT("Xenia game"))) ? 1 : 0;
	}
#else
	State = 1;
#endif
	return State;
}

void AXeniaPlayerController::FixFirewall()
{
#if PLATFORM_WINDOWS
	// a small batch file with this exe's path, run elevated: Windows shows its own "allow changes?" prompt
	const FString Exe = FPaths::ConvertRelativePathToFull(FPlatformProcess::ExecutablePath());
	const FString Bat = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("allow-xenia-firewall.bat"));
	const FString Body = FString::Printf(TEXT("@echo off\r\nnetsh advfirewall firewall delete rule name=\"Xenia game\" >nul 2>&1\r\nnetsh advfirewall firewall add rule name=\"Xenia game\" dir=in action=allow program=\"%s\" enable=yes profile=any\r\nnetsh advfirewall firewall add rule name=\"Xenia game\" dir=in action=allow protocol=UDP localport=%d enable=yes profile=any\r\n"), *Exe, Xenia::Port);
	FFileHelper::SaveStringToFile(Body, *Bat);
	const FString Args = FString::Printf(TEXT("-NoProfile -WindowStyle Hidden -Command \"Start-Process -FilePath '%s' -Verb RunAs -WindowStyle Hidden\""), *Bat);
	FProcHandle H = FPlatformProcess::CreateProc(TEXT("powershell.exe"), *Args, true, true, true, nullptr, 0, nullptr, nullptr);
	FPlatformProcess::CloseProc(H);
	GFwFixAt = FPlatformTime::Seconds();
	UE_LOG(LogTemp, Log, TEXT("XeniaFirewall fix requested exe=%s"), *Exe);
#endif
}

const FString& AXeniaPlayerController::PublicAddress()
{
	if (!bIPRequested)
	{
		bIPRequested = true;
		PublicIP = TEXT("looking up...");
		TWeakObjectPtr<AXeniaPlayerController> Self(this);
		TSharedRef<IHttpRequest, ESPMode::ThreadSafe> R = FHttpModule::Get().CreateRequest();
		R->SetURL(TEXT("https://api.ipify.org"));
		R->SetVerb(TEXT("GET"));
		R->OnProcessRequestComplete().BindLambda([Self](FHttpRequestPtr, FHttpResponsePtr Resp, bool bOk)
		{
			if (!Self.IsValid()) return;
			Self->PublicIP = (bOk && Resp.IsValid() && Resp->GetResponseCode() == 200)
				? FString::Printf(TEXT("%s:%d"), *Resp->GetContentAsString().TrimStartAndEnd(), Xenia::Port) : TEXT("unavailable");
		});
		R->ProcessRequest();
	}
	return PublicIP;
}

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

UTexture2D* AXeniaPlayerController::GetMapTexture()
{
	if (MapTex) return MapTex;
	const int32 N = 192;
	const float Half = Xenia::MapHalf, Step = 2.f * Half / (N - 1);
	TArray<float> Hgt; Hgt.SetNumZeroed(N * N);
	FCollisionObjectQueryParams OQ(ECC_WorldStatic);
	float Lo = 1e9f, Hi = -1e9f;
	for (int32 r = 0; r < N; ++r)
		for (int32 c = 0; c < N; ++c)
		{
			const float X = Half - r * Step, Y = -Half + c * Step;
			FHitResult H;
			float Z = 0.f;
			if (GetWorld()->LineTraceSingleByObjectType(H, FVector(X, Y, 30000), FVector(X, Y, -30000), OQ)) Z = H.ImpactPoint.Z;
			Hgt[r * N + c] = Z; Lo = FMath::Min(Lo, Z); Hi = FMath::Max(Hi, Z);
		}
	TArray<FColor> Px; Px.SetNumUninitialized(N * N);
	const FVector L = FVector(0.55f, -0.45f, 0.7f).GetSafeNormal();
	auto At = [&](int32 r, int32 c) { return Hgt[FMath::Clamp(r, 0, N - 1) * N + FMath::Clamp(c, 0, N - 1)]; };
	for (int32 r = 0; r < N; ++r)
		for (int32 c = 0; c < N; ++c)
		{
			const float h = At(r, c);
			const float gx = (At(r - 1, c) - At(r + 1, c)) / (2 * Step);   // +X is up the image
			const float gy = (At(r, c + 1) - At(r, c - 1)) / (2 * Step);
			const FVector Nrm = FVector(-gx, -gy, 1.f).GetSafeNormal();
			const float Shade = FMath::Clamp(FVector::DotProduct(Nrm, L), 0.f, 1.f);
			const float T = FMath::Clamp((h - Lo) / FMath::Max(Hi - Lo, 1.f), 0.f, 1.f);
			FLinearColor Col = FLinearColor::LerpUsingHSV(FLinearColor(0.22f, 0.09f, 0.07f), FLinearColor(0.9f, 0.62f, 0.34f), FMath::Pow(T, 0.8f));
			const float Steep = FMath::SmoothStep(0.25f, 0.6f, (float)(1.0 - Nrm.Z));
			Col = FMath::Lerp(Col, FLinearColor(0.32f, 0.12f, 0.12f), Steep);
			Col *= 0.3f + 0.95f * Shade;
			Col = FLinearColor(Col.R * Col.R, Col.G * Col.G, Col.B * Col.B) * 1.25f;   // more contrast once sRGB-encoded
			// contour lines every 250 units
			const int32 Band = FMath::FloorToInt(h / 250.f);
			if (Band != FMath::FloorToInt(At(r, c + 1) / 250.f) || Band != FMath::FloorToInt(At(r + 1, c) / 250.f)) Col *= 0.72f;
			// soft vignette toward the map edge
			const float E = FVector2D((c - N * 0.5f) / (N * 0.5f), (r - N * 0.5f) / (N * 0.5f)).Size();
			Col *= FMath::Lerp(1.f, 0.55f, FMath::SmoothStep(0.8f, 1.35f, E));
			Col.A = 1.f;
			Px[r * N + c] = Col.ToFColor(true);
		}
	MapTex = UTexture2D::CreateTransient(N, N, PF_B8G8R8A8);
	MapTex->SRGB = true;
	MapTex->Filter = TF_Bilinear;
	FTexture2DMipMap& Mip = MapTex->GetPlatformData()->Mips[0];
	void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
	FMemory::Memcpy(Data, Px.GetData(), N * N * sizeof(FColor));
	Mip.BulkData.Unlock();
	MapTex->UpdateResource();
	return MapTex;
}

// ---------------------------------------------------------------- tick, autopilot and menu tour (automated verification)

void AXeniaPlayerController::PlayerTick(float Dt)
{
	Super::PlayerTick(Dt);
	if (!IsLocalController() || Xenia::IsServerProcess()) return;
	UXeniaSave::FlushIfDirty(Dt);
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
	const SXeniaMenu::EScreen Order[] = { SXeniaMenu::EScreen::Main, SXeniaMenu::EScreen::Invite, SXeniaMenu::EScreen::Duel, SXeniaMenu::EScreen::Loadout, SXeniaMenu::EScreen::Character, SXeniaMenu::EScreen::Map, SXeniaMenu::EScreen::Main };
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
		const TCHAR* RoleStr = GetNetMode() == NM_Client ? TEXT("client") : (GetNetMode() == NM_ListenServer ? TEXT("host") : TEXT("standalone"));
		UE_LOG(LogXeniaPC, Log, TEXT("XeniaAuto t=%.0f role=%s mode=%s hp=%.0f ore=%d kills=%d deaths=%d others=%d rattlers=%d fps=%.0f"), AutoT, RoleStr,
			*Xenia::ModeName(CurrentMode()), P ? P->Health : -1.f, P ? P->Ore : -1, P ? P->Kills : -1, P ? P->Deaths : -1, Others, Rattlers, 1.f / FMath::Max(Dt, 0.0001f));
	}
	if (!P || P->bDead) return;
	// pick a target: the other player in a duel, else the nearest Rattler, else the nearest ore
	AActor* Target = nullptr; float BD = 1e12f; bool bEnemy = false;
	if (CurrentMode() == EXeniaMode::Duel)
	{
		for (TActorIterator<AXeniaCharacter> It(GetWorld()); It; ++It)
			if (*It != P && !It->bDead) { const float D = FVector::DistSquared(It->GetActorLocation(), P->GetActorLocation()); if (D < BD) { BD = D; Target = *It; bEnemy = true; } }
	}
	else
	{
		for (TActorIterator<AXeniaRattler> It(GetWorld()); It; ++It)
		{ const float D = FVector::DistSquared(It->GetActorLocation(), P->GetActorLocation()); if (D < BD && D < 4000.f * 4000.f) { BD = D; Target = *It; bEnemy = true; } }
		if (!Target)
			for (TActorIterator<AXeniaOreNode> It(GetWorld()); It; ++It)
			{ const float D = FVector::DistSquared(It->GetActorLocation(), P->GetActorLocation()); if (D < BD) { BD = D; Target = *It; } }
	}
	P->SetFiring(false); P->SetBeam(false);
	if (!Target) return;
	const FVector T = Target->GetActorLocation() + FVector(0, 0, bEnemy ? 30.f : 60.f);
	SetControlRotation((T - P->Cam->GetComponentLocation()).Rotation());
	const float Dist = FMath::Sqrt(BD);
	if (Dist > (bEnemy ? 1200.f : 700.f)) P->AddMovementInput((T - P->GetActorLocation()).GetSafeNormal2D(), 1.f);
	if (bEnemy) P->SetFiring(Dist < 3500.f); else if (Dist < 1500.f) P->SetBeam(true);
}
