#include "InteractComponent.h"

#include "AbilitySystemComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GA_Interact.h"
#include "InteractCameraModifier.h"
#include "InteractInterface.h"
#include "InteractWidgets.h"
#include "Materials/MaterialInterface.h"
#include "StencilManagerSubsystem.h"

APlayerController* UInteractComponent::LocalPlayerController() const
{
    const APawn* OwnerPawn = Pawn();
    if (!OwnerPawn || OwnerPawn->GetNetMode() == NM_DedicatedServer || !OwnerPawn->IsLocallyControlled())
    {
        return nullptr;
    }
    APlayerController* PC = Cast<APlayerController>(OwnerPawn->GetController());
    return IsValid(PC) && PC->GetPawn() == OwnerPawn && PC->IsLocalController() && PC->GetLocalPlayer()
        ? PC : nullptr;
}

void UInteractComponent::UpdateLocalDisplay(APlayerController* PC)
{
    if (DisplayController.IsStale() || PC != DisplayController.Get())
    {
        RemoveLocalDisplay();
        DisplayController = PC;
    }
    if (!PC || bEndingPlay || bRemovingDisplay)
    {
        return;
    }

    SetDisplayASC(FindInteractASC());
    APlayerCameraManager* Manager = PC->PlayerCameraManager;
    if (CameraManager.Get() != Manager || CameraManager.IsStale())
    {
        if (CameraManager.IsValid() && IsValid(InteractCameraModifier))
        {
            CameraManager->RemoveCameraModifier(InteractCameraModifier);
        }
        CameraManager = Manager;
        InteractCameraModifier = nullptr;
    }
    if (IsValid(Manager) && !IsValid(InteractCameraModifier))
    {
        InteractCameraModifier = Cast<UInteractCameraModifier>(
            Manager->AddNewCameraModifier(UInteractCameraModifier::StaticClass()));
        if (InteractCameraModifier)
        {
            InteractCameraModifier->Material = InteractPostProcessMaterial;
        }
    }

    if (!IsValid(InteractWidget) && InteractWidgetClass && !InteractWidgetClass->HasAnyClassFlags(CLASS_Abstract)
        && PC->GetLocalPlayer()->ViewportClient)
    {
        if (UInteractUserWidget* Widget = CreateWidget<UInteractUserWidget>(PC, InteractWidgetClass))
        {
            // A camera and focus may have arrived before the player's viewport.
            DisplayActor.Reset();
            InteractWidget = Widget;
            Widget->InteractComponent = this;
            Widget->SetVisibility(ESlateVisibility::Collapsed);
            Widget->AddToPlayerScreen();
        }
    }
}

void UInteractComponent::RemoveLocalDisplay()
{
    if (bRemovingDisplay)
    {
        return;
    }
    TGuardValue<bool> Guard(bRemovingDisplay, true);
    SetDisplayASC(nullptr);
    DisplayController.Reset();
    SetStencil(nullptr);
    ClearDisplayTarget();
    if (IsValid(InteractWidget))
    {
        InteractWidget->RemoveFromParent();
        InteractWidget->InteractComponent = nullptr;
    }
    InteractWidget = nullptr;
    if (CameraManager.IsValid() && IsValid(InteractCameraModifier))
    {
        CameraManager->RemoveCameraModifier(InteractCameraModifier);
    }
    CameraManager.Reset();
    InteractCameraModifier = nullptr;
    FocusHit = FHitResult();
    if (!FocusActor.IsExplicitlyNull())
    {
        FocusActor.Reset();
        OnFocusActorChanged.Broadcast(nullptr);
    }
}

bool UInteractComponent::GetInteractHitResult_Implementation(FHitResult& OutHitResult) const
{
    const APlayerController* PC = LocalPlayerController();
    OutHitResult = FHitResult();
    if (!PC || !IsValid(PC->PlayerCameraManager))
    {
        return false;
    }
    const FVector Start = PC->PlayerCameraManager->GetCameraLocation();
    const FVector End = Start + PC->PlayerCameraManager->GetCameraRotation().Vector() * TraceDistance;
    return GetWorld()->LineTraceSingleByChannel(OutHitResult, Start, End, TraceChannel,
        FCollisionQueryParams(SCENE_QUERY_STAT(InteractFocus), false, Pawn()));
}

void UInteractComponent::UpdateFocus()
{
    FHitResult Hit;
    AActor* Target = GetInteractHitResult(Hit) ? Hit.GetActor() : nullptr;
    if (!IsValid(Target) || !Target->Implements<UInteractInterface>())
    {
        Target = nullptr;
    }
    FocusHit = Hit;
    // TODO: Support separate focus regions per hit component on the same actor.
    if (FocusActor.IsStale() || FocusActor.Get() != Target)
    {
        FocusActor = Target;
        OnFocusActorChanged.Broadcast(Target);
    }
}

void UInteractComponent::SetStencil(AActor* Target)
{
    if (!StencilActor.IsStale() && StencilActor.Get() == Target)
    {
        return;
    }
    UStencilManagerSubsystem* Manager = GetWorld() ? GetWorld()->GetSubsystem<UStencilManagerSubsystem>() : nullptr;
    if (Manager)
    {
        if (AActor* Old = StencilActor.Get())
        {
            Manager->RemoveStencilByActor(Old, StencilSourceTag);
        }
        if (IsValid(Target))
        {
            Manager->PushStencilByActor(Target, StencilSourceTag, StencilValue, StencilPriority);
        }
    }
    StencilActor = Target;
}

void UInteractComponent::ClearDisplayTarget()
{
    if (!DisplayActor.IsExplicitlyNull())
    {
        DisplayActor.Reset();
        bLastCanInteract = false;
        if (IsValid(InteractWidget))
        {
            InteractWidget->OnInteractFocusChanged(nullptr, nullptr);
            if (IsValid(InteractWidget))
            {
                InteractWidget->SetVisibility(ESlateVisibility::Collapsed);
            }
        }
    }
}

void UInteractComponent::RefreshDisplay()
{
    AActor* Focus = FocusActor.Get();
    AActor* Target = bInteracting ? ActiveHit.GetActor() : Focus;
    const FHitResult Hit = bInteracting ? ActiveHit : FocusHit;
    AActor* Highlight = Target;
    if (bInteracting && ActiveType == EInteractType::Toggle)
    {
        switch (ToggleHighlightMode)
        {
        case EInteractToggleHighlightMode::Disabled:
            Highlight = nullptr;
            break;
        case EInteractToggleHighlightMode::InteractingActorOnly:
            Highlight = Focus == Target ? Target : nullptr;
            break;
        case EInteractToggleHighlightMode::AnyFocusedActor:
            Highlight = Focus;
            break;
        }
    }
    SetStencil(Highlight);

    // TODO: Keep focus actor-only for now. Changing hit components must not churn pooled widgets.
    const bool bChanged = DisplayActor.IsStale() || DisplayActor.Get() != Target;
    if (bChanged)
    {
        // A -> null -> B, even when both return the same pooled widget class.
        ClearDisplayTarget();
        if (!IsValid(Target) || bEndingPlay || !DisplayController.IsValid())
        {
            return;
        }
        DisplayActor = Target;
        if (IsValid(InteractWidget))
        {
            UInteractStateUserWidget* State = IInteractInterface::Execute_GetInteractStateWidget(Target, Pawn(), this, Hit);
            if (IsValid(InteractWidget))
            {
                InteractWidget->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
                InteractWidget->OnInteractFocusChanged(State, Target);
            }
        }
    }
    RefreshAvailability(bChanged);
}

void UInteractComponent::SetDisplayASC(UAbilitySystemComponent* ASC)
{
    if (!DisplayASC.IsStale() && DisplayASC.Get() == ASC)
    {
        return;
    }
    const FGameplayTag BlockTag = UGA_Interact::BlockInteractTag();
    if (UAbilitySystemComponent* Previous = DisplayASC.Get())
    {
        Previous->UnregisterGameplayTagEvent(DisplayBlockHandle, BlockTag);
    }
    DisplayASC = ASC;
    DisplayBlockHandle.Reset();
    if (ASC)
    {
        DisplayBlockHandle = ASC->RegisterGameplayTagEvent(BlockTag).AddUObject(this, &ThisClass::OnDisplayBlockChanged);
    }
}

void UInteractComponent::OnDisplayBlockChanged(FGameplayTag, int32)
{
    // Listen even while the ability is inactive, including the unblock after a cancellation.
    RefreshAvailability(false);
}

void UInteractComponent::RefreshAvailability(bool bNewTarget)
{
    const FHitResult Hit = bInteracting ? ActiveHit : FocusHit;
    if (!DisplayActor.IsValid() || DisplayActor.Get() != Hit.GetActor() || bRemovingDisplay || bEndingPlay)
    {
        return;
    }
    const bool bAllowed = IsInteractAvailable(Hit);
    if (bNewTarget || bAllowed != bLastCanInteract)
    {
        bLastCanInteract = bAllowed;
        if (IsValid(InteractWidget))
        {
            InteractWidget->OnCanInteractChanged(bAllowed);
        }
        OnCanInteractChanged.Broadcast(bAllowed);
    }
}
