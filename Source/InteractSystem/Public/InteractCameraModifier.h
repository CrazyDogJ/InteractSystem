#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraModifier.h"
#include "InteractCameraModifier.generated.h"

class UMaterialInterface;

UCLASS()
class INTERACTSYSTEM_API UInteractCameraModifier : public UCameraModifier
{
    GENERATED_BODY()

public:
    UPROPERTY(Transient)
    TObjectPtr<UMaterialInterface> Material;

protected:
    virtual void ModifyPostProcess(float DeltaTime, float& PostProcessBlendWeight,
        FPostProcessSettings& PostProcessSettings) override;
};
