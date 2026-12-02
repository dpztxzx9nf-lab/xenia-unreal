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
	bool TelStarted = false, TelEnded = false;
	double TelSessionT0 = 0.0, TelTravelT0 = -1.0;
	FString TelSession;
	TArray<float> TelFrames; float TelWindowT = 0.f; int32 TelHitches = 0; FString TelMode;

	FString TelEsc(const FString& S) { return S.Replace(TEXT("\\"), TEXT("\\\\")).Replace(TEXT("\""), TEXT("\\\"")).Replace(TEXT("\n"), TEXT(" ")).Replace(TEXT("\r"), TEXT(" ")); }
	bool TelOff()
	{
		const TCHAR* C = FCommandLine::Get();
		if (FParse::Param(C, TEXT("XeniaTelemetryTest"))) return false;
		// the server has its own health line; automated runs on a test profile don't write into the player's log
		return Xenia::IsServerProcess() || FParse::Param(C, TEXT("XeniaNoTelemetry")) || FString(C).Contains(TEXT("-XeniaProfile="));
	}

	void TelEmitPerf()
	{
		if (TelFrames.Num() < 30) { TelFrames.Reset(); TelWindowT = 0.f; TelHitches = 0; return; }
		TArray<float> S = TelFrames; S.Sort();
		double Sum = 0.0; for (float F : S) Sum += F;
		const float Avg = Sum / S.Num();
		const float P99 = S[FMath::Clamp(FMath::FloorToInt(S.Num() * 0.99f), 0, S.Num() - 1)];
		XeniaTelemetry::Event(TEXT("perf"), {
			{ TEXT("mode"), TelMode },
			{ TEXT("frames"), FString::FromInt(S.Num()) },
			{ TEXT("avg_fps"), FString::Printf(TEXT("%.1f"), 1000.f / FMath::Max(Avg, 0.01f)) },
			{ TEXT("low1_fps"), FString::Printf(TEXT("%.1f"), 1000.f / FMath::Max(P99, 0.01f)) },
			{ TEXT("avg_ms"), FString::Printf(TEXT("%.2f"), Avg) },
			{ TEXT("max_ms"), FString::Printf(TEXT("%.1f"), S.Last()) },
			{ TEXT("hitches_50ms"), FString::FromInt(TelHitches) } });
		TelFrames.Reset(); TelWindowT = 0.f; TelHitches = 0;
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
	if (TelOff()) return;
	FString J = FString::Printf(TEXT("{\"t\":\"%s\",\"ev\":\"%s\",\"v\":\"%s\",\"session\":\"%s\",\"s\":%.1f"),
		*FDateTime::UtcNow().ToIso8601(), *TelEsc(Name), Xenia::Version, *TelSession, TelSessionT0 > 0.0 ? FPlatformTime::Seconds() - TelSessionT0 : 0.0);
	for (const FKV& F : Fields) J += FString::Printf(TEXT(",\"%s\":\"%s\""), *TelEsc(F.K), *TelEsc(F.V));
	J += TEXT("}");
	UE_LOG(LogXeniaTelemetry, Log, TEXT("XeniaTelemetry %s %s"), *Name, *J);
	FFileHelper::SaveStringToFile(J + LINE_TERMINATOR, *FilePath(), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
}

void SessionStart()
{
	if (TelStarted || TelOff()) return;
	TelStarted = true;
	TelSessionT0 = FPlatformTime::Seconds();
	TelSession = FGuid::NewGuid().ToString(EGuidFormats::Short);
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

void TravelStarted() { TelTravelT0 = FPlatformTime::Seconds(); }

void MapReady(const FString& Mode)
{
	if (TelOff()) return;
	TArray<XeniaTelemetry::FKV> F = { { TEXT("mode"), Mode }, { TEXT("since_launch_s"), FString::Printf(TEXT("%.2f"), FPlatformTime::Seconds() - GStartTime) } };
	if (TelTravelT0 > 0.0) { F.Add(XeniaTelemetry::FKV(TEXT("load_s"), FString::Printf(TEXT("%.2f"), FPlatformTime::Seconds() - TelTravelT0))); TelTravelT0 = -1.0; }
	Event(TEXT("map_ready"), F);
}

void Frame(float Dt, const FString& Mode)
{
	if (!TelStarted || Dt <= 0.f || Dt > 5.f) return;
	if (Mode != TelMode) { TelEmitPerf(); TelMode = Mode; }
	TelFrames.Add(Dt * 1000.f);
	if (Dt > 0.05f) ++TelHitches;
	if ((TelWindowT += Dt) >= 60.f) TelEmitPerf();
}

void Flush()
{
	if (!TelStarted || TelEnded) return;
	TelEnded = true;
	TelEmitPerf();
	Event(TEXT("session_end"), { { TEXT("minutes"), FString::Printf(TEXT("%.1f"), (FPlatformTime::Seconds() - TelSessionT0) / 60.0) } });
}
}
