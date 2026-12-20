#include "InteractCameraModifier.h"
#include "Engine/Scene.h"
#include "Materials/MaterialInterface.h"

void UInteractCameraModifier::ModifyPostProcess(float DeltaTime, float& Weight, FPostProcessSettings& Settings)
{
    if (IsValid(Material))
    {
        Settings.AddBlendable(Material, 1.f);
        Weight = 1.f;
    }
}
