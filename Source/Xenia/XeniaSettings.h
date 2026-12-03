#pragma once
#include "CoreMinimal.h"
#include "InputCoreTypes.h"

// Player settings, stored per PC in GameUserSettings.ini (not in the game profile, so they survive profile resets and
// apply to test profiles too). Graphics quality, window mode and vsync go through UGameUserSettings.
namespace XeniaSettings
{
	enum EAction : uint8 { Jump, Sprint, Beam, Build, Interact, Rotate, Remove, Help, Reload, Melee, Crouch, Lamp, NumActions };

	XENIA_API const TCHAR* ActionName(int32 A);          // "Jump", "Sprint", ...
	XENIA_API FKey DefaultKey(int32 A);
	XENIA_API FKey GetKey(int32 A);
	XENIA_API FString KeyLabel(int32 A);                 // what to print on screen ("Space", "Left Shift", ...)
	XENIA_API bool CanBind(const FKey& K, FString& Why); // keyboard or mouse button; rejects Esc, WASD, M, Tab, Q, numbers, gamepad
	XENIA_API void SetKey(int32 A, const FKey& K);       // a key already used by another action swaps over to this one's old key
	XENIA_API void ResetKeys();
	XENIA_API uint32 KeysVersion();                      // bumps whenever a binding (or the ADS mode) changes (the character re-binds)

	// ---- Controls (v0.6). Sensitivities are multipliers for mouse and right stick alike.
	enum ESens : uint8 { LookH, LookV, AdsH, AdsV, ScopeH, ScopeV, NumSens };
	constexpr float SensMin = 0.05f, SensMax = 5.f;
	XENIA_API const TCHAR* SensName(int32 Which);         // "LOOK  HORIZONTAL", ...
	XENIA_API float Sens(int32 Which);                    // default 1.0
	XENIA_API void SetSens(int32 Which, float V);
	enum ECurve : uint8 { Linear, Exponential, Dynamic, NumCurves };
	XENIA_API const TCHAR* CurveName(int32 C);
	XENIA_API int32 StickCurve();                         // response curve for the look stick
	XENIA_API void SetStickCurve(int32 C);
	enum EStick : uint8 { MoveStick, LookStick };
	XENIA_API float DeadInner(int32 Stick);               // 0 .. 0.5   below this the stick reads 0
	XENIA_API float DeadOuter(int32 Stick);               // 0.5 .. 1   above this the stick reads full
	XENIA_API void SetDeadInner(int32 Stick, float V);
	XENIA_API void SetDeadOuter(int32 Stick, float V);
	XENIA_API bool LookAccel();                           // controller: turning speeds up while the stick is held at the edge
	XENIA_API void SetLookAccel(bool b);
	XENIA_API float AccelStrength();                      // 0 .. 1 how hard and fast it ramps up
	XENIA_API void SetAccelStrength(float V);
	XENIA_API bool InvertY();                             // mouse invert (legacy name)
	XENIA_API void SetInvertY(bool b);
	XENIA_API bool InvertMouseY();
	XENIA_API void SetInvertMouseY(bool b);
	XENIA_API bool InvertPadY();
	XENIA_API void SetInvertPadY(bool b);
	// pitch input for AddControllerPitchInput: positive looks down. Non-inverted: mouse up and stick up both look up.
	// Unreal Gamepad_RightY is negative when the stick is pushed up.
	XENIA_API float MousePitchInput(float MouseY);
	XENIA_API float PadPitchInput(float StickY);
	XENIA_API float MouseSens();                          // one look-sensitivity slider for the mouse (default 1)
	XENIA_API void SetMouseSens(float V);
	XENIA_API float PadSens();                            // one look-sensitivity slider for the controller (default 1)
	XENIA_API void SetPadSens(float V);
	XENIA_API bool SprintToggle();                        // false = hold (default), true = tap to toggle
	XENIA_API void SetSprintToggle(bool b);
	XENIA_API bool CrouchToggle();
	XENIA_API void SetCrouchToggle(bool b);
	XENIA_API bool RawMouse();                            // no mouse smoothing (kept as a good default, not in the simple UI)
	XENIA_API void SetRawMouse(bool b);
	XENIA_API bool AdsToggle();                           // false: hold to aim (default), true: click to toggle
	XENIA_API void SetAdsToggle(bool b);
	XENIA_API void ResetControls();
	// camera, audio, subtitles (simple Settings page)
	XENIA_API float FOV();                                // 70..110, default 90
	XENIA_API void SetFOV(float V);
	XENIA_API bool MotionAndShake();                      // motion blur + camera shake, default off
	XENIA_API void SetMotionAndShake(bool b);
	XENIA_API float VolMaster();
	XENIA_API float VolMusic();
	XENIA_API float VolSfx();
	XENIA_API float VolVoice();
	XENIA_API void SetVolMaster(float V);
	XENIA_API void SetVolMusic(float V);
	XENIA_API void SetVolSfx(float V);
	XENIA_API void SetVolVoice(float V);
	XENIA_API bool Subtitles();
	XENIA_API void SetSubtitles(bool b);
	// v0.11 hit markers: colour, size and damage numbers
	XENIA_API int32 NumHitColors();
	XENIA_API const TCHAR* HitColorName(int32 I);
	XENIA_API FLinearColor HitColorValue(int32 I);
	XENIA_API int32 HitColor();                           // default 0 (white)
	XENIA_API void SetHitColor(int32 I);
	XENIA_API float HitSize();                            // 0.6 .. 1.6, default 1
	XENIA_API void SetHitSize(float V);
	XENIA_API bool HitNumbers();                          // damage numbers, default on
	XENIA_API void SetHitNumbers(bool b);
	// deadzone + (look stick) response curve: raw -1..1 stick in, shaped -1..1 out, radial so diagonals stay true
	XENIA_API FVector2D ShapeStick(const FVector2D& Raw, int32 Stick);
	XENIA_API float CurveValue(float X, int32 Curve);     // 0..1 -> 0..1
	XENIA_API void ReloadFromDisk();                      // drop the cache and parse the settings again (tests)

	XENIA_API float Volume();                            // 0 .. 1, default 1
	XENIA_API void SetVolume(float V);                   // applies at once
	XENIA_API int32 Quality();                           // 0 Low .. 3 Epic
	XENIA_API void SetQuality(int32 L);
	XENIA_API int32 WindowMode();                        // 0 Fullscreen, 1 Borderless, 2 Windowed
	XENIA_API void SetWindowMode(int32 M);
	XENIA_API bool VSync();
	XENIA_API void SetVSync(bool b);
	XENIA_API int32 NumFpsCaps();
	XENIA_API int32 FpsCapValue(int32 I);   // 0 = unlimited
	XENIA_API int32 FpsCapIndex();
	XENIA_API void SetFpsCapIndex(int32 I);
	XENIA_API void ApplyStartup();                       // call once when the game starts (volume, raw mouse)
}
