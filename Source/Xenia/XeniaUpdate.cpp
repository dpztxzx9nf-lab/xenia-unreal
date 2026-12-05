#include "XeniaUpdate.h"
#include "XeniaTypes.h"
#include "XeniaTelemetry.h"
#include "XeniaAccount.h"
#include "XeniaFeel.h"
#include "XeniaSave.h"
#include "XeniaPlayerController.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformMisc.h"
#include "Widgets/SWeakWidget.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Styling/CoreStyle.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaUpdate, Log, All);

namespace
{
	using XeniaUpdate::EState;
	const TCHAR* UpdDefaultFeed = TEXT("https://api.github.com/repos/dpztxzx9nf-lab/xenia-unreal/releases/latest");
	// a release is only ever installed from the official repo's download links
	const TCHAR* UpdOfficialPrefix = TEXT("https://github.com/dpztxzx9nf-lab/xenia-unreal/releases/download/");
	const double UpdMaxApplyAttempts = 2;       // per release: a build that doesn't take (or lies about its version) must not loop forever
	const double RejoinGiveUpSeconds = 900.0;   // 15 minutes of reconnecting, then the menu says so

	enum class EOverlay : uint8 { None, Updating, Reconnecting };

	struct FUpd
	{
		EState State = EState::Idle;
		FString Tag, Zip, Sha, Why;
		// session
		bool bInServer = false, bLost = false, bServerNewer = false, bWantRejoin = false, bCancelled = false;
		bool bRejoinParam = false, bRejoinParamUsed = false, bVersionWait = false, bJoining = false, bGaveUp = false;
		int32 RestartSecs = -1;
		bool bRestartSeen = false, bLeaving = false;
		// update
		bool bApplyRequested = false, bApplied = false;
		FProcHandle PrefetchProc;
		double LastCheck = -1e9, BackoffUntil = 0.0, ApplyAsked = 0.0;
		// reconnect
		int32 RejoinAttempt = 0;
		double NextRejoinAt = -1.0, RejoinStarted = 0.0;
		TWeakObjectPtr<AXeniaPlayerController> PC;
		// overlay
		EOverlay Overlay = EOverlay::None;
		TSharedPtr<SWidget> OverlayWidget;
		TSharedPtr<SWidget> OverlayHost;
		FTSTicker::FDelegateHandle Ticker;
		bool bInit = false;
	};
	FUpd UpdState;

	bool UpdDisabled()
	{
		const TCHAR* Cmd = FCommandLine::Get();
		if (Xenia::IsServerProcess() || FParse::Param(Cmd, TEXT("XeniaNoUpdate"))) return true;
#if WITH_EDITOR || !UE_BUILD_SHIPPING
		if (FParse::Param(Cmd, TEXT("XeniaUpdateTest"))) return false;
#endif
		// any automated run (-XeniaDemo, -XeniaGunTest, -XeniaServerTest=..., ...) stays on the build it was started with
		FString C(Cmd);
		for (const TCHAR* T : { TEXT("-XeniaDemo"), TEXT("Test"), TEXT("-XeniaAuto"), TEXT("-XeniaMenuTour"), TEXT("Verify"), TEXT("-XeniaGunNet"), TEXT("Shots"), TEXT("-XeniaPerfTour"), TEXT("-XeniaProfile=") })
			if (C.Contains(T)) return true;
#if WITH_EDITOR || !UE_BUILD_SHIPPING
		return true;   // only packaged Shipping builds update themselves (dev builds opt in with -XeniaUpdateTest)
#else
		return false;
#endif
	}

	double Now() { return FPlatformTime::Seconds(); }

	// "playing" = in the server world, or in some other world (the test range): not on the menu, so an update waits for its moment
	bool Playing()
	{
		if (UpdState.bInServer) return true;
		const AXeniaPlayerController* PC = UpdState.PC.Get();
		return PC && PC->GetWorld() && PC->CurrentMode() != EXeniaMode::Menu;
	}


	FString SavedDirFull() { FString S = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()); FPaths::NormalizeDirectoryName(S); FPaths::MakePlatformFilename(S); return S; }
	FString UpdDir() { return FPaths::ProjectSavedDir() / TEXT("Update"); }
	FString AttemptsFile() { return UpdDir() / TEXT("attempts.txt"); }
	FString ArgsFilePath() { FString S = FPaths::ConvertRelativePathToFull(UpdDir() / TEXT("relaunch-args.txt")); FPaths::MakePlatformFilename(S); return S; }

	double CheckInterval()
	{
		double V = 240.0;
#if !UE_BUILD_SHIPPING
		FParse::Value(FCommandLine::Get(), TEXT("XeniaUpdateEvery="), V);
#endif
		return FMath::Max(2.0, V);
	}

	int32 AttemptsFor(const FString& Tag)
	{
		FString T; if (!FFileHelper::LoadFileToString(T, *AttemptsFile())) return 0;
		FString A, B; if (!T.TrimStartAndEnd().Split(TEXT(" "), &A, &B)) return 0;
		return A == Tag ? FCString::Atoi(*B) : 0;
	}
	void SetAttempts(const FString& Tag, int32 N)
	{
		if (N <= 0) { IFileManager::Get().Delete(*AttemptsFile(), false, true, true); return; }
		FFileHelper::SaveStringToFile(FString::Printf(TEXT("%s %d"), *Tag, N), *AttemptsFile());
	}

	void SetOverlay(EOverlay M)
	{
		if (UpdState.Overlay != M) { UpdState.Overlay = M; UE_LOG(LogXeniaUpdate, Log, TEXT("XeniaUpdate screen %d"), (int32)M); }
	}

	FString OverlayTitle()
	{
		return UpdState.Overlay == EOverlay::Updating ? TEXT("Updating Xenia") : TEXT("Reconnecting to Xenia");
	}
	FString OverlayDetail()
	{
		const int32 Dots = (int32)(FPlatformTime::Seconds() * 2.0) % 4;
		const FString D = FString::ChrN(Dots, TEXT('.'));
		if (UpdState.Overlay == EOverlay::Updating)
		{
			if (UpdState.State == EState::Prefetching) return FString::Printf(TEXT("Downloading %s%s"), *UpdState.Tag, *D);
			return FString::Printf(TEXT("Installing %s. Xenia opens again and joins the server by itself%s"), *UpdState.Tag, *D);
		}
		if (UpdState.bVersionWait) return FString::Printf(TEXT("The server is getting its update. Joining again as soon as it's ready%s"), *D);
		return FString::Printf(TEXT("The server is restarting. Joining again by itself%s  (try %d)"), *D, FMath::Max(1, UpdState.RejoinAttempt));
	}

	void BuildOverlay()
	{
		const FLinearColor Cyan(0.25f, 0.95f, 1.f), Txt(0.93f, 0.95f, 0.98f), Dim(0.62f, 0.67f, 0.74f);
		UpdState.OverlayWidget = SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(FLinearColor(0.012f, 0.016f, 0.03f, 0.97f))
			.HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[ SNew(STextBlock).Text(FText::FromString(TEXT("XENIA"))).Font(XeniaFeel::MenuFont(22)).ColorAndOpacity(FSlateColor(Cyan)) ]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 10, 0, 6)[ SNew(STextBlock).Font(XeniaFeel::MenuFont(46)).ColorAndOpacity(FSlateColor(Txt)).Text_Lambda([]() { return FText::FromString(OverlayTitle()); }) ]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[ SNew(STextBlock).Font(XeniaFeel::MenuFont(20, false)).ColorAndOpacity(FSlateColor(Dim)).Text_Lambda([]() { return FText::FromString(OverlayDetail()); }) ]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 28, 0, 0)
				[
					SNew(SButton).Visibility_Lambda([]() { return UpdState.Overlay == EOverlay::Reconnecting ? EVisibility::Visible : EVisibility::Collapsed; })
					.OnClicked_Lambda([]() { XeniaUpdate::NoteLeft(); return FReply::Handled(); })
					.ContentPadding(FMargin(26, 10))
					[ SNew(STextBlock).Text(FText::FromString(TEXT("CANCEL"))).Font(XeniaFeel::MenuFont(18)) ]
				]
			];
	}

	void SyncOverlay()
	{
		if (!GEngine || !GEngine->GameViewport) return;
		if (UpdState.Overlay == EOverlay::None)
		{
			if (UpdState.OverlayHost.IsValid()) { GEngine->GameViewport->RemoveViewportWidgetContent(UpdState.OverlayHost.ToSharedRef()); UpdState.OverlayHost.Reset(); }
			return;
		}
		if (!UpdState.OverlayWidget.IsValid()) BuildOverlay();
		// the game viewport can drop its widgets on a level change: put the screen back when its host lost its parent
		if (UpdState.OverlayHost.IsValid() && !UpdState.OverlayHost->GetParentWidget().IsValid())
		{
			GEngine->GameViewport->RemoveViewportWidgetContent(UpdState.OverlayHost.ToSharedRef()); UpdState.OverlayHost.Reset();
		}
		if (!UpdState.OverlayHost.IsValid())
		{
			UpdState.OverlayHost = SNew(SWeakWidget).PossiblyNullContent(UpdState.OverlayWidget);
			GEngine->GameViewport->AddViewportWidgetContent(UpdState.OverlayHost.ToSharedRef(), 200);
		}
	}

	void RequestApply(const char* Why)
	{
		if (UpdState.bApplyRequested || UpdState.bApplied) return;
		UpdState.bApplyRequested = true; UpdState.ApplyAsked = Now();
		UE_LOG(LogXeniaUpdate, Log, TEXT("XeniaUpdate apply requested (%s) state=%d"), ANSI_TO_TCHAR(Why), (int32)UpdState.State);
	}

	void StartPrefetch()
	{
		if (UpdState.State == EState::Prefetching || UpdState.State == EState::Ready) return;
		UpdState.State = EState::Prefetching;
		XeniaUpdate::PrepareRunner();
		const FString Args = XeniaUpdate::BuildCommandLineEx(TEXT("Prefetch"), UpdState.Tag, UpdState.Zip, UpdState.Sha, SavedDirFull(), ArgsFilePath());
		XeniaTelemetry::Event(TEXT("update_prefetch"), { { TEXT("to"), UpdState.Tag } });
		if (FParse::Param(FCommandLine::Get(), TEXT("XeniaUpdateDryRun")))
		{
			UE_LOG(LogXeniaUpdate, Log, TEXT("XeniaUpdate dry run prefetch: powershell.exe %s"), *Args);
			UpdState.State = EState::Ready; return;
		}
		uint32 Pid = 0;
		UpdState.PrefetchProc = FPlatformProcess::CreateProc(TEXT("powershell.exe"), *Args, true, true, true, &Pid, 0, *XeniaUpdate::RunnerDir(), nullptr);
		if (!UpdState.PrefetchProc.IsValid()) { UpdState.State = EState::Failed; UpdState.Why = TEXT("couldn't start the updater"); UpdState.BackoffUntil = Now() + 600.0; return; }
		UE_LOG(LogXeniaUpdate, Log, TEXT("XeniaUpdate downloading %s in the background (pid %u)"), *UpdState.Tag, Pid);
	}

	void PollPrefetch()
	{
		if (UpdState.State != EState::Prefetching || !UpdState.PrefetchProc.IsValid()) return;
		if (FPlatformProcess::IsProcRunning(UpdState.PrefetchProc)) return;
		int32 Code = -1; FPlatformProcess::GetProcReturnCode(UpdState.PrefetchProc, &Code);
		FPlatformProcess::CloseProc(UpdState.PrefetchProc);
		if (Code == 0)
		{
			UpdState.State = EState::Ready;
			UE_LOG(LogXeniaUpdate, Log, TEXT("XeniaUpdate %s downloaded and verified (sha256 ok)"), *UpdState.Tag);
			XeniaTelemetry::Event(TEXT("update_ready"), { { TEXT("to"), UpdState.Tag } });
		}
		else
		{
			UpdState.State = EState::Failed; UpdState.Why = FString::Printf(TEXT("download failed (%d)"), Code); UpdState.BackoffUntil = Now() + 600.0;
			UE_LOG(LogXeniaUpdate, Warning, TEXT("XeniaUpdate download of %s failed (exit %d); trying again in 10 minutes"), *UpdState.Tag, Code);
			XeniaTelemetry::Event(TEXT("update_prefetch_failed"), { { TEXT("code"), FString::FromInt(Code) } });
			UpdState.bApplyRequested = false;   // nothing to apply: the player carries on (or keeps reconnecting)
		}
	}

	void CheckNow(bool bForce)
	{
		if (UpdState.State == EState::Checking || UpdState.State == EState::Prefetching || UpdState.State == EState::Ready || UpdState.State == EState::Starting) return;
		if (!bForce && Now() < UpdState.BackoffUntil) return;
		if (bForce && Now() - UpdState.LastCheck < 8.0) return;   // a burst of triggers is one check
		UpdState.LastCheck = Now();
		FString Feed = UpdDefaultFeed;
#if !UE_BUILD_SHIPPING
		FParse::Value(FCommandLine::Get(), TEXT("XeniaUpdateFeed="), Feed);   // dev builds only: a shipped game always asks the official repo
#endif
		const EState Before = UpdState.State;
		UpdState.State = EState::Checking;
		UE_LOG(LogXeniaUpdate, Log, TEXT("XeniaUpdate checking %s (this build %s)"), *Feed, *XeniaUpdate::MyVersion());
		TSharedRef<IHttpRequest, ESPMode::ThreadSafe> R = FHttpModule::Get().CreateRequest();
		R->SetURL(Feed); R->SetVerb(TEXT("GET"));
		R->SetHeader(TEXT("User-Agent"), FString::Printf(TEXT("Xenia/%s"), *XeniaUpdate::MyVersion()));
		R->SetHeader(TEXT("Accept"), TEXT("application/vnd.github+json"));
		R->SetTimeout(15.f);
		R->OnProcessRequestComplete().BindLambda([Before](FHttpRequestPtr, FHttpResponsePtr Resp, bool bOk)
		{
			if (!bOk || !Resp.IsValid() || Resp->GetResponseCode() != 200)
			{
				const int32 Code = Resp.IsValid() ? Resp->GetResponseCode() : 0;
				UpdState.State = Before == EState::Failed ? EState::Failed : EState::UpToDate;
				UpdState.Why = Code ? FString::Printf(TEXT("HTTP %d"), Code) : FString(TEXT("offline"));
				if (Code == 403 || Code == 429) UpdState.BackoffUntil = Now() + 900.0;   // GitHub's rate limit: be gentle
				UE_LOG(LogXeniaUpdate, Log, TEXT("XeniaUpdate check failed: %s"), *UpdState.Why);
				XeniaTelemetry::Event(TEXT("update_check"), { { TEXT("result"), TEXT("failed") }, { TEXT("why"), UpdState.Why } });
				return;
			}
			FString Tag, Zip, Sha;
			if (!XeniaUpdate::ParseLatest(Resp->GetContentAsString(), Tag, Zip, Sha))
			{
				UpdState.State = EState::UpToDate;   // a release without the zip + checksum pair isn't one we can install
				UE_LOG(LogXeniaUpdate, Log, TEXT("XeniaUpdate latest release %s has no Xenia-*.zip + .sha256 pair"), *Tag);
				return;
			}
#if UE_BUILD_SHIPPING
			if (!XeniaUpdate::IsOfficialUrl(Zip) || !XeniaUpdate::IsOfficialUrl(Sha))
			{
				UpdState.State = EState::UpToDate;
				UE_LOG(LogXeniaUpdate, Warning, TEXT("XeniaUpdate ignored %s: its files aren't on the official Xenia releases page"), *Tag);
				return;
			}
#endif
			const int32 Cmp = XeniaUpdate::CompareVersions(XeniaUpdate::MyVersion(), Tag);
			XeniaTelemetry::Event(TEXT("update_check"), { { TEXT("result"), Cmp < 0 ? TEXT("newer") : TEXT("current") }, { TEXT("latest"), Tag } });
			if (Cmp >= 0)
			{
				UpdState.State = EState::UpToDate; SetAttempts(Tag, 0);
				if (UpdState.bApplyRequested && !UpdState.bApplied) { UpdState.bApplyRequested = false; }   // nothing newer after all: just reconnect
				UE_LOG(LogXeniaUpdate, Log, TEXT("XeniaUpdate up to date (latest %s)"), *Tag);
				return;
			}
			UpdState.Tag = Tag; UpdState.Zip = Zip; UpdState.Sha = Sha;
			if (!IFileManager::Get().FileExists(*XeniaUpdate::ScriptPath()))
			{
				UpdState.State = EState::Manual;
				UE_LOG(LogXeniaUpdate, Log, TEXT("XeniaUpdate %s is out but %s is missing: manual download"), *Tag, *XeniaUpdate::ScriptPath());
				return;
			}
			if (AttemptsFor(Tag) >= (int32)UpdMaxApplyAttempts)
			{
				UpdState.State = EState::Manual;
				UE_LOG(LogXeniaUpdate, Warning, TEXT("XeniaUpdate %s didn't take after %d tries: manual download"), *Tag, (int32)UpdMaxApplyAttempts);
				return;
			}
			UE_LOG(LogXeniaUpdate, Log, TEXT("XeniaUpdate found %s zip=%s"), *Tag, *Zip);
			UpdState.State = EState::Found;
			StartPrefetch();
			// not in the world (menu), or the server is already down / newer: this update installs as soon as it's ready
			if (XeniaUpdate::ShouldApplyNow(true, Playing(), UpdState.bLost, UpdState.RestartSecs, UpdState.bServerNewer)) RequestApply("update found while out of the server");
		});
		R->ProcessRequest();
	}

	void BeginApply()
	{
		if (UpdState.bApplied) return;
		UpdState.bApplied = true;
		const int32 N = AttemptsFor(UpdState.Tag) + 1;
		SetAttempts(UpdState.Tag, N);
		IFileManager::Get().MakeDirectory(*UpdDir(), true);
		FFileHelper::SaveStringToFile(XeniaUpdate::RelaunchArgs(FCommandLine::Get(), UpdState.Tag), *ArgsFilePath());
		XeniaUpdate::PrepareRunner();
		const FString Args = XeniaUpdate::BuildCommandLineEx(TEXT("Apply"), UpdState.Tag, UpdState.Zip, UpdState.Sha, SavedDirFull(), ArgsFilePath());
		XeniaTelemetry::Event(TEXT("update_start"), { { TEXT("to"), UpdState.Tag }, { TEXT("try"), FString::FromInt(N) } });
		SetOverlay(EOverlay::Updating);
		if (FParse::Param(FCommandLine::Get(), TEXT("XeniaUpdateDryRun")))
		{
			UE_LOG(LogXeniaUpdate, Log, TEXT("XeniaUpdate dry run apply: powershell.exe %s"), *Args);
			UpdState.State = EState::Starting; return;
		}
		uint32 Pid = 0;
		FProcHandle H = FPlatformProcess::CreateProc(TEXT("powershell.exe"), *Args, true, true, true, &Pid, 0, *XeniaUpdate::RunnerDir(), nullptr);
		if (!H.IsValid())
		{
			UpdState.State = EState::Failed; UpdState.Why = TEXT("couldn't start the updater"); UpdState.bApplied = false; UpdState.bApplyRequested = false; UpdState.BackoffUntil = Now() + 600.0;
			UE_LOG(LogXeniaUpdate, Warning, TEXT("XeniaUpdate couldn't start powershell"));
			return;
		}
		FPlatformProcess::CloseProc(H);
		UpdState.State = EState::Starting;
		UE_LOG(LogXeniaUpdate, Log, TEXT("XeniaUpdate applying %s (pid %u, try %d); closing so it can swap the files, then Xenia opens again and rejoins"), *UpdState.Tag, Pid, N);
		XeniaTelemetry::Flush();
		FPlatformMisc::RequestExit(false, TEXT("XeniaUpdate"));
	}

	void StartRejoinAttempt()
	{
		AXeniaPlayerController* PC = UpdState.PC.Get();
		if (!PC) return;
		if (!XeniaAccount::IsSignedIn()) { UpdState.bWantRejoin = false; UpdState.bGaveUp = true; SetOverlay(EOverlay::None); UXeniaSave::PendingNotice() = TEXT("Sign in under SETTINGS > ACCOUNT, then press JOIN XENIA."); return; }
		++UpdState.RejoinAttempt; UpdState.bJoining = true; UpdState.bWantRejoin = true; UpdState.NextRejoinAt = -1.0;
		UE_LOG(LogXeniaUpdate, Log, TEXT("XeniaRejoin attempt %d (%.0f s since the connection ended)"), UpdState.RejoinAttempt, Now() - UpdState.RejoinStarted);
		XeniaTelemetry::Event(TEXT("rejoin_attempt"), { { TEXT("n"), FString::FromInt(UpdState.RejoinAttempt) } });
		PC->JoinServer();
	}

	bool RejoinActive()
	{
		return !UpdState.bCancelled && !UpdState.bGaveUp && !UpdState.bInServer && (UpdState.bWantRejoin || (UpdState.bRejoinParam && !UpdState.bRejoinParamUsed));
	}

	bool TickerBody(float)
	{
		if (UpdDisabled()) return true;
		const double T = Now();
		PollPrefetch();
		// background checks: every few minutes
		if ((UpdState.State == EState::Idle || UpdState.State == EState::UpToDate || UpdState.State == EState::Failed) && T - UpdState.LastCheck > CheckInterval() + (double)(FPlatformTime::Cycles() % 30)) CheckNow(false);
		// a downloaded update installs when the server is going down for it (or when there's no server to be in)
		const bool bReady = UpdState.State == EState::Ready;
		if (!UpdState.bApplied && bReady && (UpdState.bApplyRequested || XeniaUpdate::ShouldApplyNow(true, Playing(), UpdState.bLost, UpdState.RestartSecs, UpdState.bServerNewer)))
		{
			// the "Updating" screen shows for at least a moment so it never flashes
			if (!UpdState.bApplyRequested) RequestApply("ready");
			if (T - UpdState.ApplyAsked >= 1.5) BeginApply();
			else SetOverlay(EOverlay::Updating);
		}
		// the server announced its restart and there is no update to install: leave cleanly and reconnect instead of freezing
		if (UpdState.bInServer && UpdState.RestartSecs >= 0 && UpdState.RestartSecs <= 1 && (UpdState.State == EState::Found || UpdState.State == EState::Prefetching) && !UpdState.bApplyRequested)
			RequestApply("the server is restarting while the update downloads");   // the Updating screen waits for the download, installs, relaunches and rejoins
		if (UpdState.bInServer && UpdState.RestartSecs >= 0 && UpdState.RestartSecs <= 1 && UpdState.State != EState::Ready && UpdState.State != EState::Found && UpdState.State != EState::Prefetching && !UpdState.bApplyRequested)
		{
			UE_LOG(LogXeniaUpdate, Log, TEXT("XeniaRejoin server restart reached zero: leaving the world and reconnecting"));
			UpdState.bInServer = false; UpdState.bLeaving = true; UpdState.bLost = true; UpdState.bWantRejoin = true; UpdState.bCancelled = false; UpdState.RestartSecs = -1; UpdState.RejoinStarted = T; UpdState.NextRejoinAt = T + 9.0;
			if (AXeniaPlayerController* PC = UpdState.PC.Get()) { PC->ToMainMenu(true); }
		}
		// the screens
		if (UpdState.bApplyRequested && !UpdState.bApplied) SetOverlay(EOverlay::Updating);
		else if (UpdState.State == EState::Starting) SetOverlay(EOverlay::Updating);
		else if (UpdState.Overlay == EOverlay::Updating) SetOverlay(EOverlay::None);
		if (UpdState.Overlay != EOverlay::Updating)
		{
			if (RejoinActive())
			{
				if (T - UpdState.RejoinStarted > RejoinGiveUpSeconds && UpdState.RejoinStarted > 0.0)
				{
					UpdState.bGaveUp = true; UpdState.bWantRejoin = false; SetOverlay(EOverlay::None);
					UXeniaSave::PendingNotice() = TEXT("Couldn't reach the Xenia server for a while. Press JOIN XENIA when it's back.");
					UE_LOG(LogXeniaUpdate, Log, TEXT("XeniaRejoin gave up after %.0f s"), T - UpdState.RejoinStarted);
				}
				else
				{
					SetOverlay(EOverlay::Reconnecting);
					AXeniaPlayerController* PC = UpdState.PC.Get();
					if (PC && !UpdState.bJoining && UpdState.NextRejoinAt > 0.0 && T >= UpdState.NextRejoinAt && PC->CurrentMode() == EXeniaMode::Menu) StartRejoinAttempt();
				}
			}
			else if (UpdState.Overlay == EOverlay::Reconnecting) SetOverlay(EOverlay::None);
		}
		SyncOverlay();
		return true;
	}

	void EnsureTicker()
	{
		if (UpdState.bInit) return;
		UpdState.bInit = true;
		UpdState.bRejoinParam = FParse::Param(FCommandLine::Get(), TEXT("XeniaRejoin"));
		UpdState.Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float Dt) { return TickerBody(Dt); }), 0.25f);
	}
}

namespace XeniaUpdate
{
EState State() { return UpdState.State; }

FString MyVersion()
{
#if !UE_BUILD_SHIPPING
	FString V; if (FParse::Value(FCommandLine::Get(), TEXT("XeniaTestVersion="), V) && !V.IsEmpty()) return V;
#endif
	return Xenia::Version;
}

int32 CompareVersions(const FString& A, const FString& B)
{
	auto Parts = [](FString S) { S.TrimStartAndEndInline(); if (S.StartsWith(TEXT("v")) || S.StartsWith(TEXT("V"))) S.RightChopInline(1); TArray<FString> P; S.ParseIntoArray(P, TEXT(".")); TArray<int32> N; for (const FString& X : P) N.Add(FCString::Atoi(*X)); return N; };
	const TArray<int32> X = Parts(A), Y = Parts(B);
	for (int32 i = 0; i < FMath::Max(X.Num(), Y.Num()); ++i)
	{
		const int32 a = X.IsValidIndex(i) ? X[i] : 0, b = Y.IsValidIndex(i) ? Y[i] : 0;
		if (a != b) return a < b ? -1 : 1;
	}
	return 0;
}

bool ParseLatest(const FString& Json, FString& OutTag, FString& OutZipUrl, FString& OutShaUrl)
{
	TSharedPtr<FJsonObject> O;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), O) || !O.IsValid()) return false;
	OutTag = O->GetStringField(TEXT("tag_name"));
	OutZipUrl.Reset(); OutShaUrl.Reset();
	const TArray<TSharedPtr<FJsonValue>>* Assets = nullptr;
	if (!O->TryGetArrayField(TEXT("assets"), Assets) || !Assets) return false;
	FString ZipName;
	for (const TSharedPtr<FJsonValue>& V : *Assets)
	{
		const TSharedPtr<FJsonObject> A = V->AsObject(); if (!A) continue;
		const FString N = A->GetStringField(TEXT("name"));
		if (N.StartsWith(TEXT("Xenia-")) && N.EndsWith(TEXT(".zip"))) { ZipName = N; OutZipUrl = A->GetStringField(TEXT("browser_download_url")); }
	}
	for (const TSharedPtr<FJsonValue>& V : *Assets)
	{
		const TSharedPtr<FJsonObject> A = V->AsObject(); if (!A) continue;
		if (!ZipName.IsEmpty() && A->GetStringField(TEXT("name")) == ZipName + TEXT(".sha256")) OutShaUrl = A->GetStringField(TEXT("browser_download_url"));
	}
	return !OutTag.IsEmpty() && !OutZipUrl.IsEmpty() && !OutShaUrl.IsEmpty();
}

bool IsOfficialUrl(const FString& Url)
{
	return Url.StartsWith(UpdOfficialPrefix, ESearchCase::CaseSensitive) && !Url.Contains(TEXT("..")) && !Url.Contains(TEXT("\\")) && !Url.Contains(TEXT("@")) && !Url.Contains(TEXT("\""));
}

FString ScriptPath() { return FPaths::ConvertRelativePathToFull(FPaths::RootDir() / TEXT("XeniaUpdate.ps1")); }

// v0.11: the updater never runs from inside the install folder. A copy goes to %TEMP%\XeniaUpdater and runs from there
// with that folder as its working directory, so nothing of ours holds the install folder open during the swap.
FString RunnerDir()
{
	FString T = FPlatformMisc::GetEnvironmentVariable(TEXT("TEMP"));
	if (T.IsEmpty()) T = FPaths::ProjectSavedDir();
	FString D = FPaths::ConvertRelativePathToFull(T / TEXT("XeniaUpdater")); FPaths::NormalizeDirectoryName(D); FPaths::MakePlatformFilename(D);
	return D;
}

FString RunnerScriptPath()
{
	FString S = RunnerDir() / FString::Printf(TEXT("XeniaUpdate-%u.ps1"), FPlatformProcess::GetCurrentProcessId());
	FPaths::MakePlatformFilename(S);
	return S;
}

bool PrepareRunner()
{
	IFileManager::Get().MakeDirectory(*RunnerDir(), true);
	return IFileManager::Get().Copy(*RunnerScriptPath(), *ScriptPath(), true, true) == COPY_OK;
}

FString BuildCommandLine(const FString& Tag, const FString& ZipUrl, const FString& ShaUrl)
{
	FString Root = FPaths::ConvertRelativePathToFull(FPaths::RootDir()); FPaths::NormalizeDirectoryName(Root); FPaths::MakePlatformFilename(Root);
	FString Script = IFileManager::Get().FileExists(*RunnerScriptPath()) ? RunnerScriptPath() : ScriptPath(); FPaths::MakePlatformFilename(Script);
	return FString::Printf(TEXT("-NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File \"%s\" -InstallDir \"%s\" -Tag \"%s\" -ZipUrl \"%s\" -ShaUrl \"%s\" -WaitPid %u"),
		*Script, *Root, *Tag, *ZipUrl, *ShaUrl, FPlatformProcess::GetCurrentProcessId());
}

FString BuildCommandLineEx(const TCHAR* Mode, const FString& Tag, const FString& ZipUrl, const FString& ShaUrl, const FString& SavedDir, const FString& ArgsFile)
{
	FString Extra = FString::Printf(TEXT(" -Mode %s -SavedDir \"%s\" -ArgsFile \"%s\""), Mode, *SavedDir, *ArgsFile);
#if !UE_BUILD_SHIPPING
	if (FParse::Param(FCommandLine::Get(), TEXT("XeniaUpdateTest"))) Extra += TEXT(" -DevLocal");   // dev builds may download from a local test feed
#endif
	return BuildCommandLine(Tag, ZipUrl, ShaUrl) + Extra;
}

float RejoinDelay(int32 Attempt)
{
	static const float D[] = { 2.f, 3.f, 5.f, 8.f, 12.f, 20.f, 30.f };
	return D[FMath::Clamp(Attempt, 0, (int32)UE_ARRAY_COUNT(D) - 1)];
}

bool ShouldApplyNow(bool bReady, bool bInServer, bool bConnectionLost, int32 RestartSecs, bool bServerNewer)
{
	if (!bReady) return false;
	return !bInServer || bConnectionLost || bServerNewer || (RestartSecs >= 0 && RestartSecs <= 3);
}

bool NetFailureMeansWait(int32 T)
{
	switch ((ENetworkFailure::Type)T)
	{
	case ENetworkFailure::ConnectionLost: case ENetworkFailure::ConnectionTimeout: case ENetworkFailure::FailureReceived:
	case ENetworkFailure::OutdatedClient: case ENetworkFailure::OutdatedServer:
		return true;
	default: return T == -1;   // -1: a failed travel (nothing answered)
	}
}

FString RelaunchArgs(const FString& Cmdline, const FString& NewVersion)
{
#if UE_BUILD_SHIPPING
	return TEXT("-XeniaRejoin");
#else
	// dev builds keep their test switches (a local feed, test accounts...) and move the pretend version to the one just installed
	FString Out;
	FString V = NewVersion; V.TrimStartAndEndInline(); if (V.StartsWith(TEXT("v"))) V.RightChopInline(1);
	TArray<FString> Parts; Cmdline.ParseIntoArray(Parts, TEXT(" "), true);
	bool bHasRejoin = false;
	for (const FString& P : Parts)
	{
		if (P.StartsWith(TEXT("-XeniaTestVersion="))) { Out += FString::Printf(TEXT("-XeniaTestVersion=%s "), *V); continue; }
		if (P.StartsWith(TEXT("-XeniaServerTest="))) continue;   // the relaunched game rejoins by itself; the test sign-in is not repeated
		if (P == TEXT("-XeniaRejoin")) bHasRejoin = true;
		Out += P + TEXT(" ");
	}
	if (!bHasRejoin) Out += TEXT("-XeniaRejoin");
	return Out.TrimEnd();
#endif
}

void StartCheck()
{
	if (UpdDisabled()) { if (UpdState.State == EState::Idle) UpdState.State = EState::UpToDate; return; }
	EnsureTicker();
	if (UpdState.State == EState::Idle || UpdState.State == EState::UpToDate || UpdState.State == EState::Failed) CheckNow(UpdState.State == EState::Idle);   // the menu always asks right away on its first visit
}

void Tick(float) {}

void NoteJoined()
{
	UpdState.bInServer = true; UpdState.bLeaving = false; UpdState.bLost = false; UpdState.bJoining = false; UpdState.bWantRejoin = true; UpdState.bCancelled = false; UpdState.bGaveUp = false; UpdState.bVersionWait = false;
	UpdState.RejoinAttempt = 0; UpdState.NextRejoinAt = -1.0; UpdState.RejoinStarted = 0.0; UpdState.RestartSecs = -1; UpdState.bRestartSeen = false; UpdState.bServerNewer = false;
	if (UpdState.bRejoinParam) UpdState.bRejoinParamUsed = true;
	if (UpdState.Overlay == EOverlay::Reconnecting) SetOverlay(EOverlay::None);
	if (!UpdDisabled()) EnsureTicker();
	UE_LOG(LogXeniaUpdate, Log, TEXT("XeniaRejoin joined the server (version %s)"), *MyVersion());
}

void NoteJoinStarted()
{
	UpdState.bCancelled = false; UpdState.bGaveUp = false; UpdState.bJoining = true; UpdState.bRejoinParamUsed = true;
}

void NoteLeft()
{
	UpdState.bWantRejoin = false; UpdState.bCancelled = true; UpdState.bJoining = false; UpdState.bInServer = false; UpdState.bRejoinParamUsed = true; UpdState.NextRejoinAt = -1.0;
	if (UpdState.Overlay == EOverlay::Reconnecting) SetOverlay(EOverlay::None);
}

void NoteServer(AXeniaPlayerController* PC, const FString& ServerVersion, int32 RestartSecs)
{
	if (UpdDisabled()) return;
	EnsureTicker();
	if (UpdState.bLeaving) return;   // already on the way out of a restarting server
	UpdState.PC = PC;
	UpdState.bInServer = true;
	UpdState.RestartSecs = RestartSecs;
	if (RestartSecs >= 0 && !UpdState.bRestartSeen)
	{
		UpdState.bRestartSeen = true;
		UE_LOG(LogXeniaUpdate, Log, TEXT("XeniaUpdate the server announced a restart in %d s: checking for a new version now"), RestartSecs);
		CheckNow(true);
	}
	if (RestartSecs < 0) UpdState.bRestartSeen = false;
	if (!ServerVersion.IsEmpty() && CompareVersions(MyVersion(), ServerVersion) < 0 && !UpdState.bServerNewer)
	{
		UpdState.bServerNewer = true;
		UE_LOG(LogXeniaUpdate, Log, TEXT("XeniaUpdate the server is on %s (this build %s): updating"), *ServerVersion, *MyVersion());
		CheckNow(true);
		if (UpdState.State == EState::Found || UpdState.State == EState::Prefetching || UpdState.State == EState::Ready) RequestApply("server is newer");
	}
}

void NoteNetFailure(int32 Type, const FString& Err)
{
	if (UpdDisabled()) return;
	EnsureTicker();
	const bool bWait = NetFailureMeansWait(Type) || (Type == (int32)ENetworkFailure::PendingConnectionFailure && (Err.Contains(TEXT("timed out"), ESearchCase::IgnoreCase) || Err.Contains(TEXT("timeout"), ESearchCase::IgnoreCase)));
	const bool bMismatch = Type == (int32)ENetworkFailure::OutdatedClient || Type == (int32)ENetworkFailure::OutdatedServer;
	UE_LOG(LogXeniaUpdate, Log, TEXT("XeniaRejoin connection ended type=%d wait=%d mismatch=%d (%s)"), Type, bWait ? 1 : 0, bMismatch ? 1 : 0, *Err.Left(80));
	const bool bWasInServer = UpdState.bInServer;
	UpdState.bInServer = false; UpdState.bLost = true; UpdState.bJoining = false; UpdState.bVersionWait = bMismatch;
	if (!bWait) return;   // refused for another reason (sign-in, ban): the menu explains it
	if (!UpdState.bCancelled)
	{
		UpdState.bWantRejoin = true;
		if (UpdState.RejoinStarted <= 0.0 || bWasInServer) UpdState.RejoinStarted = Now();
		if (UpdState.NextRejoinAt < 0.0) UpdState.NextRejoinAt = Now() + (bWasInServer ? 3.0 : (double)RejoinDelay(UpdState.RejoinAttempt));
	}
	// something may have been released while we were playing: look now, and install it right away
	CheckNow(true);
	if (bMismatch) UpdState.bServerNewer = true;
	if (UpdState.State == EState::Found || UpdState.State == EState::Prefetching || UpdState.State == EState::Ready) RequestApply("connection ended with a newer version out");
}

void OnMenuReady(AXeniaPlayerController* PC)
{
	if (UpdDisabled()) return;
	EnsureTicker();
	UpdState.PC = PC;
	UpdState.bInServer = false;
	if (UpdState.bJoining)   // the attempt that was running ended back here: wait a little longer before the next one
	{
		UpdState.bJoining = false;
		UpdState.NextRejoinAt = Now() + RejoinDelay(UpdState.RejoinAttempt);
	}
	else if (UpdState.NextRejoinAt < 0.0 && RejoinActive())
	{
		UpdState.RejoinStarted = UpdState.RejoinStarted > 0.0 ? UpdState.RejoinStarted : Now();
		UpdState.NextRejoinAt = Now() + (UpdState.bRejoinParam && !UpdState.bWantRejoin ? 3.0 : (double)RejoinDelay(UpdState.RejoinAttempt));   // after an update relaunch: a moment for the saved session to load
	}
	if (UpdState.State == EState::Ready && !UpdState.bApplied) RequestApply("menu");
}

bool OverlayActive() { return UpdState.Overlay != EOverlay::None; }

FString StatusText()
{
	switch (UpdState.State)
	{
	case EState::Checking: return UpdState.Overlay == EOverlay::None ? TEXT("Checking for updates...") : TEXT("");
	case EState::Found: case EState::Prefetching: return FString::Printf(TEXT("UPDATE %s FOUND  -  downloading it in the background"), *UpdState.Tag);
	case EState::Ready: return FString::Printf(TEXT("UPDATE %s READY  -  installing"), *UpdState.Tag);
	case EState::Starting: return FString::Printf(TEXT("Installing %s... Xenia opens again by itself in a minute or two."), *UpdState.Tag);
	case EState::Manual: return FString::Printf(TEXT("Xenia %s is out: download it from github.com/dpztxzx9nf-lab/xenia-unreal/releases"), *UpdState.Tag);
	default: return TEXT("");   // offline or GitHub busy: just play; Xenia tries again in a few minutes
	}
}

void SelfTest()
{
	int32 Pass = 0, Fail = 0;
	auto Check = [&](const TCHAR* Name, bool bOk, const FString& Detail)
	{
		(bOk ? Pass : Fail)++;
		UE_LOG(LogXeniaUpdate, Log, TEXT("XeniaUpdaterTest %s %s %s"), bOk ? TEXT("PASS") : TEXT("FAIL"), Name, *Detail);
	};
	Check(TEXT("version_compare"), CompareVersions(TEXT("0.8"), TEXT("v0.8.1")) < 0 && CompareVersions(TEXT("0.8.1"), TEXT("v0.8.1")) == 0 && CompareVersions(TEXT("0.8.2"), TEXT("0.8.10")) < 0 && CompareVersions(TEXT("0.9"), TEXT("0.8.9")) > 0, TEXT(""));
	Check(TEXT("official_url_only"), IsOfficialUrl(TEXT("https://github.com/dpztxzx9nf-lab/xenia-unreal/releases/download/v0.8.1/Xenia-v0.8.1.zip"))
		&& !IsOfficialUrl(TEXT("http://github.com/dpztxzx9nf-lab/xenia-unreal/releases/download/v0.8.1/Xenia-v0.8.1.zip"))
		&& !IsOfficialUrl(TEXT("https://github.com/someone-else/xenia-unreal/releases/download/v9/Xenia-v9.zip"))
		&& !IsOfficialUrl(TEXT("https://github.com/dpztxzx9nf-lab/xenia-unreal/releases/download/../../../evil.zip"))
		&& !IsOfficialUrl(TEXT("https://github.com/dpztxzx9nf-lab/xenia-unreal/releases/download/v1/a.zip@evil.example")), TEXT(""));
	Check(TEXT("rejoin_backoff_grows_and_caps"), RejoinDelay(0) == 2.f && RejoinDelay(1) > RejoinDelay(0) && RejoinDelay(5) > RejoinDelay(3) && RejoinDelay(6) == 30.f && RejoinDelay(99) == 30.f && RejoinDelay(-4) == 2.f, TEXT(""));
	Check(TEXT("apply_only_when_it_wont_interrupt"),
		!ShouldApplyNow(true, true, false, -1, false)      // playing, nothing announced: leave the player alone
		&& ShouldApplyNow(true, true, false, 3, false)     // server restart in 3 s
		&& !ShouldApplyNow(true, true, false, 20, false)   // restart is still 20 s away
		&& ShouldApplyNow(true, true, true, -1, false)     // the server is already down
		&& ShouldApplyNow(true, true, false, -1, true)     // the server is on a newer version
		&& ShouldApplyNow(true, false, false, -1, false)   // on the menu
		&& !ShouldApplyNow(false, false, true, 0, true), TEXT(""));   // nothing downloaded yet
	Check(TEXT("restart_failures_wait_not_error"),
		NetFailureMeansWait((int32)ENetworkFailure::ConnectionLost) && NetFailureMeansWait((int32)ENetworkFailure::ConnectionTimeout) && NetFailureMeansWait((int32)ENetworkFailure::OutdatedClient)
		&& NetFailureMeansWait((int32)ENetworkFailure::OutdatedServer) && NetFailureMeansWait(-1) && !NetFailureMeansWait((int32)ENetworkFailure::PendingConnectionFailure), TEXT(""));
	const FString Cmd = BuildCommandLineEx(TEXT("Prefetch"), TEXT("v0.8.1"), TEXT("https://x/z"), TEXT("https://x/s"), TEXT("C:\\S"), TEXT("C:\\S\\a.txt"));
	Check(TEXT("prefetch_command_line"), Cmd.Contains(TEXT("-Mode Prefetch")) && Cmd.Contains(TEXT("-ShaUrl \"https://x/s\"")) && Cmd.Contains(TEXT("-ArgsFile \"C:\\S\\a.txt\"")) && Cmd.Contains(TEXT("-ExecutionPolicy Bypass")), Cmd.Left(220));
	const FString Rel = RelaunchArgs(TEXT("-XeniaUpdateTest -XeniaTestVersion=0.8.1 -XeniaServerTest=a@b.c,Zed -nullrhi"), TEXT("v0.8.2"));
#if UE_BUILD_SHIPPING
	Check(TEXT("relaunch_args_rejoin"), Rel == TEXT("-XeniaRejoin"), Rel);
#else
	Check(TEXT("relaunch_args_rejoin"), Rel.Contains(TEXT("-XeniaRejoin")) && Rel.Contains(TEXT("-XeniaTestVersion=0.8.2")) && !Rel.Contains(TEXT("XeniaServerTest")) && Rel.Contains(TEXT("-nullrhi")), Rel);
#endif
	FString T, Z, S;
	Check(TEXT("feed_needs_zip_and_checksum"), !ParseLatest(TEXT("{\"tag_name\":\"v0.8.1\",\"assets\":[{\"name\":\"Xenia-v0.8.1.zip\",\"browser_download_url\":\"https://x/z\"}]}"), T, Z, S)
		&& ParseLatest(TEXT("{\"tag_name\":\"v0.8.1\",\"assets\":[{\"name\":\"Xenia-v0.8.1.zip.sha256\",\"browser_download_url\":\"https://x/s\"},{\"name\":\"Xenia-v0.8.1.zip\",\"browser_download_url\":\"https://x/z\"}]}"), T, Z, S) && T == TEXT("v0.8.1"), TEXT(""));
	Check(TEXT("dev_overrides_not_in_shipping"),
#if UE_BUILD_SHIPPING
		MyVersion() == FString(Xenia::Version),
#else
		true,
#endif
		MyVersion());
	UE_LOG(LogXeniaUpdate, Log, TEXT("XeniaUpdaterTest DONE pass=%d fail=%d"), Pass, Fail);
}
}
