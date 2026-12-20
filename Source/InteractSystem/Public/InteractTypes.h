#pragma once

#include "CoreMinimal.h"
#include "InteractTypes.generated.h"

class UAnimMontage;

UENUM(BlueprintType)
enum class EInteractType : uint8
{
    Instant,
    Hold,
    Toggle
};

UENUM(BlueprintType)
enum class EInteractToggleHighlightMode : uint8
{
    Disabled UMETA(DisplayName="Disabled"),
    InteractingActorOnly UMETA(DisplayName="Interacting Actor Only"),
    AnyFocusedActor UMETA(DisplayName="Any Focused Actor")
};

// Internal wire result. Instant has no second interface event.
UENUM()
enum class EInteractResult : uint8
{
    Instant, Released, Finished, Cancelled, NetworkInvalid
};

USTRUCT(BlueprintType)
struct INTERACTSYSTEM_API FInteractMontageData
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category="Interact")
    TObjectPtr<UAnimMontage> Montage = nullptr;

    UPROPERTY(BlueprintReadOnly, Category="Interact")
    FName SectionName = NAME_None;

    // Transport metadata, never a playback clock.
    UPROPERTY()
    uint32 Revision = 0;

    UPROPERTY()
    bool bPlayImmediately = false;
};
