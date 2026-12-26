#include "GA_Interact.h"

#include "AbilitySystemComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "InteractComponent.h"
#include "InteractInterface.h"
#include "InteractTargetPacket.h"
#include "NativeGameplayTags.h"
#include "TimerManager.h"

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_BlockInteract, "GAS.Conditions.BlockInteract");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_InteractHold, "InteractSystem.Request.Hold");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_InteractToggle, "InteractSystem.Request.Toggle");

namespace InteractGAS
{
    constexpr EAbilityGenericReplicatedEvent::Type Events[] = {
        EAbilityGenericReplicatedEvent::InputReleased,
        EAbilityGenericReplicatedEvent::InputPressed,
        EAbilityGenericReplicatedEvent::GenericCancel
    };

    FGameplayTag TypeTag(EInteractType Type)
    {
        if (Type == EInteractType::Hold) return TAG_InteractHold;
        if (Type == EInteractType::Toggle) return TAG_InteractToggle;
        return FGameplayTag();
    }
}

FGameplayTag UGA_Interact::BlockInteractTag()
{
    return TAG_BlockInteract;
}

UGA_Interact::UGA_Interact()
{
    InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
    NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalPredicted;
    bServerRespectsRemoteAbilityCancellation = false;
    ActivationBlockedTags.AddTag(TAG_BlockInteract);
}

bool UGA_Interact::CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
    const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* RelevantTags) const
{
    if (!Info || !Super::CanActivateAbility(Handle, Info, SourceTags, TargetTags, RelevantTags))
    {
        return false;
    }
    const UInteractComponent* Source = Cast<UInteractComponent>(GetSourceObject(Handle, Info));
    if (!IsValid(Source) || Source->GetOwner() != Info->AvatarActor.Get() || Source->IsInteracting() || Source->bEndingPlay)
    {
        return false;
    }
    // The server has no local camera for a remote player. It checks the submitted target below.
    return Info->IsLocallyControlled()
        ? Source->LocalPlayerController() && Source->CanCurrentFocusInteract()
        : Info->IsNetAuthority();
}

void UGA_Interact::ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
    FGameplayAbilityActivationInfo Activation, const FGameplayEventData* TriggerEventData)
{
    Component = Cast<UInteractComponent>(GetCurrentSourceObject());
    UAbilitySystemComponent* ASC = Info->AbilitySystemComponent.Get();
    bRemoteAuthority = Info->IsNetAuthority() && !Info->IsLocallyControlled();
    bResolved = false;
    bAwaitingTarget = false;
    bWasToggle = false;
    if (!Component.IsValid() || !ASC)
    {
        Reject();
        return;
    }

    BlockHandle = ASC->RegisterGameplayTagEvent(TAG_BlockInteract).AddUObject(this, &ThisClass::OnBlockChanged);
    FPredictionKey Prediction = Activation.GetActivationPredictionKey();
    if (bRemoteAuthority)
    {
        bAwaitingTarget = true;
        ASC->AbilityTargetDataSetDelegate(Handle, Prediction).AddUObject(this, &ThisClass::ReceiveTarget);
        for (const auto Event : InteractGAS::Events)
        {
            ASC->AbilityReplicatedEventDelegate(Event, Handle, Prediction).AddUObject(this, &ThisClass::ReceiveInput, Event);
        }
        GetWorld()->GetTimerManager().SetTimer(TargetTimeout, this, &ThisClass::Reject, 5.f, false);
        ASC->CallReplicatedTargetDataDelegatesIfSet(Handle, Prediction);
        return;
    }

    const FHitResult Hit = Component->FocusHit;
    Start(Hit, FGameplayTag());
}

void UGA_Interact::ReceiveTarget(const FGameplayAbilityTargetDataHandle& Data, FGameplayTag TypeTag)
{
    if (!bAwaitingTarget || bResolved)
    {
        return;
    }
    bAwaitingTarget = false;
    GetWorld()->GetTimerManager().ClearTimer(TargetTimeout);
    FHitResult Hit;
    FGameplayAbilityTargetDataHandle Extra;
    const bool bValid = InteractTargetPacket::Unpack(Data, Hit, Extra);
    // Copy the hit and retain the optional item before consuming the ASC's cached packet.
    GetAbilitySystemComponentFromActorInfo()->ConsumeClientReplicatedTargetData(CurrentSpecHandle,
        CurrentActivationInfo.GetActivationPredictionKey());
    if (!bValid)
    {
        Reject();
        return;
    }
    Start(Hit, TypeTag, MoveTemp(Extra));
}

void UGA_Interact::Start(const FHitResult& Hit, FGameplayTag ExpectedType, FGameplayAbilityTargetDataHandle Extra)
{
    UInteractComponent* Source = Component.Get();
    UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
    AActor* Target = Hit.GetActor();
    const bool bAuthority = CurrentActorInfo->IsNetAuthority();
    if (!Source || !ASC || Source->GetOwner() != CurrentActorInfo->AvatarActor.Get() || !IsValid(Target) || !Target->Implements<UInteractInterface>()
        || (Hit.GetComponent() && Hit.GetComponent()->GetOwner() != Target)
        || (bAuthority && !Source->ValidateInteractTarget(Target, Hit))
        || ASC->HasMatchingGameplayTag(TAG_BlockInteract) || !Source->CanUse(Hit))
    {
        Reject();
        return;
    }
    float HoldTime = IInteractInterface::DefaultHoldTime;
    const EInteractType Type = IInteractInterface::Execute_GetInteractType(Target, Source->Pawn(), Source, Hit, HoldTime);
    const FGameplayTag TypeTag = InteractGAS::TypeTag(Type);
    if ((bRemoteAuthority && ExpectedType != TypeTag)
        || (!bRemoteAuthority && !Source->BuildInteractTargetData(Target, Hit, Extra))
        || !InteractTargetPacket::IsValidExtra(Extra)
        || bResolved || !IsValid(Target) || !Component.IsValid()
        || (bAuthority && !Source->ValidateInteractTargetData(Target, Hit, Extra))
        || bResolved || !IsValid(Target) || !Component.IsValid()
        || !CommitAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo)
        || bResolved || !IsValid(Target) || !Component.IsValid())
    {
        Reject();
        return;
    }
    if (!bAuthority)
    {
        FPredictionKey Prediction = CurrentActivationInfo.GetActivationPredictionKey();
        // Keep the hit after an instantaneous local end. GAS may reject the activation itself.
        Source->PendingPredictions.Add(Key(), {Hit, {}, Extra});
        Prediction.NewRejectedDelegate().BindUObject(Source, &UInteractComponent::RejectPrediction, Key());
        const auto Data = InteractTargetPacket::Pack(Hit, Extra);
        ASC->CallServerSetReplicatedTargetData(CurrentSpecHandle, Prediction, Data, TypeTag, ASC->ScopedPredictionKey);
    }
    bWasToggle = Type == EInteractType::Toggle;
    Source->StartInteraction(this, Hit, Type, HoldTime, Extra);
}

void UGA_Interact::InputPressed(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
    FGameplayAbilityActivationInfo Activation)
{
    if (Info->IsLocallyControlled() && Component.IsValid() && Component->ActiveType == EInteractType::Toggle)
    {
        Component->FinishInteract();
    }
}

void UGA_Interact::InputReleased(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
    FGameplayAbilityActivationInfo Activation)
{
    if (Info->IsLocallyControlled() && Component.IsValid() && Component->ActiveType == EInteractType::Hold)
    {
        // Only the component tick advances the timer. Release can still observe a custom completion.
        Component->AdvanceInteraction(0.f);
        if (Component.IsValid() && Component->ActiveAbility.Get() == this)
        {
            Component->Complete(EInteractResult::Released);
        }
    }
}

void UGA_Interact::ReceiveInput(EAbilityGenericReplicatedEvent::Type Event)
{
    GetAbilitySystemComponentFromActorInfo()->ConsumeGenericReplicatedEvent(Event, CurrentSpecHandle,
        CurrentActivationInfo.GetActivationPredictionKey());
    UInteractComponent* Source = Component.Get();
    if (!Source || Source->ActiveAbility.Get() != this || bResolved)
    {
        return;
    }
    if (Event == EAbilityGenericReplicatedEvent::GenericCancel)
    {
        Source->CancelInteract();
    }
    else if (Event == EAbilityGenericReplicatedEvent::InputPressed && Source->ActiveType == EInteractType::Toggle)
    {
        Source->FinishInteract();
    }
    else if (Event == EAbilityGenericReplicatedEvent::InputReleased && Source->ActiveType == EInteractType::Hold)
    {
        Source->AdvanceInteraction(0.f);
        if (Source->ActiveAbility.Get() == this)
        {
            Source->Complete(EInteractResult::Released);
        }
    }
}

void UGA_Interact::OnBlockChanged(FGameplayTag Tag, int32 Count)
{
    if (Count > 0 && !bResolved)
    {
        if (Component.IsValid() && Component->ActiveAbility.Get() == this)
        {
            Component->CancelInteract();
        }
        else
        {
            Reject();
        }
    }
}

void UGA_Interact::Reject()
{
    // A local builder can decline after activation. Unblock the remote waiter without starting an interaction.
    if (!bResolved && CurrentActorInfo && !CurrentActorInfo->IsNetAuthority() && Component.IsValid()
        && !Component->PendingPredictions.Contains(Key()))
    {
        if (auto* ASC = GetAbilitySystemComponentFromActorInfo())
        {
            ASC->CallServerSetReplicatedTargetData(CurrentSpecHandle, CurrentActivationInfo.GetActivationPredictionKey(),
                FGameplayAbilityTargetDataHandle(), FGameplayTag(), ASC->ScopedPredictionKey);
        }
    }
    Resolve(EInteractResult::NetworkInvalid, false);
}

void UGA_Interact::Resolve(EInteractResult Result, bool bFromAuthority)
{
    if (bResolved)
    {
        return;
    }
    bResolved = true;
    if (CurrentActorInfo->IsNetAuthority())
    {
        if (bRemoteAuthority && Component.IsValid())
        {
            Component->ClientResolveInteract(Key(), Result);
        }
    }
    else if (!bFromAuthority && Component.IsValid())
    {
        // Never send client completion as proof of progress. A Hold finishes on server alpha.
        EAbilityGenericReplicatedEvent::Type Event = EAbilityGenericReplicatedEvent::MAX;
        if (Result == EInteractResult::Released)
        {
            Event = EAbilityGenericReplicatedEvent::InputReleased;
        }
        else if (Result == EInteractResult::Cancelled)
        {
            Event = EAbilityGenericReplicatedEvent::GenericCancel;
        }
        else if (Result == EInteractResult::Finished && bWasToggle)
        {
            Event = EAbilityGenericReplicatedEvent::InputPressed;
        }
        if (Event != EAbilityGenericReplicatedEvent::MAX)
        {
            if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
            {
                FScopedPredictionWindow Window(ASC, true);
                ASC->ServerSetReplicatedEvent(Event, CurrentSpecHandle, CurrentActivationInfo.GetActivationPredictionKey(),
                    ASC->ScopedPredictionKey);
            }
        }
    }
    if (!bInsideEnd)
    {
        EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, false,
            Result == EInteractResult::NetworkInvalid || Result == EInteractResult::Cancelled);
    }
}

void UGA_Interact::EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
    FGameplayAbilityActivationInfo Activation, bool bReplicateEndAbility, bool bWasCancelled)
{
    if (bInsideEnd || !IsEndAbilityValid(Handle, Info))
    {
        return;
    }
    TGuardValue<bool> Guard(bInsideEnd, true);
    if (GetWorld())
    {
        GetWorld()->GetTimerManager().ClearTimer(TargetTimeout);
    }
    if (UAbilitySystemComponent* ASC = Info->AbilitySystemComponent.Get())
    {
        ASC->RegisterGameplayTagEvent(TAG_BlockInteract).Remove(BlockHandle);
        if (bRemoteAuthority)
        {
            const FPredictionKey Prediction = Activation.GetActivationPredictionKey();
            ASC->AbilityTargetDataSetDelegate(Handle, Prediction).RemoveAll(this);
            for (const auto Event : InteractGAS::Events)
            {
                ASC->AbilityReplicatedEventDelegate(Event, Handle, Prediction).RemoveAll(this);
            }
        }
    }
    if (!bResolved)
    {
        if (Component.IsValid() && Component->ActiveAbility.Get() == this)
        {
            Component->CancelInteract();
        }
        else
        {
            Reject();
        }
    }
    Component.Reset();
    // Result and input use activation-keyed messages, so GAS must not end the peer ahead of validation.
    Super::EndAbility(Handle, Info, Activation, false, bWasCancelled);
}
