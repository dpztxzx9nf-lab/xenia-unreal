#include "XeniaSettings.h"
#include "Engine/Engine.h"
#include "GameFramework/GameUserSettings.h"
#include "AudioDeviceHandle.h"
#include "AudioDevice.h"
#include "Misc/ConfigCacheIni.h"

namespace
{
	const TCHAR* Sec = TEXT("/Script/Xenia.XeniaSettings");

	struct FState
	{
		bool bLoaded = false;
		float Sens = 1.f, Vol = 1.f;
		FKey Keys[XeniaSettings::NumActions];
		uint32 Ver = 1;
	};
	FState& St()
	{
		static FState S;
		if (!S.bLoaded)
		{
			S.bLoaded = true;
			for (int32 i = 0; i < XeniaSettings::NumActions; ++i) S.Keys[i] = XeniaSettings::DefaultKey(i);
			if (GConfig)
			{
				float F;
				if (GConfig->GetFloat(Sec, TEXT("Sensitivity"), F, GGameUserSettingsIni)) S.Sens = FMath::Clamp(F, 0.2f, 3.f);
				if (GConfig->GetFloat(Sec, TEXT("Volume"), F, GGameUserSettingsIni)) S.Vol = FMath::Clamp(F, 0.f, 1.f);
				for (int32 i = 0; i < XeniaSettings::NumActions; ++i)
				{
					FString V;
					if (GConfig->GetString(Sec, *FString::Printf(TEXT("Key_%s"), XeniaSettings::ActionName(i)), V, GGameUserSettingsIni) && !V.IsEmpty())
					{
						const FKey K(*V);
						FString Why;
						if (K.IsValid() && XeniaSettings::CanBind(K, Why)) S.Keys[i] = K;
					}
				}
			}
		}
		return S;
	}
	void Save()
	{
		if (GConfig) GConfig->Flush(false, GGameUserSettingsIni);
	}
	UGameUserSettings* GUS() { return GEngine ? GEngine->GetGameUserSettings() : nullptr; }
}

namespace XeniaSettings
{
const TCHAR* ActionName(int32 A)
{
	static const TCHAR* N[NumActions] = { TEXT("Jump"), TEXT("Sprint"), TEXT("Mining beam (alt)"), TEXT("Build mode"), TEXT("Base menu / interact"), TEXT("Rotate piece"), TEXT("Remove piece"), TEXT("Controls card") };
	return N[FMath::Clamp(A, 0, (int32)NumActions - 1)];
}

FKey DefaultKey(int32 A)
{
	switch (A)
	{
	case Jump: return EKeys::SpaceBar;
	case Sprint: return EKeys::LeftShift;
	case Beam: return EKeys::E;
	case Build: return EKeys::B;
	case Interact: return EKeys::F;
	case Rotate: return EKeys::R;
	case Remove: return EKeys::X;
	default: return EKeys::H;
	}
}

FKey GetKey(int32 A) { return St().Keys[FMath::Clamp(A, 0, (int32)NumActions - 1)]; }
FString KeyLabel(int32 A) { return GetKey(A).GetDisplayName().ToString(); }
uint32 KeysVersion() { return St().Ver; }

bool CanBind(const FKey& K, FString& Why)
{
	if (!K.IsValid() || K.IsGamepadKey() || K.IsMouseButton() || K.IsAxis1D() || K.IsAxis2D()) { Why = TEXT("Pick a keyboard key."); return false; }
	if (K == EKeys::Escape || K == EKeys::Tab || K == EKeys::M || K == EKeys::W || K == EKeys::A || K == EKeys::S || K == EKeys::D || K == EKeys::Q)
	{ Why = FString::Printf(TEXT("%s is used by the game (menu, scores, map, movement, piece picker)."), *K.GetDisplayName().ToString()); return false; }
	return true;
}

void SetKey(int32 A, const FKey& K)
{
	A = FMath::Clamp(A, 0, (int32)NumActions - 1);
	FState& S = St();
	const FKey Old = S.Keys[A];
	for (int32 i = 0; i < NumActions; ++i) if (i != A && S.Keys[i] == K) S.Keys[i] = Old;   // swap
	S.Keys[A] = K;
	++S.Ver;
	if (GConfig)
		for (int32 i = 0; i < NumActions; ++i) GConfig->SetString(Sec, *FString::Printf(TEXT("Key_%s"), ActionName(i)), *S.Keys[i].ToString(), GGameUserSettingsIni);
	Save();
}

void ResetKeys()
{
	FState& S = St();
	for (int32 i = 0; i < NumActions; ++i) S.Keys[i] = DefaultKey(i);
	++S.Ver;
	if (GConfig)
		for (int32 i = 0; i < NumActions; ++i) GConfig->SetString(Sec, *FString::Printf(TEXT("Key_%s"), ActionName(i)), *S.Keys[i].ToString(), GGameUserSettingsIni);
	Save();
}

float Sensitivity() { return St().Sens; }
void SetSensitivity(float V) { St().Sens = FMath::Clamp(V, 0.2f, 3.f); if (GConfig) GConfig->SetFloat(Sec, TEXT("Sensitivity"), St().Sens, GGameUserSettingsIni); Save(); }

float Volume() { return St().Vol; }
void SetVolume(float V)
{
	St().Vol = FMath::Clamp(V, 0.f, 1.f);
	if (GConfig) GConfig->SetFloat(Sec, TEXT("Volume"), St().Vol, GGameUserSettingsIni);
	Save();
	if (GEngine) { FAudioDeviceHandle D = GEngine->GetMainAudioDevice(); if (D.IsValid()) D->SetTransientPrimaryVolume(St().Vol); }
}

int32 Quality() { UGameUserSettings* G = GUS(); return G ? FMath::Clamp(G->GetOverallScalabilityLevel(), 0, 3) : 2; }
void SetQuality(int32 L)
{
	if (UGameUserSettings* G = GUS()) { G->SetOverallScalabilityLevel(FMath::Clamp(L, 0, 3)); G->ApplySettings(false); G->SaveSettings(); }
}

int32 WindowMode()
{
	UGameUserSettings* G = GUS();
	if (!G) return 1;
	switch (G->GetFullscreenMode()) { case EWindowMode::Fullscreen: return 0; case EWindowMode::WindowedFullscreen: return 1; default: return 2; }
}
void SetWindowMode(int32 M)
{
	UGameUserSettings* G = GUS();
	if (!G) return;
	const FIntPoint Desk = G->GetDesktopResolution();
	if (M == 2) G->SetScreenResolution(FIntPoint(FMath::Min(Desk.X, 1600), FMath::Min(Desk.Y, 900)));
	else G->SetScreenResolution(Desk);
	G->SetFullscreenMode(M == 0 ? EWindowMode::Fullscreen : (M == 1 ? EWindowMode::WindowedFullscreen : EWindowMode::Windowed));
	G->ApplySettings(false); G->SaveSettings();
}

bool VSync() { UGameUserSettings* G = GUS(); return G && G->IsVSyncEnabled(); }
void SetVSync(bool b) { if (UGameUserSettings* G = GUS()) { G->SetVSyncEnabled(b); G->ApplySettings(false); G->SaveSettings(); } }

void ApplyStartup() { SetVolume(Volume()); }
}
