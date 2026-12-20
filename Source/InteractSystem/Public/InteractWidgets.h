#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "InteractWidgets.generated.h"

class UInteractComponent;

UCLASS(Abstract, Blueprintable)
class INTERACTSYSTEM_API UInteractStateUserWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    /** Set by the target before returning this widget. Reset when returning it to a pool. */
    UPROPERTY(BlueprintReadWrite, Transient, Category="Interact")
    TObjectPtr<AActor> InteractActor;
};

UCLASS(Abstract, Blueprintable)
class INTERACTSYSTEM_API UInteractUserWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    UPROPERTY(BlueprintReadOnly, Transient, Category="Interact")
    TObjectPtr<UInteractComponent> InteractComponent;

    /** Null actor releases the previous widget. A valid actor may have no state widget. */
    UFUNCTION(BlueprintImplementableEvent, Category="Interact")
    void OnInteractFocusChanged(UInteractStateUserWidget* StateWidget, AActor* CurrentFocusActor);

    UFUNCTION(BlueprintImplementableEvent, Category="Interact")
    void OnCanInteractChanged(bool bCanInteract);
};
