#pragma once
#include "CoreMinimal.h"

// Client-side event log (v0.7): JSON lines in Saved/Telemetry/events-YYYY-MM-DD.jsonl on the player's own PC (14 days
// kept). Nothing is sent anywhere. Records the session (version, CPU/GPU, resolution, settings), load times, frame-time
// health once a minute (average fps, 1% low, hitches), joins and connection failures, deaths and update checks.
// Each event is also logged as "XeniaTelemetry <name> {...}" so automated runs can read it from the log.
namespace XeniaTelemetry
{
	struct FKV { FString K, V; FKV(const FString& InK, const FString& InV) : K(InK), V(InV) {} };
	XENIA_API void Event(const FString& Name, const TArray<FKV>& Fields = TArray<FKV>());
	XENIA_API void SessionStart();                       // once per run (first local player controller)
	XENIA_API void MapReady(const FString& Mode);        // a map finished loading (seconds since launch / since travel)
	XENIA_API void TravelStarted();
	XENIA_API void Frame(float Dt, const FString& Mode); // every rendered frame (HUD); emits "perf" every 60 s
	XENIA_API void Flush();                              // write the partial perf window + session_end
	XENIA_API FString FilePath();
}
