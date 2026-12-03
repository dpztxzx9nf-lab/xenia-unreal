#include "XeniaSynth.h"
#include "XeniaSettings.h"
#include "Sound/SoundWaveProcedural.h"
#include "Sound/SoundAttenuation.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/Actor.h"
#include "Engine/World.h"

namespace
{
	constexpr int32 SR = 22050;
	TArray<int16> Bufs[XeniaSynth::NumSfx];
	TArray<int16> LoopBufs[XeniaSynth::NumLoops];
	bool bMade[XeniaSynth::NumSfx] = {};
	bool bLoopMade[XeniaSynth::NumLoops] = {};
	int32 Rendered = 0;
	TWeakObjectPtr<USoundAttenuation> Far;

	struct FNoise { uint32 S = 22222; float Next() { S = S * 1664525u + 1013904223u; return ((S >> 8) & 0xFFFF) / 32767.5f - 1.f; } };

	void Out(TArray<int16>& B, const TArray<float>& F)
	{
		float Peak = 0.001f; for (float V : F) Peak = FMath::Max(Peak, FMath::Abs(V));
		const float G = 0.92f / Peak;
		B.SetNumUninitialized(F.Num());
		for (int32 i = 0; i < F.Num(); ++i) B[i] = (int16)FMath::Clamp(FMath::RoundToInt(F[i] * G * 32767.f), -32767, 32767);
	}

	void Render(int32 K, TArray<int16>& B)
	{
		using namespace XeniaSynth;
		FNoise N; TArray<float> F;
		auto Len = [&](float Sec) { F.SetNumZeroed(FMath::Max(1, FMath::RoundToInt(Sec * SR))); };
		const float Tau = 2.f * PI;
		switch (K)
		{
		case Ding:   // headshot: a bright bell, two partials, fast decay
			Len(0.42f);
			for (int32 i = 0; i < F.Num(); ++i) { const float t = (float)i / SR; const float E = FMath::Exp(-t * 11.f) * FMath::Min(1.f, t * 900.f);
				F[i] = E * (FMath::Sin(Tau * 1760.f * t) + 0.45f * FMath::Sin(Tau * 2637.f * t) + 0.2f * FMath::Sin(Tau * 4186.f * t)); }
			break;
		case ShieldCrack:   // shield break: glassy crack (high noise burst) over a falling ring
		{
			Len(0.38f); float Hp = 0.f, Prev = 0.f;
			for (int32 i = 0; i < F.Num(); ++i) { const float t = (float)i / SR; const float n = N.Next(); Hp = 0.86f * (Hp + n - Prev); Prev = n;
				const float Burst = FMath::Exp(-t * 26.f) * Hp * 1.2f;
				const float Fr = FMath::Lerp(3200.f, 700.f, FMath::Min(1.f, t / 0.3f));
				const float Ring = FMath::Exp(-t * 9.f) * 0.5f * FMath::Sin(Tau * Fr * t);
				F[i] = Burst + Ring * (FMath::Frac(t * 37.f) < 0.6f ? 1.f : 0.55f); }
			break;
		}
		case KillThump:   // kill confirm: low thump + short high tick
			Len(0.35f);
			for (int32 i = 0; i < F.Num(); ++i) { const float t = (float)i / SR;
				F[i] = FMath::Exp(-t * 14.f) * FMath::Sin(Tau * FMath::Lerp(140.f, 55.f, FMath::Min(1.f, t * 6.f)) * t) + (t < 0.03f ? 0.5f * FMath::Sin(Tau * 2400.f * t) : 0.f); }
			break;
		case Rattle:   // a camper's gear: metal clinks and a breath
			Len(0.9f);
			for (int32 i = 0; i < F.Num(); ++i) { const float t = (float)i / SR; float V = 0.f;
				for (int32 c = 0; c < 5; ++c) { const float At = 0.05f + c * 0.13f + (c % 2) * 0.03f; const float d = t - At; if (d > 0.f && d < 0.12f) V += FMath::Exp(-d * 55.f) * FMath::Sin(Tau * (2100.f + c * 310.f) * d) * 0.7f; }
				const float Br = FMath::Sin(PI * FMath::Clamp(t / 0.9f, 0.f, 1.f)); V += 0.22f * Br * N.Next();
				F[i] = V; }
			break;
		case BootBeep:   // countdown chirp
			Len(0.16f);
			for (int32 i = 0; i < F.Num(); ++i) { const float t = (float)i / SR; F[i] = (t < 0.14f ? 1.f : 0.f) * FMath::Sin(Tau * 1320.f * t) * FMath::Min(1.f, (0.14f - t) * 60.f); }
			break;
		case Liftoff:   // a rising, cracking roar
		{
			Len(4.f); float Lp = 0.f;
			for (int32 i = 0; i < F.Num(); ++i) { const float t = (float)i / SR; Lp += 0.06f * (N.Next() - Lp);
				const float Env = FMath::Min(1.f, t * 2.f) * FMath::Exp(-FMath::Max(0.f, t - 2.2f) * 1.6f);
				F[i] = Env * (Lp * 3.f + 0.5f * FMath::Sin(Tau * 48.f * t) + 0.15f * N.Next() * (FMath::Frac(t * 23.f) < 0.3f ? 1.f : 0.3f)); }
			break;
		}
		case PortalOpen:
			Len(1.6f);
			for (int32 i = 0; i < F.Num(); ++i) { const float t = (float)i / SR; const float Fr = FMath::Lerp(90.f, 720.f, t / 1.6f);
				F[i] = FMath::Sin(PI * t / 1.6f) * (FMath::Sin(Tau * Fr * t) + 0.4f * FMath::Sin(Tau * Fr * 1.5f * t)); }
			break;
		case TrapClick:
			Len(0.2f);
			for (int32 i = 0; i < F.Num(); ++i) { const float t = (float)i / SR; F[i] = FMath::Exp(-t * 60.f) * (N.Next() * 0.6f + FMath::Sin(Tau * 3000.f * t)); }
			break;
		case TurretShot:
		{
			Len(0.25f); float Lp = 0.f;
			for (int32 i = 0; i < F.Num(); ++i) { const float t = (float)i / SR; Lp += 0.3f * (N.Next() - Lp); F[i] = FMath::Exp(-t * 30.f) * (Lp * 2.f + 0.6f * FMath::Sin(Tau * 180.f * t)); }
			break;
		}
		case SmokePop:
		{
			Len(1.4f); float Lp = 0.f;
			for (int32 i = 0; i < F.Num(); ++i) { const float t = (float)i / SR; Lp += 0.12f * (N.Next() - Lp); F[i] = (t < 0.05f ? FMath::Sin(Tau * 90.f * t) : 0.f) + FMath::Exp(-t * 2.f) * Lp * 2.5f; }
			break;
		}
		// ---- v0.12 gun feel
		case ShotCrack:   // the close layer: a supersonic crack (bright, very short)
		{
			Len(0.12f); float Hp = 0.f, Prev = 0.f;
			for (int32 i = 0; i < F.Num(); ++i) { const float t = (float)i / SR; const float n = N.Next(); Hp = 0.7f * (Hp + n - Prev); Prev = n;
				F[i] = FMath::Exp(-t * 70.f) * (Hp * 1.4f + 0.5f * FMath::Sin(Tau * 2600.f * t)); }
			break;
		}
		case ShotTail:   // the far layer: low boom, then the valley throws it back twice
		{
			Len(1.6f); float Lp = 0.f;
			TArray<float> Dry; Dry.SetNumZeroed(F.Num());
			for (int32 i = 0; i < F.Num(); ++i) { const float t = (float)i / SR; Lp += 0.04f * (N.Next() - Lp);
				Dry[i] = FMath::Exp(-t * 7.f) * (Lp * 4.f + 0.7f * FMath::Sin(Tau * FMath::Lerp(70.f, 38.f, FMath::Min(1.f, t * 3.f)) * t)); }
			const int32 E1 = FMath::RoundToInt(0.31f * SR), E2 = FMath::RoundToInt(0.67f * SR);
			for (int32 i = 0; i < F.Num(); ++i) F[i] = Dry[i] + (i >= E1 ? 0.38f * Dry[i - E1] : 0.f) + (i >= E2 ? 0.18f * Dry[i - E2] : 0.f);
			break;
		}
		case ShotMech:   // the shooter's own gun: bolt clack + a bass thump in the chest
			Len(0.18f);
			for (int32 i = 0; i < F.Num(); ++i) { const float t = (float)i / SR;
				F[i] = 0.9f * FMath::Exp(-t * 28.f) * FMath::Sin(Tau * FMath::Lerp(95.f, 50.f, FMath::Min(1.f, t * 8.f)) * t) + (t > 0.05f && t < 0.075f ? 0.45f * N.Next() * FMath::Exp(-(t - 0.05f) * 120.f) : 0.f); }
			break;
		case HitStone:   // chip: hard tick + gritty spray
			Len(0.22f);
			for (int32 i = 0; i < F.Num(); ++i) { const float t = (float)i / SR; F[i] = FMath::Exp(-t * 45.f) * (0.8f * N.Next() + 0.5f * FMath::Sin(Tau * 1900.f * t)) + 0.25f * FMath::Exp(-t * 14.f) * N.Next() * (FMath::Frac(t * 90.f) < 0.3f ? 1.f : 0.f); }
			break;
		case HitMetal:   // ping: ringing partials
			Len(0.5f);
			for (int32 i = 0; i < F.Num(); ++i) { const float t = (float)i / SR; F[i] = FMath::Exp(-t * 9.f) * (FMath::Sin(Tau * 2350.f * t) + 0.6f * FMath::Sin(Tau * 3710.f * t) + 0.3f * FMath::Sin(Tau * 5230.f * t)) + FMath::Exp(-t * 80.f) * N.Next(); }
			break;
		case HitDirt:   // thud: soft, low, a puff of grit
		{
			Len(0.25f); float Lp = 0.f;
			for (int32 i = 0; i < F.Num(); ++i) { const float t = (float)i / SR; Lp += 0.15f * (N.Next() - Lp); F[i] = FMath::Exp(-t * 22.f) * (Lp * 2.2f + 0.6f * FMath::Sin(Tau * 120.f * t)); }
			break;
		}
		case HitWater:   // plip + splash hiss
		{
			Len(0.35f); float Hp = 0.f, Prev = 0.f;
			for (int32 i = 0; i < F.Num(); ++i) { const float t = (float)i / SR; const float n = N.Next(); Hp = 0.8f * (Hp + n - Prev); Prev = n;
				F[i] = 0.6f * FMath::Exp(-t * 40.f) * FMath::Sin(Tau * FMath::Lerp(1400.f, 600.f, FMath::Min(1.f, t * 12.f)) * t) + 0.5f * FMath::Exp(-t * 9.f) * Hp; }
			break;
		}
		case HitFlesh:   // a wet thwack
		{
			Len(0.2f); float Lp = 0.f;
			for (int32 i = 0; i < F.Num(); ++i) { const float t = (float)i / SR; Lp += 0.3f * (N.Next() - Lp); F[i] = FMath::Exp(-t * 35.f) * (Lp * 1.8f + 0.7f * FMath::Sin(Tau * 210.f * t)); }
			break;
		}
		case GrazerCall:   // a herd animal's low two-note hoot (mmm-woo), slightly nasal
		{
			Len(0.9f); float Lp = 0.f;
			for (int32 i = 0; i < F.Num(); ++i) { const float t = (float)i / SR;
				const float Fr = t < 0.35f ? 150.f : FMath::Lerp(150.f, 205.f, FMath::Min(1.f, (t - 0.35f) * 8.f));
				const float E = FMath::Min(1.f, t * 12.f) * (t < 0.3f ? 0.8f : 1.f) * FMath::Exp(-FMath::Max(0.f, t - 0.55f) * 7.f);
				Lp += 0.08f * (N.Next() - Lp);
				F[i] = E * (FMath::Sin(Tau * Fr * t) + 0.45f * FMath::Sin(Tau * 2.f * Fr * t) + 0.25f * FMath::Sin(Tau * 3.f * Fr * t) + 0.3f * Lp); }
			break;
		}
		case Growl:   // a predator: a low, rough, rolling growl that swells
		{
			Len(1.3f); float Lp = 0.f;
			for (int32 i = 0; i < F.Num(); ++i) { const float t = (float)i / SR;
				Lp += 0.12f * (N.Next() - Lp);
				const float Fr = 72.f + 10.f * FMath::Sin(Tau * 1.3f * t);
				const float Saw = 2.f * FMath::Frac(Fr * t) - 1.f;
				const float Roll = 0.6f + 0.4f * FMath::Sin(Tau * 23.f * t);
				const float E = FMath::Min(1.f, t * 3.f) * FMath::Exp(-FMath::Max(0.f, t - 0.9f) * 6.f);
				F[i] = E * Roll * (0.8f * Saw + 1.6f * Lp); }
			break;
		}
		case Yelp:   // hurt: a short high bleat that drops
			Len(0.32f);
			for (int32 i = 0; i < F.Num(); ++i) { const float t = (float)i / SR;
				const float Fr = FMath::Lerp(620.f, 300.f, FMath::Min(1.f, t * 4.f));
				F[i] = FMath::Min(1.f, t * 60.f) * FMath::Exp(-t * 7.f) * (FMath::Sin(Tau * Fr * t) + 0.4f * FMath::Sin(Tau * 2.f * Fr * t) + 0.2f * N.Next()); }
			break;
		default: Len(0.05f); break;
		}
		Out(B, F);
		++Rendered;
	}

	void RenderLoop(int32 L, TArray<int16>& B)
	{
		using namespace XeniaSynth;
		FNoise N; TArray<float> F; F.SetNumZeroed(SR * 2);   // 2 s loop
		const float Tau = 2.f * PI; float Lp = 0.f, Lp2 = 0.f;
		for (int32 i = 0; i < F.Num(); ++i)
		{
			const float t = (float)i / SR;
			if (L == EngineRoar)
			{
				Lp += 0.05f * (N.Next() - Lp); Lp2 += 0.25f * (N.Next() - Lp2);
				F[i] = Lp * 3.f + 0.25f * Lp2 + 0.45f * FMath::Sin(Tau * 41.f * t) * (0.8f + 0.2f * FMath::Sin(Tau * 3.f * t)) + 0.2f * FMath::Sin(Tau * 82.f * t);
			}
			else
				F[i] = (FMath::Sin(Tau * 110.f * t + 0.6f * FMath::Sin(Tau * 0.5f * t)) + 0.5f * FMath::Sin(Tau * 165.f * t) + 0.15f * N.Next()) * (0.8f + 0.2f * FMath::Sin(Tau * 1.f * t));
		}
		// seamless: crossfade the last 0.2 s into the start
		const int32 X = SR / 5;
		for (int32 i = 0; i < X; ++i) { const float a = (float)i / X; F[i] = F[i] * a + F[F.Num() - X + i] * (1.f - a); }
		F.SetNum(F.Num() - X);
		Out(B, F);
	}

	USoundWaveProcedural* NewWave(UObject* Outer, float Dur, bool bLoop)
	{
		USoundWaveProcedural* W = NewObject<USoundWaveProcedural>(Outer ? Outer : GetTransientPackage());
		W->SetSampleRate(SR);
		W->NumChannels = 1;
		W->Duration = bLoop ? INDEFINITELY_LOOPING_DURATION : Dur;
		W->SoundGroup = SOUNDGROUP_Default;
		W->bLooping = false;
		return W;
	}
}

namespace XeniaSynth
{
const TArray<int16>& Pcm(int32 K)
{
	K = FMath::Clamp(K, 0, (int32)NumSfx - 1);
	if (!bMade[K]) { Render(K, Bufs[K]); bMade[K] = true; }
	return Bufs[K];
}

float Duration(int32 K) { return Pcm(K).Num() / (float)SR; }
int32 NumRendered() { return Rendered; }

USoundBase* MakeOneShot(UObject* Outer, int32 K)
{
	const TArray<int16>& P = Pcm(K);
	USoundWaveProcedural* W = NewWave(Outer, P.Num() / (float)SR, false);
	W->QueueAudio(reinterpret_cast<const uint8*>(P.GetData()), P.Num() * sizeof(int16));
	return W;
}

void Play2D(const UObject* Ctx, int32 K, float Vol, float Pitch)
{
	UWorld* W = Ctx ? Ctx->GetWorld() : nullptr;
	if (!W || W->GetNetMode() == NM_DedicatedServer) return;
	UGameplayStatics::PlaySound2D(Ctx, MakeOneShot(W, K), Vol * XeniaSettings::VolSfx(), Pitch);
}

USoundAttenuation* FarAttenuation(const UObject* Ctx)
{
	if (USoundAttenuation* A = Far.Get()) return A;
	USoundAttenuation* A = NewObject<USoundAttenuation>(GetTransientPackage());
	A->AddToRoot();
	FSoundAttenuationSettings& S = A->Attenuation;
	S.bAttenuate = true; S.bSpatialize = true;
	S.AttenuationShape = EAttenuationShape::Sphere;
	S.AttenuationShapeExtents = FVector(1500.f, 0, 0);
	S.FalloffDistance = 40000.f;                  // a gunshot or an engine carries about 400 m
	S.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
	S.bAttenuateWithLPF = true;                   // far away it's a muffled thud, close up it cracks
	S.LPFRadiusMin = 1500.f; S.LPFRadiusMax = 25000.f;
	S.LPFFrequencyAtMin = 20000.f; S.LPFFrequencyAtMax = 1800.f;
	S.bEnableOcclusion = true;                    // through rock it's quieter and duller
	S.OcclusionTraceChannel = ECC_Visibility;
	S.OcclusionLowPassFilterFrequency = 1400.f; S.OcclusionVolumeAttenuation = 0.45f; S.OcclusionInterpolationTime = 0.15f;
	Far = A;
	return A;
}

void PlayAt(const UObject* Ctx, int32 K, const FVector& At, float Vol, float Pitch, bool bFar)
{
	UWorld* W = Ctx ? Ctx->GetWorld() : nullptr;
	if (!W || W->GetNetMode() == NM_DedicatedServer) return;
	USoundAttenuation* A = nullptr;
	if (bFar) A = FarAttenuation(Ctx);
	else
	{
		static TWeakObjectPtr<USoundAttenuation> Near;
		if (!Near.IsValid())
		{
			USoundAttenuation* N = NewObject<USoundAttenuation>(GetTransientPackage()); N->AddToRoot();
			N->Attenuation.bAttenuate = true; N->Attenuation.bSpatialize = true;
			N->Attenuation.AttenuationShapeExtents = FVector(300.f, 0, 0); N->Attenuation.FalloffDistance = 4500.f;
			Near = N;
		}
		A = Near.Get();
	}
	UGameplayStatics::PlaySoundAtLocation(Ctx, MakeOneShot(W, K), At, Vol * XeniaSettings::VolSfx(), Pitch, 0.f, A);
}

UAudioComponent* StartLoop(AActor* Owner, int32 L, float Vol, bool bFar)
{
	if (!Owner || !Owner->GetWorld() || Owner->GetWorld()->GetNetMode() == NM_DedicatedServer) return nullptr;
	L = FMath::Clamp(L, 0, (int32)NumLoops - 1);
	if (!bLoopMade[L]) { RenderLoop(L, LoopBufs[L]); bLoopMade[L] = true; }
	USoundWaveProcedural* W = NewWave(Owner, 0.f, true);
	const int32 Which = L;
	W->OnSoundWaveProceduralUnderflow.BindLambda([Which](USoundWaveProcedural* Wave, int32 Samples)
	{
		const TArray<int16>& B = LoopBufs[Which];
		int32 Left = Samples;
		while (Left > 0) { Wave->QueueAudio(reinterpret_cast<const uint8*>(B.GetData()), B.Num() * sizeof(int16)); Left -= B.Num(); }
	});
	UAudioComponent* C = NewObject<UAudioComponent>(Owner);
	C->bAutoActivate = false; C->bAutoDestroy = false;
	C->SetupAttachment(Owner->GetRootComponent());
	C->SetSound(W);
	C->bOverrideAttenuation = false;
	C->AttenuationSettings = bFar ? FarAttenuation(Owner) : nullptr;
	C->RegisterComponent();
	C->SetVolumeMultiplier(Vol * XeniaSettings::VolSfx());
	C->Play();
	return C;
}
}
