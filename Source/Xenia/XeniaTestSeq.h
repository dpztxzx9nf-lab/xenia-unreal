// v0.21: vehicles are real Chaos bodies now, so a test cannot "simulate 3 seconds" in one call. A test that drives
// queues chunks of work; each chunk returns how many real seconds to let the physics run before the next one.
#pragma once
#include "CoreMinimal.h"

struct FXeniaSeq
{
	TArray<TFunction<float()>> Steps;
	int32 At = 0;
	float Wait = 0.f;
	void Add(TFunction<float()> F) { Steps.Add(MoveTemp(F)); }
	void Reset() { Steps.Reset(); At = 0; Wait = 0.f; }
	// true while the sequence still owns the test (running or waiting on its last chunk)
	bool Tick(float Dt)
	{
		if (At >= Steps.Num() && Wait <= 0.f) { if (Steps.Num()) Reset(); return false; }
		Wait -= Dt;
		if (Wait > 0.f) return true;
		if (At >= Steps.Num()) { Reset(); return false; }
		Wait = Steps[At++]();
		return true;
	}
};
