#pragma once
#include "CoreMinimal.h"

class AXeniaPlayerController;

// Automatic game updates. v0.7/v0.8: the main menu asked GitHub for the newest Xenia release at launch.
// v0.8.1: hands-free. The running game keeps checking (every few minutes, and the moment the server announces a restart
// or a newer version), downloads the new build in the background and verifies its SHA-256 (XeniaUpdate.ps1 -Prefetch).
// When the server goes down for the update (or the game is on the menu), it shows "Updating Xenia...", applies the update
// (XeniaUpdate.ps1 -Apply; the script closes the game if it is still running, installs into a staging folder and swaps, and never relaunches after a failed copy), relaunches itself with -XeniaRejoin and joins the server again, signed in with the saved
// device session (the token only, never the password). If the server restarts with no new version, the game reconnects
// by itself with a growing wait instead of dropping to the menu. Free: GitHub releases + Windows' own PowerShell, curl, tar.
//   -XeniaNoUpdate            never check (automated tests turn it off this way, as does any -Xenia*Test run)
//   dev builds only (never in Shipping): -XeniaUpdateTest turns it on in tests, -XeniaUpdateFeed=<url> asks another
//   "latest release" JSON, -XeniaUpdateDryRun logs instead of starting the script, -XeniaTestVersion=<x.y.z> pretends
//   to be that version. The shipped game only ever asks (and downloads from) the official Xenia repo.
namespace XeniaUpdate
{
	enum class EState : uint8 { Idle, Checking, UpToDate, Found, Starting, Failed, Manual, Prefetching, Ready };
	XENIA_API void StartCheck();          // once per menu visit; starts the background checker; no-op on the server, in tests and in the editor
	XENIA_API void Tick(float Dt);        // kept for older callers (the background checker runs on its own ticker)
	XENIA_API EState State();
	XENIA_API FString StatusText();       // one line for the main menu ("" when there's nothing to say)
	XENIA_API FString MyVersion();        // this build's version ("0.8.1"); dev builds may pretend with -XeniaTestVersion=

	// ---- session continuity (v0.8.1)
	XENIA_API void NoteJoined();                              // the game is inside the server world: forget the reconnect state
	XENIA_API void NoteJoinStarted();                         // JOIN XENIA was pressed (or the automatic rejoin started)
	XENIA_API void NoteLeft();                                // the player left on purpose: never rejoin by itself
	XENIA_API void NoteServer(AXeniaPlayerController* PC, const FString& ServerVersion, int32 RestartSecs);   // from the replicated game state (-1 = no restart planned)
	XENIA_API void NoteNetFailure(int32 NetworkFailureType, const FString& Err);   // the connection dropped or was refused
	XENIA_API void OnMenuReady(AXeniaPlayerController* PC);   // the menu map is up: show Updating / Reconnecting and carry on
	XENIA_API bool OverlayActive();                           // the Updating / Reconnecting screen is showing

	// ---- helpers (pure; also used by the automated test)
	XENIA_API int32 CompareVersions(const FString& A, const FString& B);   // <0 if A is older than B ("v0.7" == "0.7")
	XENIA_API bool ParseLatest(const FString& Json, FString& OutTag, FString& OutZipUrl, FString& OutShaUrl);
	XENIA_API FString ScriptPath();
	XENIA_API FString RunnerDir();          // v0.11: %TEMP%\XeniaUpdater, outside the install folder
	XENIA_API FString RunnerScriptPath();   // the copy of XeniaUpdate.ps1 that actually runs
	XENIA_API bool PrepareRunner();         // copy the script there (true when it worked)
	XENIA_API FString BuildCommandLine(const FString& Tag, const FString& ZipUrl, const FString& ShaUrl);   // all-in-one (v0.7 style) install
	XENIA_API FString BuildCommandLineEx(const TCHAR* Mode, const FString& Tag, const FString& ZipUrl, const FString& ShaUrl, const FString& SavedDir, const FString& ArgsFile);   // Mode: "Prefetch" or "Apply"
	XENIA_API bool IsOfficialUrl(const FString& Url);         // only github.com/dpztxzx9nf-lab/xenia-unreal/releases/download/... (https)
	XENIA_API float RejoinDelay(int32 Attempt);               // seconds to wait before reconnect attempt N (0-based): 2, 3, 5, 8, 12, 20, 30, 30...
	XENIA_API bool ShouldApplyNow(bool bReady, bool bInServer, bool bConnectionLost, int32 RestartSecs, bool bServerNewer);   // when a downloaded update is installed
	XENIA_API bool NetFailureMeansWait(int32 NetworkFailureType);   // true for failures that are just a restarting or updating server
	XENIA_API FString RelaunchArgs(const FString& Cmdline, const FString& NewVersion);   // the command line for the relaunched game
	XENIA_API void SelfTest();                                // -XeniaUpdaterTest: logs "XeniaUpdaterTest PASS/FAIL ..." and "DONE pass= fail="
}
