#include "XeniaUpdate.h"
#include "XeniaTypes.h"
#include "XeniaTelemetry.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformMisc.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaUpdate, Log, All);

namespace
{
	const TCHAR* UpdDefaultFeed = TEXT("https://api.github.com/repos/dpztxzx9nf-lab/xenia-unreal/releases/latest");
	XeniaUpdate::EState UpdState = XeniaUpdate::EState::Idle;
	FString UpdTag, UpdZip, UpdSha, UpdWhy;
	float UpdCountdown = 0.f;
	bool UpdStarted = false;
	double UpdLastCheck = -1e9;
	// v0.8: a release is only ever installed from the official repo's download links
	const TCHAR* UpdOfficialPrefix = TEXT("https://github.com/dpztxzx9nf-lab/xenia-unreal/releases/download/");

	bool UpdDisabled()
	{
		const TCHAR* Cmd = FCommandLine::Get();
		if (Xenia::IsServerProcess() || FParse::Param(Cmd, TEXT("XeniaNoUpdate"))) return true;
		if (FParse::Param(Cmd, TEXT("XeniaUpdateTest"))) return false;
		// any automated run (-XeniaDemo, -XeniaV06Test, -XeniaServerTest=..., ...) stays on the build it was started with
		FString C(Cmd);
		for (const TCHAR* T : { TEXT("-XeniaDemo"), TEXT("Test"), TEXT("-XeniaAuto"), TEXT("-XeniaMenuTour"), TEXT("-XeniaV06"), TEXT("-XeniaV07"), TEXT("-XeniaProfile=") })
			if (C.Contains(T)) return true;
#if WITH_EDITOR || !UE_BUILD_SHIPPING
		return !FParse::Param(Cmd, TEXT("XeniaUpdateTest"));   // only packaged Shipping builds update themselves
#else
		return false;
#endif
	}
}

namespace XeniaUpdate
{
EState State() { return UpdState; }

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

FString ScriptPath() { return FPaths::ConvertRelativePathToFull(FPaths::RootDir() / TEXT("XeniaUpdate.ps1")); }

FString BuildCommandLine(const FString& Tag, const FString& ZipUrl, const FString& ShaUrl)
{
	FString Root = FPaths::ConvertRelativePathToFull(FPaths::RootDir()); FPaths::NormalizeDirectoryName(Root); FPaths::MakePlatformFilename(Root);
	FString Script = ScriptPath(); FPaths::MakePlatformFilename(Script);
	return FString::Printf(TEXT("-NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File \"%s\" -InstallDir \"%s\" -Tag \"%s\" -ZipUrl \"%s\" -ShaUrl \"%s\" -WaitPid %u"),
		*Script, *Root, *Tag, *ZipUrl, *ShaUrl, FPlatformProcess::GetCurrentProcessId());
}

void StartCheck()
{
	// back on the menu after a while (a long session): look again, so a release that came out mid-session still lands
	if ((UpdState == EState::UpToDate || UpdState == EState::Failed) && !UpdDisabled() && FPlatformTime::Seconds() - UpdLastCheck > 300.0) UpdState = EState::Idle;
	if (UpdState != EState::Idle) return;
	if (UpdDisabled()) { UpdState = EState::UpToDate; return; }
	UpdLastCheck = FPlatformTime::Seconds();
	FString Feed = UpdDefaultFeed;
#if !UE_BUILD_SHIPPING
	FParse::Value(FCommandLine::Get(), TEXT("XeniaUpdateFeed="), Feed);   // dev builds only: a shipped game always asks the official repo
#endif
	UpdState = EState::Checking;
	UE_LOG(LogXeniaUpdate, Log, TEXT("XeniaUpdate checking %s (this build %s)"), *Feed, Xenia::Version);
	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> R = FHttpModule::Get().CreateRequest();
	R->SetURL(Feed); R->SetVerb(TEXT("GET"));
	R->SetHeader(TEXT("User-Agent"), FString::Printf(TEXT("Xenia/%s"), Xenia::Version));
	R->SetHeader(TEXT("Accept"), TEXT("application/vnd.github+json"));
	R->SetTimeout(15.f);
	R->OnProcessRequestComplete().BindLambda([](FHttpRequestPtr, FHttpResponsePtr Resp, bool bOk)
	{
		if (!bOk || !Resp.IsValid() || Resp->GetResponseCode() != 200)
		{
			UpdState = EState::Failed; UpdWhy = Resp.IsValid() ? FString::Printf(TEXT("HTTP %d"), Resp->GetResponseCode()) : FString(TEXT("offline"));
			UE_LOG(LogXeniaUpdate, Log, TEXT("XeniaUpdate check failed: %s"), *UpdWhy);
			XeniaTelemetry::Event(TEXT("update_check"), { { TEXT("result"), TEXT("failed") }, { TEXT("why"), UpdWhy } });
			return;
		}
		FString Tag, Zip, Sha;
		if (!ParseLatest(Resp->GetContentAsString(), Tag, Zip, Sha))
		{
			UpdState = EState::UpToDate;   // a release without the zip + checksum pair isn't one we can install
			UE_LOG(LogXeniaUpdate, Log, TEXT("XeniaUpdate latest release %s has no Xenia-*.zip + .sha256 pair"), *Tag);
			return;
		}
#if UE_BUILD_SHIPPING
		if (!Zip.StartsWith(UpdOfficialPrefix) || !Sha.StartsWith(UpdOfficialPrefix))
		{
			UpdState = EState::UpToDate;
			UE_LOG(LogXeniaUpdate, Warning, TEXT("XeniaUpdate ignored %s: its files aren't on the official Xenia releases page"), *Tag);
			return;
		}
#endif
		const int32 Cmp = CompareVersions(Xenia::Version, Tag);
		XeniaTelemetry::Event(TEXT("update_check"), { { TEXT("result"), Cmp < 0 ? TEXT("newer") : TEXT("current") }, { TEXT("latest"), Tag } });
		if (Cmp >= 0) { UpdState = EState::UpToDate; UE_LOG(LogXeniaUpdate, Log, TEXT("XeniaUpdate up to date (latest %s)"), *Tag); return; }
		UpdTag = Tag; UpdZip = Zip; UpdSha = Sha;
		if (!IFileManager::Get().FileExists(*ScriptPath()))
		{
			UpdState = EState::Manual;
			UE_LOG(LogXeniaUpdate, Log, TEXT("XeniaUpdate %s is out but %s is missing: manual download"), *Tag, *ScriptPath());
			return;
		}
		UpdState = EState::Found; UpdCountdown = 4.f;
		UE_LOG(LogXeniaUpdate, Log, TEXT("XeniaUpdate found %s zip=%s"), *Tag, *Zip);
	});
	R->ProcessRequest();
}

void Tick(float Dt)
{
	if (UpdState != EState::Found || UpdStarted) return;
	if ((UpdCountdown -= Dt) > 0.f) return;
	UpdStarted = true;
	const FString Args = BuildCommandLine(UpdTag, UpdZip, UpdSha);
	XeniaTelemetry::Event(TEXT("update_start"), { { TEXT("to"), UpdTag } });
	if (FParse::Param(FCommandLine::Get(), TEXT("XeniaUpdateDryRun")))
	{
		UE_LOG(LogXeniaUpdate, Log, TEXT("XeniaUpdate dry run: powershell.exe %s"), *Args);
		UpdState = EState::Starting;
		return;
	}
	uint32 Pid = 0;
	FProcHandle H = FPlatformProcess::CreateProc(TEXT("powershell.exe"), *Args, true, true, true, &Pid, 0, nullptr, nullptr);
	if (!H.IsValid()) { UpdState = EState::Failed; UpdWhy = TEXT("couldn't start the updater"); UE_LOG(LogXeniaUpdate, Warning, TEXT("XeniaUpdate couldn't start powershell")); return; }
	FPlatformProcess::CloseProc(H);
	UpdState = EState::Starting;
	UE_LOG(LogXeniaUpdate, Log, TEXT("XeniaUpdate started the updater (pid %u); closing so it can swap the files"), Pid);
	XeniaTelemetry::Flush();
	FPlatformMisc::RequestExit(false, TEXT("XeniaUpdate"));
}

FString StatusText()
{
	switch (UpdState)
	{
	case EState::Checking: return TEXT("Checking for updates...");
	case EState::Found: return FString::Printf(TEXT("UPDATE %s FOUND  -  Xenia restarts in %d s to install it"), *UpdTag, FMath::Max(0, FMath::CeilToInt(UpdCountdown)));
	case EState::Starting: return FString::Printf(TEXT("Installing %s... Xenia opens again by itself in a minute or two."), *UpdTag);
	case EState::Manual: return FString::Printf(TEXT("Xenia %s is out: download it from github.com/dpztxzx9nf-lab/xenia-unreal/releases"), *UpdTag);
	case EState::Failed: return TEXT("");   // offline or GitHub busy: just play; the server tells you if you need the new version
	default: return TEXT("");
	}
}
}
