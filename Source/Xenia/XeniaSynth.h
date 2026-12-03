#pragma once
#include "CoreMinimal.h"

class USoundBase; class UAudioComponent; class USoundAttenuation; class AActor;

// v0.11: sounds made in code (no audio assets to import). Each one-shot is a short PCM buffer rendered once and
// played through a fresh USoundWaveProcedural; loops (rocket engines, portal hum) refill from a seamless buffer.
namespace XeniaSynth
{
	enum ESfx : uint8 { Ding, ShieldCrack, KillThump, Rattle, BootBeep, Liftoff, PortalOpen, TrapClick, TurretShot, SmokePop,
		ShotCrack, ShotTail, ShotMech, HitStone, HitMetal, HitDirt, HitWater, HitFlesh,
		GrazerCall, Growl, Yelp, NumSfx };   // v0.15 wildlife   // v0.12 gun feel: shot layers + surface impacts
	enum ELoop : uint8 { EngineRoar, PortalHum, NumLoops };

	XENIA_API const TArray<int16>& Pcm(int32 Sfx);          // rendered once (22050 Hz mono)
	XENIA_API float Duration(int32 Sfx);
	XENIA_API USoundBase* MakeOneShot(UObject* Outer, int32 Sfx);   // a fresh wave each call (procedural waves are consumed)
	XENIA_API void Play2D(const UObject* Ctx, int32 Sfx, float Vol = 1.f, float Pitch = 1.f);
	XENIA_API void PlayAt(const UObject* Ctx, int32 Sfx, const FVector& At, float Vol = 1.f, float Pitch = 1.f, bool bFar = false);
	XENIA_API UAudioComponent* StartLoop(AActor* Owner, int32 Loop, float Vol, bool bFar);   // attached to Owner's root
	XENIA_API USoundAttenuation* FarAttenuation(const UObject* Ctx);   // gunshots, engines, blasts: heard 400 m away, muffled with distance
	XENIA_API int32 NumRendered();                          // tests
}
