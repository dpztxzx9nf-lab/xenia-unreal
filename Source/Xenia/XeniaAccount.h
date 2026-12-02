#pragma once
#include "CoreMinimal.h"

// Xenia player account on this PC (client side). Passwordless: email -> 6-digit code -> signed in. The refresh token is
// stored per Windows user (DPAPI-protected) and never shown or logged; each launch trades it for a short game ticket.
namespace XeniaAccount
{
	struct FDevice { FString Id, Label; int64 LastSeenMs = 0; bool bCurrent = false; };

	XENIA_API void Load();                         // once at startup: read the saved device token
	XENIA_API bool IsSignedIn();
	XENIA_API bool IsBusy();
	XENIA_API const FString& Name();
	XENIA_API const FString& EmailHint();
	XENIA_API const FString& Status();             // last plain-English result or error ("" = nothing to say)
	XENIA_API bool NeedName();                     // first sign-in: ask for a player name, then Verify again with it
	XENIA_API const TArray<FDevice>& Devices();
	XENIA_API uint32 Version();                    // bumps on every change (menus re-layout)

	using FDone = TFunction<void(bool bOk)>;
	XENIA_API void RequestCode(const FString& Email, FDone Done = nullptr);
	XENIA_API void Verify(const FString& Email, const FString& Code, const FString& NewName, FDone Done = nullptr);
	XENIA_API void GetTicket(TFunction<void(bool bOk, const FString& Ticket)> Done);   // refresh -> fresh game ticket
	XENIA_API void SetName(const FString& NewName, FDone Done = nullptr);
	XENIA_API void RequestEmailChange(const FString& NewEmail, FDone Done = nullptr);
	XENIA_API void ConfirmEmailChange(const FString& NewEmail, const FString& Code, FDone Done = nullptr);
	XENIA_API void FetchDevices(FDone Done = nullptr);
	XENIA_API void RevokeDevice(const FString& Id, FDone Done = nullptr);
	XENIA_API void SignOut(FDone Done = nullptr);
	XENIA_API void SignOutEverywhere(FDone Done = nullptr);
	// automated tests only: against a LOCAL dev accounts service (which hands the code back) sign in without typing.
	// A real service never returns the code, so this simply fails there.
	XENIA_API void DevAutoSignIn(const FString& Email, const FString& Name, FDone Done = nullptr);
}

// Server side: checks a game ticket offline (HMAC-SHA1 with the key the accounts service shares with the server).
namespace XeniaTicket
{
	XENIA_API bool Check(const FString& Ticket, FString& OutAccountId, FString& OutName, FString& OutWhy);
}
