#pragma once
#include "CoreMinimal.h"
#include "InputCoreTypes.h"

// Player settings, stored per PC in GameUserSettings.ini (not in the game profile, so they survive profile resets and
// apply to test profiles too). Graphics quality, window mode and vsync go through UGameUserSettings.
namespace XeniaSettings
{
	enum EAction : uint8 { Jump, Sprint, Beam, Build, Interact, Rotate, Remove, Help, NumActions };

	XENIA_API const TCHAR* ActionName(int32 A);          // "Jump", "Sprint", ...
	XENIA_API FKey DefaultKey(int32 A);
	XENIA_API FKey GetKey(int32 A);
	XENIA_API FString KeyLabel(int32 A);                 // what to print on screen ("Space", "Left Shift", ...)
	XENIA_API bool CanBind(const FKey& K, FString& Why); // rejects Esc, WASD, M, Tab, Q, mouse and gamepad keys
	XENIA_API void SetKey(int32 A, const FKey& K);       // a key already used by another action swaps over to this one's old key
	XENIA_API void ResetKeys();
	XENIA_API uint32 KeysVersion();                      // bumps whenever a binding changes (the character re-binds)

	XENIA_API float Sensitivity();                       // 0.2 .. 3.0, default 1.0
	XENIA_API void SetSensitivity(float V);
	XENIA_API float Volume();                            // 0 .. 1, default 1
	XENIA_API void SetVolume(float V);                   // applies at once
	XENIA_API int32 Quality();                           // 0 Low .. 3 Epic
	XENIA_API void SetQuality(int32 L);
	XENIA_API int32 WindowMode();                        // 0 Fullscreen, 1 Borderless, 2 Windowed
	XENIA_API void SetWindowMode(int32 M);
	XENIA_API bool VSync();
	XENIA_API void SetVSync(bool b);
	XENIA_API void ApplyStartup();                       // call once when the game starts (volume)
}
