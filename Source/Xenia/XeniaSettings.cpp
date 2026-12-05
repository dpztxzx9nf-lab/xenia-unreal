#include "XeniaSettings.h"
#include "Engine/Engine.h"
#include "GameFramework/GameUserSettings.h"
#include "GameFramework/InputSettings.h"
#include "AudioDeviceHandle.h"
#include "AudioDevice.h"
#include "Misc/ConfigCacheIni.h"

namespace
{
	const TCHAR* SettingsSec = TEXT("/Script/Xenia.XeniaSettings");
	const TCHAR* SensKeys[XeniaSettings::NumSens] = { TEXT("Sens_LookH"), TEXT("Sens_LookV"), TEXT("Sens_AdsH"), TEXT("Sens_AdsV"), TEXT("Sens_ScopeH"), TEXT("Sens_ScopeV") };

	struct FSettingsState
	{
		bool bLoaded = false;
		float Vol = 1.f, VolMusic = 1.f, VolSfx = 1.f, VolVoice = 1.f;
		float Sens[XeniaSettings::NumSens] = { 1.f, 1.f, 1.f, 1.f, 1.f, 1.f };
		int32 Curve = XeniaSettings::Exponential;
		float Inner[2] = { 0.12f, 0.10f }, Outer[2] = { 0.95f, 0.95f };
		bool bAccel = true, bInvert = false, bInvertPad = false, bRaw = true, bAdsToggle = false;
		bool bSprintToggle = false, bCrouchToggle = false, bMotionShake = false, bSubtitles = true, bHitNums = true;
		int32 HitCol = 0; float HitSz = 1.f;
		float Accel = 0.5f, PadLook = 1.f, Fov = 90.f;
		FKey Keys[XeniaSettings::NumActions];
		uint32 Ver = 1;
	};
	FSettingsState& St()
	{
		static FSettingsState S;
		if (!S.bLoaded)
		{
			const uint32 KeepVer = S.Ver + 1;
			S = FSettingsState();
			S.bLoaded = true; S.Ver = KeepVer;
			for (int32 i = 0; i < XeniaSettings::NumActions; ++i) S.Keys[i] = XeniaSettings::DefaultKey(i);
			if (GConfig)
			{
				float F; int32 I; bool B;
				if (GConfig->GetFloat(SettingsSec, TEXT("Volume"), F, GGameUserSettingsIni)) S.Vol = FMath::Clamp(F, 0.f, 1.f);
				bool bAnyNew = false;
				for (int32 i = 0; i < XeniaSettings::NumSens; ++i)
					if (GConfig->GetFloat(SettingsSec, SensKeys[i], F, GGameUserSettingsIni)) { S.Sens[i] = FMath::Clamp(F, XeniaSettings::SensMin, XeniaSettings::SensMax); bAnyNew = true; }
				// v0.5 and older had one mouse sensitivity slider: carry it over to look H/V once, then drop it
				if (GConfig->GetFloat(SettingsSec, TEXT("Sensitivity"), F, GGameUserSettingsIni))
				{
					if (!bAnyNew) { S.Sens[XeniaSettings::LookH] = S.Sens[XeniaSettings::LookV] = FMath::Clamp(F, XeniaSettings::SensMin, XeniaSettings::SensMax); for (int32 i = 0; i < 2; ++i) GConfig->SetFloat(SettingsSec, SensKeys[i], S.Sens[i], GGameUserSettingsIni); }
					GConfig->RemoveKey(SettingsSec, TEXT("Sensitivity"), GGameUserSettingsIni);
					GConfig->Flush(false, GGameUserSettingsIni);
				}
				if (GConfig->GetInt(SettingsSec, TEXT("StickCurve"), I, GGameUserSettingsIni)) S.Curve = FMath::Clamp(I, 0, (int32)XeniaSettings::NumCurves - 1);
				for (int32 k = 0; k < 2; ++k)
				{
					if (GConfig->GetFloat(SettingsSec, *FString::Printf(TEXT("DeadInner_%d"), k), F, GGameUserSettingsIni)) S.Inner[k] = FMath::Clamp(F, 0.f, 0.5f);
					if (GConfig->GetFloat(SettingsSec, *FString::Printf(TEXT("DeadOuter_%d"), k), F, GGameUserSettingsIni)) S.Outer[k] = FMath::Clamp(F, 0.5f, 1.f);
				}
				if (GConfig->GetBool(SettingsSec, TEXT("LookAccel"), B, GGameUserSettingsIni)) S.bAccel = B;
				if (GConfig->GetFloat(SettingsSec, TEXT("AccelStrength"), F, GGameUserSettingsIni)) S.Accel = FMath::Clamp(F, 0.f, 1.f);
				if (GConfig->GetBool(SettingsSec, TEXT("InvertY"), B, GGameUserSettingsIni)) S.bInvert = B;
				// Pad invert is a new key. Do not copy the old InvertY flag: that default made stick look feel upside-down.
				if (GConfig->GetBool(SettingsSec, TEXT("InvertPadY"), B, GGameUserSettingsIni)) S.bInvertPad = B; else S.bInvertPad = false;
				if (GConfig->GetBool(SettingsSec, TEXT("RawMouse"), B, GGameUserSettingsIni)) S.bRaw = B;
				if (GConfig->GetBool(SettingsSec, TEXT("AdsToggle"), B, GGameUserSettingsIni)) S.bAdsToggle = B;
				if (GConfig->GetBool(SettingsSec, TEXT("SprintToggle"), B, GGameUserSettingsIni)) S.bSprintToggle = B;
				if (GConfig->GetBool(SettingsSec, TEXT("CrouchToggle"), B, GGameUserSettingsIni)) S.bCrouchToggle = B;
				if (GConfig->GetBool(SettingsSec, TEXT("MotionAndShake"), B, GGameUserSettingsIni)) S.bMotionShake = B;
				if (GConfig->GetBool(SettingsSec, TEXT("Subtitles"), B, GGameUserSettingsIni)) S.bSubtitles = B;
				if (GConfig->GetBool(SettingsSec, TEXT("HitNumbers"), B, GGameUserSettingsIni)) S.bHitNums = B;
				if (GConfig->GetInt(SettingsSec, TEXT("HitColor"), I, GGameUserSettingsIni)) S.HitCol = FMath::Clamp(I, 0, 4);
				if (GConfig->GetFloat(SettingsSec, TEXT("HitSize"), F, GGameUserSettingsIni)) S.HitSz = FMath::Clamp(F, 0.6f, 1.6f);
				if (GConfig->GetFloat(SettingsSec, TEXT("VolMusic"), F, GGameUserSettingsIni)) S.VolMusic = FMath::Clamp(F, 0.f, 1.f);
				if (GConfig->GetFloat(SettingsSec, TEXT("VolSfx"), F, GGameUserSettingsIni)) S.VolSfx = FMath::Clamp(F, 0.f, 1.f);
				if (GConfig->GetFloat(SettingsSec, TEXT("VolVoice"), F, GGameUserSettingsIni)) S.VolVoice = FMath::Clamp(F, 0.f, 1.f);
				if (GConfig->GetFloat(SettingsSec, TEXT("PadSens"), F, GGameUserSettingsIni)) S.PadLook = FMath::Clamp(F, XeniaSettings::SensMin, XeniaSettings::SensMax);
				if (GConfig->GetFloat(SettingsSec, TEXT("FOV"), F, GGameUserSettingsIni)) S.Fov = FMath::Clamp(F, 70.f, 110.f);
				for (int32 i = 0; i < XeniaSettings::NumActions; ++i)
				{
					FString V;
					if (GConfig->GetString(SettingsSec, *FString::Printf(TEXT("Key_%s"), XeniaSettings::ActionName(i)), V, GGameUserSettingsIni) && !V.IsEmpty())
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
	void PutF(const TCHAR* K, float V) { if (GConfig) GConfig->SetFloat(SettingsSec, K, V, GGameUserSettingsIni); Save(); }
	void PutB(const TCHAR* K, bool V) { if (GConfig) GConfig->SetBool(SettingsSec, K, V, GGameUserSettingsIni); Save(); }
	void PutI(const TCHAR* K, int32 V) { if (GConfig) GConfig->SetInt(SettingsSec, K, V, GGameUserSettingsIni); Save(); }
	UGameUserSettings* GUS() { return GEngine ? GEngine->GetGameUserSettings() : nullptr; }
	void ApplyRaw() { if (UInputSettings* IS = GetMutableDefault<UInputSettings>()) IS->bEnableMouseSmoothing = !St().bRaw; }
	// Reload shares R with Rotate piece on purpose: one only works in build mode, the other only outside it
	bool SharedOk(int32 A, int32 B) { return (A == XeniaSettings::Reload && B == XeniaSettings::Rotate) || (A == XeniaSettings::Rotate && B == XeniaSettings::Reload); }
}

namespace XeniaSettings
{
const TCHAR* ActionName(int32 A)
{
	static const TCHAR* N[NumActions] = { TEXT("Jump"), TEXT("Sprint"), TEXT("Mining beam"), TEXT("Build mode"), TEXT("Base menu / interact"), TEXT("Rotate piece"), TEXT("Remove piece"), TEXT("Controls card"), TEXT("Reload"), TEXT("Melee"), TEXT("Crouch"), TEXT("Lamp") };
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
	case Reload: return EKeys::R;
	case Melee: return EKeys::V;
	case Crouch: return EKeys::LeftControl;
	case Lamp: return EKeys::L;
	default: return EKeys::H;
	}
}

FKey GetKey(int32 A) { return St().Keys[FMath::Clamp(A, 0, (int32)NumActions - 1)]; }
FString KeyLabel(int32 A) { return GetKey(A).GetDisplayName().ToString(); }
uint32 KeysVersion() { return St().Ver; }

bool CanBind(const FKey& K, FString& Why)
{
	if (!K.IsValid() || K.IsGamepadKey() || K.IsAxis1D() || K.IsAxis2D() || K.IsAnalog()) { Why = TEXT("Pick a keyboard key or a mouse button."); return false; }
	if (K == EKeys::Escape || K == EKeys::Tab || K == EKeys::M || K == EKeys::W || K == EKeys::A || K == EKeys::S || K == EKeys::D || K == EKeys::Q
		|| K == EKeys::One || K == EKeys::Two || K == EKeys::Three || K == EKeys::Four || K == EKeys::Five || K == EKeys::Six)
	{ Why = FString::Printf(TEXT("%s is used by the game (menu, inventory, map, movement, piece picker, hotbar)."), *K.GetDisplayName().ToString()); return false; }
	return true;
}

static void StoreKeys()
{
	FSettingsState& S = St();
	if (GConfig)
		for (int32 i = 0; i < NumActions; ++i) GConfig->SetString(SettingsSec, *FString::Printf(TEXT("Key_%s"), ActionName(i)), *S.Keys[i].ToString(), GGameUserSettingsIni);
	Save();
}

void SetKey(int32 A, const FKey& K)
{
	A = FMath::Clamp(A, 0, (int32)NumActions - 1);
	FSettingsState& S = St();
	const FKey Old = S.Keys[A];
	for (int32 i = 0; i < NumActions; ++i) if (i != A && S.Keys[i] == K && !SharedOk(A, i)) S.Keys[i] = Old;   // swap
	S.Keys[A] = K;
	++S.Ver;
	StoreKeys();
}

void ResetKeys()
{
	FSettingsState& S = St();
	for (int32 i = 0; i < NumActions; ++i) S.Keys[i] = DefaultKey(i);
	++S.Ver;
	StoreKeys();
}

// ---- controls
const TCHAR* SensName(int32 W)
{
	static const TCHAR* N[NumSens] = { TEXT("LOOK  HORIZONTAL"), TEXT("LOOK  VERTICAL"), TEXT("AIM (ADS)  HORIZONTAL"), TEXT("AIM (ADS)  VERTICAL"), TEXT("SCOPE  HORIZONTAL"), TEXT("SCOPE  VERTICAL") };
	return N[FMath::Clamp(W, 0, (int32)NumSens - 1)];
}
float Sens(int32 W) { return St().Sens[FMath::Clamp(W, 0, (int32)NumSens - 1)]; }
void SetSens(int32 W, float V) { W = FMath::Clamp(W, 0, (int32)NumSens - 1); St().Sens[W] = FMath::Clamp(V, SensMin, SensMax); PutF(SensKeys[W], St().Sens[W]); }
const TCHAR* CurveName(int32 C) { static const TCHAR* N[NumCurves] = { TEXT("LINEAR"), TEXT("EXPONENTIAL"), TEXT("DYNAMIC") }; return N[FMath::Clamp(C, 0, (int32)NumCurves - 1)]; }
int32 StickCurve() { return St().Curve; }
void SetStickCurve(int32 C) { St().Curve = FMath::Clamp(C, 0, (int32)NumCurves - 1); PutI(TEXT("StickCurve"), St().Curve); }
float DeadInner(int32 K) { return St().Inner[FMath::Clamp(K, 0, 1)]; }
float DeadOuter(int32 K) { return St().Outer[FMath::Clamp(K, 0, 1)]; }
void SetDeadInner(int32 K, float V) { K = FMath::Clamp(K, 0, 1); St().Inner[K] = FMath::Clamp(V, 0.f, 0.5f); PutF(*FString::Printf(TEXT("DeadInner_%d"), K), St().Inner[K]); }
void SetDeadOuter(int32 K, float V) { K = FMath::Clamp(K, 0, 1); St().Outer[K] = FMath::Clamp(V, 0.5f, 1.f); PutF(*FString::Printf(TEXT("DeadOuter_%d"), K), St().Outer[K]); }
bool LookAccel() { return St().bAccel; }
void SetLookAccel(bool b) { St().bAccel = b; PutB(TEXT("LookAccel"), b); }
float AccelStrength() { return St().Accel; }
void SetAccelStrength(float V) { St().Accel = FMath::Clamp(V, 0.f, 1.f); PutF(TEXT("AccelStrength"), St().Accel); }
bool InvertY() { return St().bInvert; }
void SetInvertY(bool b) { SetInvertMouseY(b); }
bool InvertMouseY() { return St().bInvert; }
void SetInvertMouseY(bool b) { St().bInvert = b; PutB(TEXT("InvertY"), b); }
bool InvertPadY() { return St().bInvertPad; }
void SetInvertPadY(bool b) { St().bInvertPad = b; PutB(TEXT("InvertPadY"), b); }
float MousePitchInput(float MouseY) { return InvertMouseY() ? MouseY : -MouseY; }
float PadPitchInput(float StickY) { return InvertPadY() ? -StickY : StickY; }   // Gamepad_RightY up is negative
float MouseSens() { return Sens(LookH); }
void SetMouseSens(float V)
{
	V = FMath::Clamp(V, SensMin, SensMax);
	SetSens(LookH, V); SetSens(LookV, V);
}
float PadSens() { return St().PadLook; }
void SetPadSens(float V) { St().PadLook = FMath::Clamp(V, SensMin, SensMax); PutF(TEXT("PadSens"), St().PadLook); }
bool SprintToggle() { return St().bSprintToggle; }
void SetSprintToggle(bool b) { St().bSprintToggle = b; PutB(TEXT("SprintToggle"), b); }
bool CrouchToggle() { return St().bCrouchToggle; }
void SetCrouchToggle(bool b) { St().bCrouchToggle = b; PutB(TEXT("CrouchToggle"), b); }
bool RawMouse() { return St().bRaw; }
void SetRawMouse(bool b) { St().bRaw = b; PutB(TEXT("RawMouse"), b); ApplyRaw(); }
bool AdsToggle() { return St().bAdsToggle; }
void SetAdsToggle(bool b) { St().bAdsToggle = b; ++St().Ver; PutB(TEXT("AdsToggle"), b); }

float FOV() { return St().Fov; }
void SetFOV(float V) { St().Fov = FMath::Clamp(V, 70.f, 110.f); PutF(TEXT("FOV"), St().Fov); }
bool MotionAndShake() { return St().bMotionShake; }
void SetMotionAndShake(bool b) { St().bMotionShake = b; PutB(TEXT("MotionAndShake"), b); }
float VolMaster() { return Volume(); }
float VolMusic() { return St().VolMusic; }
float VolSfx() { return St().VolSfx; }
float VolVoice() { return St().VolVoice; }
void SetVolMaster(float V) { SetVolume(V); }
void SetVolMusic(float V) { St().VolMusic = FMath::Clamp(V, 0.f, 1.f); PutF(TEXT("VolMusic"), St().VolMusic); }
void SetVolSfx(float V) { St().VolSfx = FMath::Clamp(V, 0.f, 1.f); PutF(TEXT("VolSfx"), St().VolSfx); }
void SetVolVoice(float V) { St().VolVoice = FMath::Clamp(V, 0.f, 1.f); PutF(TEXT("VolVoice"), St().VolVoice); }
bool Subtitles() { return St().bSubtitles; }
void SetSubtitles(bool b) { St().bSubtitles = b; PutB(TEXT("Subtitles"), b); }
int32 NumHitColors() { return 5; }
const TCHAR* HitColorName(int32 I) { static const TCHAR* N[5] = { TEXT("White"), TEXT("Yellow"), TEXT("Cyan"), TEXT("Magenta"), TEXT("Green") }; return N[FMath::Clamp(I, 0, 4)]; }
FLinearColor HitColorValue(int32 I) { static const FLinearColor C[5] = { FLinearColor(1, 1, 1), FLinearColor(1.f, 0.9f, 0.15f), FLinearColor(0.2f, 0.95f, 1.f), FLinearColor(1.f, 0.3f, 0.95f), FLinearColor(0.35f, 1.f, 0.4f) }; return C[FMath::Clamp(I, 0, 4)]; }
int32 HitColor() { return St().HitCol; }
void SetHitColor(int32 I) { St().HitCol = FMath::Clamp(I, 0, 4); PutI(TEXT("HitColor"), St().HitCol); }
float HitSize() { return St().HitSz; }
void SetHitSize(float V) { St().HitSz = FMath::Clamp(V, 0.6f, 1.6f); PutF(TEXT("HitSize"), St().HitSz); }
bool HitNumbers() { return St().bHitNums; }
void SetHitNumbers(bool b) { St().bHitNums = b; PutB(TEXT("HitNumbers"), b); }

void ResetControls()
{
	const FSettingsState D;
	for (int32 i = 0; i < NumSens; ++i) SetSens(i, D.Sens[i]);
	SetStickCurve(D.Curve);
	for (int32 k = 0; k < 2; ++k) { SetDeadInner(k, D.Inner[k]); SetDeadOuter(k, D.Outer[k]); }
	SetLookAccel(D.bAccel); SetAccelStrength(D.Accel);
	SetInvertMouseY(D.bInvert); SetInvertPadY(D.bInvertPad);
	SetRawMouse(D.bRaw); SetAdsToggle(D.bAdsToggle);
	SetMouseSens(1.f); SetPadSens(D.PadLook);
	SetSprintToggle(D.bSprintToggle); SetCrouchToggle(D.bCrouchToggle);
}

float CurveValue(float X, int32 C)
{
	X = FMath::Clamp(X, 0.f, 1.f);
	switch (C)
	{
	case Linear: return X;
	case Exponential: return X * X;
	default: return 0.4f * X + 0.6f * X * X * X;   // Dynamic: fine control near the centre, fast at the edge
	}
}

FVector2D ShapeStick(const FVector2D& Raw, int32 K)
{
	const float Mag = FMath::Min(1.f, Raw.Size());
	const float In = DeadInner(K), Out = FMath::Max(DeadOuter(K), In + 0.05f);
	if (Mag <= In) return FVector2D::ZeroVector;
	float M = FMath::Clamp((Mag - In) / (Out - In), 0.f, 1.f);
	if (K == LookStick) M = CurveValue(M, StickCurve());
	return Raw / FMath::Max(Raw.Size(), 1e-4f) * M;
}

void ReloadFromDisk()
{
	St().bLoaded = false;   // re-parse everything from the config cache (which mirrors GameUserSettings.ini)
	St();
}

float Volume() { return St().Vol; }
void SetVolume(float V)
{
	St().Vol = FMath::Clamp(V, 0.f, 1.f);
	if (GConfig) GConfig->SetFloat(SettingsSec, TEXT("Volume"), St().Vol, GGameUserSettingsIni);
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

// frame rate limit (v0.7): a steady cap keeps frame times even and the laptop cooler than running flat out.
// 0 = unlimited. First run (no choice made yet) starts at 240.
static const int32 FpsCaps[] = { 60, 120, 144, 165, 240, 0 };
int32 NumFpsCaps() { return UE_ARRAY_COUNT(FpsCaps); }
int32 FpsCapValue(int32 I) { return FpsCaps[FMath::Clamp(I, 0, NumFpsCaps() - 1)]; }
int32 FpsCapIndex()
{
	int32 I = 4; if (GConfig) GConfig->GetInt(SettingsSec, TEXT("FpsCap"), I, GGameUserSettingsIni);
	return FMath::Clamp(I, 0, NumFpsCaps() - 1);
}
void SetFpsCapIndex(int32 I)
{
	I = FMath::Clamp(I, 0, NumFpsCaps() - 1);
	PutI(TEXT("FpsCap"), I);
	if (UGameUserSettings* G = GUS()) { G->SetFrameRateLimit((float)FpsCapValue(I)); G->ApplySettings(false); G->SaveSettings(); }
}

void ApplyStartup()
{
	SetVolume(Volume()); ApplyRaw();
	if (UGameUserSettings* G = GUS()) { G->SetFrameRateLimit((float)FpsCapValue(FpsCapIndex())); G->ApplyNonResolutionSettings(); }
}
}
