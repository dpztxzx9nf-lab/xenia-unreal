#pragma once
#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "XeniaCleanLevelCommandlet.generated.h"

// v0.25 Step 2 dead-code pass: takes the old baked landing out of the level for good. Removes the static mesh
// actors of the baked terrain (SM_Terrain), the hand-made caves (SM_Cave*, tag XeniaCave), the old slice's
// boundary walls, its hand-placed dressing (rocks, mesas, spires, primitive shrubs) and the painted sky from
// /Game/XeniaSlice and saves it. The whole world is the procedural matter field now.
//   UnrealEditor-Cmd.exe Xenia.uproject -run=XeniaCleanLevel [-dryrun]     (-dryrun: list, change nothing)
UCLASS()
class UXeniaCleanLevelCommandlet : public UCommandlet
{
	GENERATED_BODY()
public:
	virtual int32 Main(const FString& Params) override;
};
