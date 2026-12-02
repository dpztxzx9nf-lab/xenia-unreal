#pragma once
#include "CoreMinimal.h"

// Automatic game updates (v0.7). On the main menu the game asks GitHub for the newest Xenia release. When it's newer than
// this build it hands over to XeniaUpdate.ps1 (shipped next to Xenia.exe): the script waits for the game to close,
// downloads the release zip, checks it against the release's .sha256 file, swaps the new build into this folder and starts
// Xenia again. Nobody swaps zips by hand. Free: GitHub releases + Windows' own PowerShell, curl and tar.
//   -XeniaNoUpdate            never check (automated tests turn it off this way, as does any -Xenia*Test run)
//   -XeniaUpdateFeed=<url>    ask another "latest release" JSON (tests)
//   -XeniaUpdateDryRun        do everything except start the script / quit (logs the command line)
namespace XeniaUpdate
{
	enum class EState : uint8 { Idle, Checking, UpToDate, Found, Starting, Failed, Manual };
	XENIA_API void StartCheck();          // once per run (main menu); no-op on the server, in tests and in the editor
	XENIA_API void Tick(float Dt);        // menu: counts down and starts the update
	XENIA_API EState State();
	XENIA_API FString StatusText();       // one line for the main menu ("" when there's nothing to say)
	// helpers (also used by the automated test)
	XENIA_API int32 CompareVersions(const FString& A, const FString& B);   // <0 if A is older than B ("v0.7" == "0.7")
	XENIA_API bool ParseLatest(const FString& Json, FString& OutTag, FString& OutZipUrl, FString& OutShaUrl);
	XENIA_API FString ScriptPath();
	XENIA_API FString BuildCommandLine(const FString& Tag, const FString& ZipUrl, const FString& ShaUrl);
}
