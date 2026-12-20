#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "Engine/HitResult.h"
#include "InteractTypes.h"
#include "InteractInterface.generated.h"

class UInteractComponent;
class UInteractStateUserWidget;

UINTERFACE(BlueprintType, Blueprintable)
class INTERACTSYSTEM_API UInteractInterface : public UInterface
{
    GENERATED_BODY()
};

class INTERACTSYSTEM_API IInteractInterface
{
    GENERATED_BODY()

public:
    static constexpr float DefaultHoldTime = 1.f;

    /** HoldTime is in seconds. A non-positive or unconnected value uses one second. */
    UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Interact", meta=(CPP_Default_HoldTime="1.0"))
    EInteractType GetInteractType(APawn* Interactor, UInteractComponent* InteractComponent, const FHitResult& HitResult, float& HoldTime) const;
    virtual EInteractType GetInteractType_Implementation(APawn* Interactor, UInteractComponent* InteractComponent, const FHitResult& HitResult, float& HoldTime) const;

    UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Interact")
    bool CanInteract(APawn* Interactor, UInteractComponent* InteractComponent, const FHitResult& HitResult) const;
    virtual bool CanInteract_Implementation(APawn* Interactor, UInteractComponent* InteractComponent, const FHitResult& HitResult) const;

    /** Return true at Hold start to supply OutAlpha for the entire interaction. Later bool changes are ignored. */
    UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Interact", meta=(ReturnDisplayName="Use Custom Alpha"))
    bool GetInteractAlpha(APawn* Interactor, UInteractComponent* InteractComponent, const FHitResult& HitResult, float& OutAlpha) const;
    virtual bool GetInteractAlpha_Implementation(APawn* Interactor, UInteractComponent* InteractComponent, const FHitResult& HitResult, float& OutAlpha) const;

    UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Interact")
    UInteractStateUserWidget* GetInteractStateWidget(APawn* Interactor, UInteractComponent* InteractComponent, const FHitResult& HitResult);

    UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Interact")
    void InteractStart(APawn* Interactor, UInteractComponent* InteractComponent, const FHitResult& HitResult);

    UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Interact")
    void InteractReleased(APawn* Interactor, UInteractComponent* InteractComponent, const FHitResult& HitResult);

    UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Interact")
    void InteractFinish(APawn* Interactor, UInteractComponent* InteractComponent, const FHitResult& HitResult);

    UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Interact")
    void InteractCancelled(APawn* Interactor, UInteractComponent* InteractComponent, const FHitResult& HitResult);

    UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Interact")
    void InteractNetworkInvalid(APawn* Interactor, UInteractComponent* InteractComponent, const FHitResult& HitResult);
};
