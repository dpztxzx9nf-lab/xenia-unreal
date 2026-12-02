#include "XeniaTelemetry.h"
#include "XeniaTypes.h"
#include "XeniaSettings.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "Misc/DateTime.h"
#include "Misc/CoreDelegates.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "RHI.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/GameUserSettings.h"

DEFINE_LOG_CATEGORY_STATIC(LogXeniaTelemetry, Log, All);

namespace
{
	bool GStarted = false, GEnded = false;
	double GSessionT0 = 0.0, GTravelT0 = -1.0;
	FString GSession;
	TArray<float> GFrames; float GWindowT = 0.f; int32 GHitches = 0; FString GMode;

	FString Esc(const FString& S) { return S.Replace(TEXT("\\"), TEXT("\\\\")).Replace(TEXT("\""), TEXT("\\\"")).Replace(TEXT("\n"), TEXT(" ")).Replace(TEXT("\r"), TEXT(" ")); }
	bool Off()
	{
		const TCHAR* C = FCommandLine::Get();
		if (FParse::Param(C, TEXT("XeniaTelemetryTest"))) return false;
		// the server has its own health line; automated runs on a test profile don't write into the player's log
		return Xenia::IsServerProcess() || FParse::Param(C, TEXT("XeniaNoTelemetry")) || FString(C).Contains(TEXT("-XeniaProfile="));
	}

	void EmitPerf()
	{
		if (GFrames.Num() < 30) { GFrames.Reset(); GWindowT = 0.f; GHitches = 0; return; }
		TArray<float> S = GFrames; S.Sort();
		double Sum = 0.0; for (float F : S) Sum += F;
		const float Avg = Sum / S.Num();
		const float P99 = S[FMath::Clamp(FMath::FloorToInt(S.Num() * 0.99f), 0, S.Num() - 1)];
		XeniaTelemetry::Event(TEXT("perf"), {
			{ TEXT("mode"), GMode },
			{ TEXT("frames"), FString::FromInt(S.Num()) },
			{ TEXT("avg_fps"), FString::Printf(TEXT("%.1f"), 1000.f / FMath::Max(Avg, 0.01f)) },
			{ TEXT("low1_fps"), FString::Printf(TEXT("%.1f"), 1000.f / FMath::Max(P99, 0.01f)) },
			{ TEXT("avg_ms"), FString::Printf(TEXT("%.2f"), Avg) },
			{ TEXT("max_ms"), FString::Printf(TEXT("%.1f"), S.Last()) },
			{ TEXT("hitches_50ms"), FString::FromInt(GHitches) } });
		GFrames.Reset(); GWindowT = 0.f; GHitches = 0;
	}
}

namespace XeniaTelemetry
{
FString FilePath()
{
	return FPaths::ProjectSavedDir() / TEXT("Telemetry") / FString::Printf(TEXT("events-%s.jsonl"), *FDateTime::Now().ToString(TEXT("%Y-%m-%d")));
}

void Event(const FString& Name, const TArray<FKV>& Fields)
{
	if (Off()) return;
	FString J = FString::Printf(TEXT("{\"t\":\"%s\",\"ev\":\"%s\",\"v\":\"%s\",\"session\":\"%s\",\"s\":%.1f"),
		*FDateTime::UtcNow().ToIso8601(), *Esc(Name), Xenia::Version, *GSession, GSessionT0 > 0.0 ? FPlatformTime::Seconds() - GSessionT0 : 0.0);
	for (const FKV& F : Fields) J += FString::Printf(TEXT(",\"%s\":\"%s\""), *Esc(F.K), *Esc(F.V));
	J += TEXT("}");
	UE_LOG(LogXeniaTelemetry, Log, TEXT("XeniaTelemetry %s %s"), *Name, *J);
	FFileHelper::SaveStringToFile(J + LINE_TERMINATOR, *FilePath(), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
}

void SessionStart()
{
	if (GStarted || Off()) return;
	GStarted = true;
	GSessionT0 = FPlatformTime::Seconds();
	GSession = FGuid::NewGuid().ToString(EGuidFormats::Short);
	// keep 14 days of files
	{
		TArray<FString> Files; const FString Dir = FPaths::ProjectSavedDir() / TEXT("Telemetry");
		IFileManager::Get().FindFiles(Files, *(Dir / TEXT("events-*.jsonl")), true, false);
		Files.Sort();
		for (int32 i = 0; i + 14 < Files.Num(); ++i) IFileManager::Get().Delete(*(Dir / Files[i]), false, true, true);
	}
	FIntPoint Res(0, 0); int32 Quality = -1; float Limit = 0.f; bool bVSync = false;
	if (UGameUserSettings* G = GEngine ? GEngine->GetGameUserSettings() : nullptr) { Res = G->GetScreenResolution(); Quality = G->GetOverallScalabilityLevel(); Limit = G->GetFrameRateLimit(); bVSync = G->IsVSyncEnabled(); }
	Event(TEXT("session_start"), {
		{ TEXT("launch_s"), FString::Printf(TEXT("%.2f"), FPlatformTime::Seconds() - GStartTime) },
		{ TEXT("os"), FPlatformMisc::GetOSVersion() },
		{ TEXT("cpu"), FPlatformMisc::GetCPUBrand().TrimStartAndEnd() },
		{ TEXT("cores"), FString::FromInt(FPlatformMisc::NumberOfCoresIncludingHyperthreads()) },
		{ TEXT("ram_gb"), FString::FromInt((int32)FMath::RoundToInt(FPlatformMemory::GetConstants().TotalPhysical / (1024.0 * 1024.0 * 1024.0))) },
		{ TEXT("gpu"), GRHIAdapterName },
		{ TEXT("res"), FString::Printf(TEXT("%dx%d"), Res.X, Res.Y) },
		{ TEXT("quality"), FString::FromInt(Quality) },
		{ TEXT("fps_limit"), FString::Printf(TEXT("%.0f"), Limit) },
		{ TEXT("vsync"), bVSync ? TEXT("1") : TEXT("0") } });
	FCoreDelegates::OnPreExit.AddStatic(&Flush);
}

void TravelStarted() { GTravelT0 = FPlatformTime::Seconds(); }

void MapReady(const FString& Mode)
{
	if (Off()) return;
	TArray<XeniaTelemetry::FKV> F = { { TEXT("mode"), Mode }, { TEXT("since_launch_s"), FString::Printf(TEXT("%.2f"), FPlatformTime::Seconds() - GStartTime) } };
	if (GTravelT0 > 0.0) { F.Add(XeniaTelemetry::FKV(TEXT("load_s"), FString::Printf(TEXT("%.2f"), FPlatformTime::Seconds() - GTravelT0))); GTravelT0 = -1.0; }
	Event(TEXT("map_ready"), F);
}

void Frame(float Dt, const FString& Mode)
{
	if (!GStarted || Dt <= 0.f || Dt > 5.f) return;
	if (Mode != GMode) { EmitPerf(); GMode = Mode; }
	GFrames.Add(Dt * 1000.f);
	if (Dt > 0.05f) ++GHitches;
	if ((GWindowT += Dt) >= 60.f) EmitPerf();
}

void Flush()
{
	if (!GStarted || GEnded) return;
	GEnded = true;
	EmitPerf();
	Event(TEXT("session_end"), { { TEXT("minutes"), FString::Printf(TEXT("%.1f"), (FPlatformTime::Seconds() - GSessionT0) / 60.0) } });
}
}
