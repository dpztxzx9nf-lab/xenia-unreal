#include "XeniaPlayerController.h"
#include "InputCoreTypes.h"
#include "InputKeyEventArgs.h"

void AXeniaPlayerController::InjectW(bool bDown)
{
	InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::W, bDown ? IE_Pressed : IE_Released, 1.0f));
}
