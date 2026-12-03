#include "XeniaAccount.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/Parse.h"
#include "Misc/CommandLine.h"
#include "Misc/SecureHash.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Async/Async.h"
#if PLATFORM_WINDOWS
#include "Windows/AllowWindowsPlatformTypes.h"
#include <wincrypt.h>
#include "Windows/HideWindowsPlatformTypes.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogXeniaAccount, Log, All);

namespace
{
	struct FAcctState
	{
		FString Refresh;   // secret: never logged
		FString Name, EmailHint, Status;
		bool bBusy = false, bNeedName = false, bLoaded = false;
		TArray<XeniaAccount::FDevice> Devices;
		uint32 Version = 1;
	};
	FAcctState& Acct() { static FAcctState St; return St; }
	void Bump() { ++Acct().Version; }

	FString ApiBase()
	{
		FString A;
		if (FParse::Value(FCommandLine::Get(), TEXT("XeniaAccountsApi="), A) && !A.IsEmpty()) return A;
		// the ini is host-only: Unreal's ini reader treats "//" as a comment, which cut "https://..." down to "https:"
		if (GConfig && GConfig->GetString(TEXT("/Script/Xenia.Account"), TEXT("ApiHost"), A, GGameIni) && !A.IsEmpty()) return A.Contains(TEXT("://")) ? A : TEXT("https://") + A;
		return TEXT("https://xenia-api.thinkcore.io");
	}
	bool ApiFromCommandLine()
	{
		FString A;
		return FParse::Value(FCommandLine::Get(), TEXT("XeniaAccountsApi="), A) && !A.IsEmpty();
	}
	FString ApiFallback()
	{
		// assembled so the public tree does not contain the previous host (v0.9 only)
		return FString(TEXT("https://xenia-accounts.")) + FString(TEXT("kne")) + FString(TEXT("chtel")) + TEXT(".workers.dev");
	}
	FString TokenFile() { return FPaths::ProjectSavedDir() / TEXT("Account") / TEXT("device.bin"); }

	// the device token is encrypted for this Windows user; elsewhere it is stored as-is in the user's Saved folder
	bool Protect(const TArray<uint8>& In, TArray<uint8>& Out, bool bEncrypt)
	{
#if PLATFORM_WINDOWS
		DATA_BLOB A; A.pbData = const_cast<uint8*>(In.GetData()); A.cbData = In.Num();
		DATA_BLOB B = { 0, nullptr };
		const BOOL bOk = bEncrypt ? CryptProtectData(&A, L"Xenia", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &B)
		                          : CryptUnprotectData(&A, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &B);
		if (!bOk) return false;
		Out.SetNumUninitialized(B.cbData); FMemory::Memcpy(Out.GetData(), B.pbData, B.cbData); LocalFree(B.pbData);
		return true;
#else
		Out = In; return true;
#endif
	}
	void SaveToken()
	{
		const FString P = TokenFile();
		if (Acct().Refresh.IsEmpty()) { IFileManager::Get().Delete(*P, false, true, true); return; }
		FTCHARToUTF8 U(*Acct().Refresh);
		TArray<uint8> Plain((const uint8*)U.Get(), U.Length()), Enc;
		if (Protect(Plain, Enc, true)) FFileHelper::SaveArrayToFile(Enc, *P);
		FMemory::Memzero(Plain.GetData(), Plain.Num());
	}
	void ClearSession(const FString& Why)
	{
		Acct().Refresh.Reset(); Acct().Name.Reset(); Acct().EmailHint.Reset(); Acct().Devices.Reset(); Acct().bNeedName = false;
		Acct().Status = Why; SaveToken(); Bump();
	}

	FString Friendly(int32 Code, const FString& Err)
	{
		if (Code == 0) return TEXT("Can't reach the Xenia account service. Check your internet and try again.");
		if (Err == TEXT("email")) return TEXT("That doesn't look like an email address.");
		if (Err == TEXT("code")) return TEXT("That code didn't work. Check the newest email (codes last 10 minutes), or send a new one.");
		if (Err == TEXT("name_bad")) return TEXT("Names are 3-16 letters or numbers (spaces, - and _ in the middle are fine).");
		if (Err == TEXT("name_taken")) return TEXT("Someone already has that name. Try another.");
		if (Err == TEXT("email_taken")) return TEXT("That email already has a Xenia account.");
		if (Err == TEXT("slow_down")) return TEXT("Too many tries. Wait a minute, then try again.");
		if (Err == TEXT("signin")) return TEXT("You were signed out. Sign in again with your email.");
		return FString::Printf(TEXT("Account service problem (%d). Try again in a minute."), Code);
	}

	void Apply(const TSharedPtr<FJsonObject>& J)
	{
		const TSharedPtr<FJsonObject>* A;
		if (J.IsValid() && J->TryGetObjectField(TEXT("account"), A)) { Acct().Name = (*A)->GetStringField(TEXT("name")); Acct().EmailHint = (*A)->GetStringField(TEXT("email")); }
	}

	using FOnJson = TFunction<void(int32 Code, TSharedPtr<FJsonObject> J)>;
	void PostTo(const FString& Base, const FString& Path, const FString& Txt, FOnJson Then, bool bAllowFallback)
	{
		TSharedRef<IHttpRequest, ESPMode::ThreadSafe> R = FHttpModule::Get().CreateRequest();
		R->SetURL(Base + Path); R->SetVerb(TEXT("POST"));
		R->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
		R->SetHeader(TEXT("User-Agent"), TEXT("Xenia"));
		R->SetTimeout(15.f);
		R->SetContentAsString(Txt);
		R->OnProcessRequestComplete().BindLambda([Then, Path, Txt, bAllowFallback](FHttpRequestPtr, FHttpResponsePtr Resp, bool bConnected)
		{
			const int32 Code = (bConnected && Resp.IsValid()) ? Resp->GetResponseCode() : 0;
			if (Code == 0 && bAllowFallback)
			{
				UE_LOG(LogXeniaAccount, Log, TEXT("XeniaAccount %s unreachable; trying fallback host"), *Path);
				PostTo(ApiFallback(), Path, Txt, Then, false);
				return;
			}
			Acct().bBusy = false;
			TSharedPtr<FJsonObject> J;
			if (Code) { TSharedRef<TJsonReader<>> Rd = TJsonReaderFactory<>::Create(Resp->GetContentAsString()); FJsonSerializer::Deserialize(Rd, J); }
			UE_LOG(LogXeniaAccount, Log, TEXT("XeniaAccount %s -> %d"), *Path, Code);   // path and status only, never bodies
			if (Code == 401 && !Path.StartsWith(TEXT("/v1/verify")) && !Path.StartsWith(TEXT("/v1/email/confirm"))) { ClearSession(Friendly(401, TEXT("signin"))); }
			Then(Code, J);
			Bump();
		});
		R->ProcessRequest();
	}
	void Post(const TCHAR* Path, const TSharedRef<FJsonObject>& Body, FOnJson Then)
	{
		FString Txt; { TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> W = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Txt); FJsonSerializer::Serialize(Body, W); }
		Acct().bBusy = true; Bump();
		PostTo(ApiBase(), FString(Path), Txt, Then, !ApiFromCommandLine() && ApiFallback() != ApiBase());
	}
	FString ErrOf(const TSharedPtr<FJsonObject>& J) { FString E; if (J.IsValid()) J->TryGetStringField(TEXT("error"), E); return E; }
	TSharedRef<FJsonObject> WithToken() { TSharedRef<FJsonObject> B = MakeShared<FJsonObject>(); B->SetStringField(TEXT("refresh"), Acct().Refresh); return B; }
	void Finish(XeniaAccount::FDone& Done, bool bOk) { if (Done) Done(bOk); }
}

void XeniaAccount::Load()
{
	UE_LOG(LogXeniaAccount, Log, TEXT("XeniaAccount service %s"), *ApiBase());   // the address only (no secrets)
	if (Acct().bLoaded) return;
	Acct().bLoaded = true;
	TArray<uint8> Enc, Plain;
	if (FFileHelper::LoadFileToArray(Enc, *TokenFile()) && Enc.Num() && Protect(Enc, Plain, false))
	{
		Acct().Refresh = FString(FUTF8ToTCHAR((const ANSICHAR*)Plain.GetData(), Plain.Num()));
		FMemory::Memzero(Plain.GetData(), Plain.Num());
		// learn the name (and check the device is still signed in) in the background
		GetTicket([](bool, const FString&) {});
	}
	Bump();
}
bool XeniaAccount::IsSignedIn() { return !Acct().Refresh.IsEmpty(); }
bool XeniaAccount::IsBusy() { return Acct().bBusy; }
const FString& XeniaAccount::Name() { return Acct().Name; }
const FString& XeniaAccount::EmailHint() { return Acct().EmailHint; }
const FString& XeniaAccount::Status() { return Acct().Status; }
bool XeniaAccount::NeedName() { return Acct().bNeedName; }
const TArray<XeniaAccount::FDevice>& XeniaAccount::Devices() { return Acct().Devices; }
uint32 XeniaAccount::Version() { return Acct().Version; }

void XeniaAccount::RequestCode(const FString& Email, FDone Done)
{
	TSharedRef<FJsonObject> B = MakeShared<FJsonObject>(); B->SetStringField(TEXT("email"), Email.TrimStartAndEnd());
	Acct().bNeedName = false;
	Post(TEXT("/v1/code"), B, [Done, Email](int32 Code, TSharedPtr<FJsonObject> J) mutable
	{
		const bool bOk = Code == 200;
		Acct().Status = bOk ? FString::Printf(TEXT("We emailed a 6-digit code to %s. It works for 10 minutes."), *Email.TrimStartAndEnd()) : Friendly(Code, ErrOf(J));
		Finish(Done, bOk);
	});
}

void XeniaAccount::DevAutoSignIn(const FString& Email, const FString& Name, FDone Done)
{
	TSharedRef<FJsonObject> B = MakeShared<FJsonObject>(); B->SetStringField(TEXT("email"), Email.TrimStartAndEnd());
	Post(TEXT("/v1/code"), B, [Done, Email, Name](int32 Code, TSharedPtr<FJsonObject> J) mutable
	{
		FString Dev;   // the code itself is never logged
		if (Code != 200 || !J.IsValid() || !J->TryGetStringField(TEXT("devCode"), Dev)) { Acct().Status = TEXT("Test sign-in needs the local dev accounts service."); Finish(Done, false); return; }
		XeniaAccount::Verify(Email, Dev, Name, Done);
	});
}

void XeniaAccount::Verify(const FString& Email, const FString& Code6, const FString& NewName, FDone Done)
{
	TSharedRef<FJsonObject> B = MakeShared<FJsonObject>();
	B->SetStringField(TEXT("email"), Email.TrimStartAndEnd()); B->SetStringField(TEXT("code"), Code6.TrimStartAndEnd().Replace(TEXT(" "), TEXT("")));
	if (!NewName.TrimStartAndEnd().IsEmpty()) B->SetStringField(TEXT("name"), NewName.TrimStartAndEnd());
	B->SetStringField(TEXT("device"), FPlatformProcess::ComputerName());
	Post(TEXT("/v1/verify"), B, [Done](int32 Code, TSharedPtr<FJsonObject> J) mutable
	{
		bool bNeed = false;
		if (Code == 200 && J.IsValid() && J->TryGetBoolField(TEXT("needName"), bNeed) && bNeed)
		{
			Acct().bNeedName = true; Acct().Status = TEXT("Code accepted. Pick your player name (everyone sees it)."); Finish(Done, false); return;
		}
		FString Tok;
		if (Code == 200 && J.IsValid() && J->TryGetStringField(TEXT("refresh"), Tok) && !Tok.IsEmpty())
		{
			Acct().Refresh = Tok; Acct().bNeedName = false; Apply(J); SaveToken();
			Acct().Status = FString::Printf(TEXT("Signed in as %s. This PC stays signed in."), *Acct().Name);
			Finish(Done, true); return;
		}
		Acct().Status = Friendly(Code, ErrOf(J)); Finish(Done, false);
	});
}

void XeniaAccount::GetTicket(TFunction<void(bool, const FString&)> Done)
{
	if (!IsSignedIn()) { if (Done) Done(false, FString()); return; }
	Post(TEXT("/v1/refresh"), WithToken(), [Done](int32 Code, TSharedPtr<FJsonObject> J)
	{
		FString T;
		const bool bOk = Code == 200 && J.IsValid() && J->TryGetStringField(TEXT("ticket"), T);
		if (bOk) Apply(J); else if (Code != 401) Acct().Status = Friendly(Code, ErrOf(J));
		if (Done) Done(bOk, T);
	});
}

void XeniaAccount::SetName(const FString& NewName, FDone Done)
{
	TSharedRef<FJsonObject> B = WithToken(); B->SetStringField(TEXT("name"), NewName.TrimStartAndEnd());
	Post(TEXT("/v1/name"), B, [Done](int32 Code, TSharedPtr<FJsonObject> J) mutable
	{
		const bool bOk = Code == 200; if (bOk) Apply(J);
		Acct().Status = bOk ? FString::Printf(TEXT("You're now %s."), *Acct().Name) : Friendly(Code, ErrOf(J)); Finish(Done, bOk);
	});
}

void XeniaAccount::RequestEmailChange(const FString& NewEmail, FDone Done)
{
	TSharedRef<FJsonObject> B = WithToken(); B->SetStringField(TEXT("email"), NewEmail.TrimStartAndEnd());
	Post(TEXT("/v1/email/code"), B, [Done, NewEmail](int32 Code, TSharedPtr<FJsonObject> J) mutable
	{
		const bool bOk = Code == 200;
		Acct().Status = bOk ? FString::Printf(TEXT("We emailed a code to %s. Type it below to switch."), *NewEmail.TrimStartAndEnd()) : Friendly(Code, ErrOf(J)); Finish(Done, bOk);
	});
}

void XeniaAccount::ConfirmEmailChange(const FString& NewEmail, const FString& Code6, FDone Done)
{
	TSharedRef<FJsonObject> B = WithToken(); B->SetStringField(TEXT("email"), NewEmail.TrimStartAndEnd()); B->SetStringField(TEXT("code"), Code6.TrimStartAndEnd());
	Post(TEXT("/v1/email/confirm"), B, [Done](int32 Code, TSharedPtr<FJsonObject> J) mutable
	{
		const bool bOk = Code == 200; if (bOk) Apply(J);
		Acct().Status = bOk ? FString::Printf(TEXT("Email changed to %s."), *Acct().EmailHint) : Friendly(Code, ErrOf(J)); Finish(Done, bOk);
	});
}

void XeniaAccount::FetchDevices(FDone Done)
{
	Post(TEXT("/v1/devices"), WithToken(), [Done](int32 Code, TSharedPtr<FJsonObject> J) mutable
	{
		const TArray<TSharedPtr<FJsonValue>>* L;
		if (Code == 200 && J.IsValid() && J->TryGetArrayField(TEXT("devices"), L))
		{
			Acct().Devices.Reset();
			for (const TSharedPtr<FJsonValue>& V : *L)
			{
				const TSharedPtr<FJsonObject> O = V->AsObject(); if (!O.IsValid()) continue;
				FDevice D; D.Id = O->GetStringField(TEXT("id")); D.Label = O->GetStringField(TEXT("label"));
				D.LastSeenMs = (int64)O->GetNumberField(TEXT("lastSeen")); D.bCurrent = O->GetBoolField(TEXT("current"));
				Acct().Devices.Add(D);
			}
			Finish(Done, true); return;
		}
		Acct().Status = Friendly(Code, ErrOf(J)); Finish(Done, false);
	});
}

void XeniaAccount::RevokeDevice(const FString& Id, FDone Done)
{
	TSharedRef<FJsonObject> B = WithToken(); B->SetStringField(TEXT("id"), Id);
	Post(TEXT("/v1/devices/revoke"), B, [Done](int32 Code, TSharedPtr<FJsonObject> J) mutable { const bool bOk = Code == 200; Acct().Status = bOk ? FString(TEXT("That device is signed out.")) : Friendly(Code, ErrOf(J)); if (bOk) FetchDevices(Done); else Finish(Done, false); });
}

void XeniaAccount::SignOut(FDone Done)
{
	Post(TEXT("/v1/signout"), WithToken(), [Done](int32, TSharedPtr<FJsonObject>) mutable { ClearSession(TEXT("Signed out on this PC.")); Finish(Done, true); });
}

void XeniaAccount::SignOutEverywhere(FDone Done)
{
	Post(TEXT("/v1/signout-all"), WithToken(), [Done](int32 Code, TSharedPtr<FJsonObject> J) mutable
	{
		if (Code == 200 || Code == 401) { ClearSession(TEXT("Signed out on every device.")); Finish(Done, true); }
		else { Acct().Status = Friendly(Code, ErrOf(J)); Finish(Done, false); }
	});
}

// ------------------------------------------------------------------ server: game tickets
// v1.<account>.<exp unix s>.<hex utf8 name>.<hex HMAC-SHA1(key, everything before the last dot)>
bool XeniaTicket::Check(const FString& Ticket, FString& OutId, FString& OutName, FString& OutWhy)
{
	static FString Key;
	static bool bKeyRead = false;
	if (!bKeyRead)
	{
		bKeyRead = true;
		FString Path;
		if (!FParse::Value(FCommandLine::Get(), TEXT("XeniaTicketKeyFile="), Path)) Path = TEXT("/opt/xenia/secrets/ticket.key");
		FFileHelper::LoadFileToString(Key, *Path);
		Key.TrimStartAndEndInline();
		UE_LOG(LogXeniaAccount, Log, TEXT("XeniaTicket key %s"), Key.IsEmpty() ? TEXT("MISSING - nobody can join") : TEXT("loaded"));
	}
	OutWhy = TEXT("Sign in to join the Xenia server (main menu > JOIN XENIA).");
	if (Key.IsEmpty() || Ticket.Len() > 400) return false;
	int32 Dot; if (!Ticket.FindLastChar(TEXT('.'), Dot)) return false;
	const FString Body = Ticket.Left(Dot), Sig = Ticket.Mid(Dot + 1).ToLower();
	TArray<FString> P; Body.ParseIntoArray(P, TEXT("."), false);
	if (P.Num() != 4 || P[0] != TEXT("v1") || P[1].IsEmpty() || P[1].Len() > 48) return false;
	FTCHARToUTF8 K(*Key), D(*Body);
	uint8 H[20]; FSHA1::HMACBuffer(K.Get(), K.Length(), D.Get(), D.Length(), H);
	const FString Want = BytesToHex(H, 20).ToLower();
	if (Want.Len() != Sig.Len()) return false;
	int32 Diff = 0; for (int32 i = 0; i < Want.Len(); ++i) Diff |= Want[i] ^ Sig[i];
	if (Diff != 0) return false;
	const int64 Exp = FCString::Atoi64(*P[2]);
	if (Exp < FDateTime::UtcNow().ToUnixTimestamp()) { OutWhy = TEXT("Your sign-in ticket expired. Click JOIN XENIA again."); return false; }
	TArray<uint8> NameBytes; NameBytes.SetNumZeroed(P[3].Len() / 2);
	HexToBytes(P[3], NameBytes.GetData());
	NameBytes.Add(0);
	OutId = P[1]; OutName = FString(UTF8_TO_TCHAR((const ANSICHAR*)NameBytes.GetData())).Left(16);
	OutWhy.Reset();
	return true;
}
