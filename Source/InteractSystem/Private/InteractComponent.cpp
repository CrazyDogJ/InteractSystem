#include "InteractComponent.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Engine/World.h"
#include "GA_Interact.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"
#include "InteractInterface.h"
#include "NativeGameplayTags.h"

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_InteractStencil, "Stencil.Interact");

UInteractComponent::UInteractComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.TickGroup = TG_PostPhysics;
    SetIsReplicatedByDefault(true);
    InteractAbilityClass = UGA_Interact::StaticClass();
    StencilSourceTag = TAG_InteractStencil;
}

APawn* UInteractComponent::Pawn() const
{
    return Cast<APawn>(GetOwner());
}

void UInteractComponent::BeginPlay()
{
    Super::BeginPlay();
    bEndingPlay = false;
    if (!Pawn())
    {
        SetComponentTickEnabled(false);
        return;
    }
    Pawn()->ReceiveControllerChangedDelegate.AddUniqueDynamic(this, &ThisClass::OnControllerChanged);
    UpdateGrant();
    UpdateLocalDisplay(LocalPlayerController());
    bRestorePending = MontageData.Montage != nullptr;
    RefreshMontage();
}

void UInteractComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    bEndingPlay = true;
    if (APawn* OwnerPawn = Pawn())
    {
        OwnerPawn->ReceiveControllerChangedDelegate.RemoveDynamic(this, &ThisClass::OnControllerChanged);
    }
    CancelInteract();
    PendingPredictions.Reset();
    ClearInteractMontage();
    RemoveLocalDisplay();
    RevokeGrant();
    Super::EndPlay(Reason);
}

void UInteractComponent::OnControllerChanged(APawn* InPawn, AController* OldController, AController* NewController)
{
    if (OldController != NewController && OldController)
    {
        CancelInteract();
        PendingPredictions.Reset();
        RemoveLocalDisplay();
    }
    if (!bEndingPlay)
    {
        GrantRetrySeconds = 0.f;
        UpdateLocalDisplay(LocalPlayerController());
    }
}

int32 UInteractComponent::GetInteractInputID_Implementation() const
{
    return INDEX_NONE;
}

UAbilitySystemComponent* UInteractComponent::FindInteractASC() const
{
    APawn* OwnerPawn = Pawn();
    UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(OwnerPawn);
    if (!ASC && OwnerPawn && OwnerPawn->GetPlayerState())
    {
        ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(OwnerPawn->GetPlayerState());
    }
    return IsValid(ASC) ? ASC : nullptr;
}

void UInteractComponent::UpdateGrant()
{
    APawn* OwnerPawn = Pawn();
    if (!OwnerPawn || !OwnerPawn->HasAuthority() || !InteractAbilityClass || bEndingPlay)
    {
        return;
    }
    UAbilitySystemComponent* ASC = GrantedASC.Get();
    if (ASC && ASC->GetAvatarActor() == OwnerPawn && ASC->FindAbilitySpecFromHandle(GrantHandle))
    {
        return;
    }
    RevokeGrant();
    ASC = FindInteractASC();
    // A PlayerState can outlive multiple pawns. Wait for InitAbilityActorInfo.
    if (IsValid(ASC) && ASC->GetAvatarActor() == OwnerPawn && ASC->GetOwnerActor())
    {
        GrantedASC = ASC;
        GrantHandle = ASC->GiveAbility(FGameplayAbilitySpec(InteractAbilityClass, 1, GetInteractInputID(), this));
    }
}

void UInteractComponent::RevokeGrant()
{
    if (GrantedASC.IsValid() && GrantHandle.IsValid())
    {
        GrantedASC->ClearAbility(GrantHandle);
    }
    GrantedASC.Reset();
    GrantHandle = FGameplayAbilitySpecHandle();
}

void UInteractComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
    Super::TickComponent(DeltaTime, TickType, TickFunction);
    if (bEndingPlay || !Pawn())
    {
        return;
    }
    // ASC discovery may involve looking through the Pawn and its PlayerState.
    // Retry delayed setup without scanning the ability list every frame.
    GrantRetrySeconds -= DeltaTime;
    if (GrantRetrySeconds <= 0.f || (GrantedASC.IsValid() && GrantedASC->GetAvatarActor() != GetOwner()))
    {
        UpdateGrant();
        GrantRetrySeconds = 0.25f;
    }
    RefreshMontage();
    APlayerController* PC = LocalPlayerController();
    if (!PC && !DisplayController.IsExplicitlyNull())
    {
        CancelInteract();
    }
    UpdateLocalDisplay(PC);
    if (PC)
    {
        UpdateFocus();
    }
    if (bInteracting)
    {
        AdvanceInteraction(DeltaTime);
    }
    if (DisplayController.IsValid() && !bEndingPlay)
    {
        RefreshDisplay();
    }
}

bool UInteractComponent::ValidateInteractTarget_Implementation(AActor* Target, const FHitResult& Hit) const
{
    const APawn* OwnerPawn = Pawn();
    if (!IsValid(Target) || !OwnerPawn || !GetWorld() || Target == OwnerPawn)
    {
        return false;
    }
    // Never trust client trace origins or distances. Only use authoritative world transforms.
    const FVector Start = OwnerPawn->GetActorLocation();
    FVector End = Target->GetActorLocation();
    if (!bValidatePawnAtActorLocation || !Target->IsA<APawn>())
    {
        FVector Extent;
        Target->GetActorBounds(true, End, Extent);
    }
    if (FVector::DistSquared(Start, End) > FMath::Square(ValidationDistance))
    {
        return false;
    }
    FCollisionQueryParams Params(SCENE_QUERY_STAT(InteractValidation), false, OwnerPawn);
    Params.AddIgnoredActor(Target);
    return !GetWorld()->LineTraceTestByChannel(Start, End, ValidationTraceChannel, Params);
}

bool UInteractComponent::ShouldInterruptInteract_Implementation() const
{
    // TODO: Actor-only focus. Optionally distinguish different hit components on the same actor.
    return GetCurrentFocusActor() != GetCurrentInteractingActor();
}

bool UInteractComponent::CanUse(const FHitResult& Hit) const
{
    AActor* Target = Hit.GetActor();
    if (!IsValid(Target) || !Target->Implements<UInteractInterface>())
    {
        return false;
    }
    // Blueprint-only implementations have no native interface vtable to supply the default.
    if (!Cast<IInteractInterface>(Target) && !Target->FindFunction(GET_FUNCTION_NAME_CHECKED(IInteractInterface, CanInteract)))
    {
        return true;
    }
    return IInteractInterface::Execute_CanInteract(Target, Pawn(), const_cast<UInteractComponent*>(this), Hit);
}

bool UInteractComponent::IsInteractAvailable(const FHitResult& Hit) const
{
    if (!CanUse(Hit))
    {
        return false;
    }
    const UAbilitySystemComponent* ASC = DisplayASC.Get();
    const UGameplayAbility* Ability = InteractAbilityClass.GetDefaultObject();
    // CanActivateAbility calls back into CanCurrentFocusInteract and rejects an already active Hold/Toggle.
    // Query the GAS blockers directly, keeping target eligibility separate from activation restrictions.
    return ASC && Ability && !ASC->HasMatchingGameplayTag(UGA_Interact::BlockInteractTag())
        && !ASC->GetUserAbilityActivationInhibited() && !ASC->IsAbilityInputBlocked(GetInteractInputID())
        && Ability->DoesAbilitySatisfyTagRequirements(*ASC);
}

bool UInteractComponent::CanCurrentFocusInteract() const
{
    return FocusActor.IsValid() && IsInteractAvailable(FocusHit);
}

void UInteractComponent::StartInteraction(UGA_Interact* Ability, const FHitResult& Hit, EInteractType Type, float HoldTime,
    const FGameplayAbilityTargetDataHandle& Data)
{
    ActiveTargetData = Data;
    TGuardValue<const FGameplayAbilityTargetDataHandle*> EventData(CallbackTargetData, &Data);
    ActiveAbility = Ability;
    ActiveHit = Hit;
    ActiveType = Type;
    bInteracting = true;

    AActor* Target = Hit.GetActor();
    if (Type != EInteractType::Instant)
    {
        Target->OnEndPlay.AddUniqueDynamic(this, &ThisClass::OnInteractTargetEndPlay);
    }
    if (Type == EInteractType::Hold)
    {
        CurrentHoldTime = FMath::IsFinite(HoldTime) && HoldTime > 0.f
            ? HoldTime : IInteractInterface::DefaultHoldTime;
    }

    IInteractInterface::Execute_InteractStart(Target, Pawn(), this, Hit);
    // Start may synchronously destroy the target or finish the interaction.
    if (!bInteracting || ActiveAbility.Get() != Ability)
    {
        return;
    }
    if (Type != EInteractType::Instant && !IsValid(Target))
    {
        CancelInteract();
        return;
    }

    float InitialAlpha = 0.f;
    if (Type == EInteractType::Hold)
    {
        // Let the actor initialise its progress in InteractStart. Only this first bool selects the source.
        const bool bCustom = IInteractInterface::Execute_GetInteractAlpha(Target, Pawn(), this, Hit, InitialAlpha);
        if (!bInteracting || ActiveAbility.Get() != Ability)
        {
            return;
        }
        bUseCustomAlpha = bCustom;
    }
    OnInteractStarted.Broadcast(IsValid(Target) ? Target : nullptr);
    if (!bInteracting || ActiveAbility.Get() != Ability)
    {
        return;
    }
    if (Type == EInteractType::Instant)
    {
        Complete(EInteractResult::Instant);
    }
    else if (bUseCustomAlpha)
    {
        SetInteractAlpha(InitialAlpha);
        if (Alpha >= 1.f)
        {
            FinishInteract();
        }
    }
}

void UInteractComponent::OnInteractTargetEndPlay(AActor* Target, EEndPlayReason::Type Reason)
{
    if (bInteracting && Target == ActiveHit.GetActor())
    {
        CancelInteract();
    }
}

void UInteractComponent::SetInteractAlpha(float Value)
{
    const float Next = FMath::IsFinite(Value) ? FMath::Clamp(Value, 0.f, 1.f) : 0.f;
    if (Next != Alpha)
    {
        Alpha = Next;
        OnInteractAlphaChanged.Broadcast(Next);
    }
}

void UInteractComponent::AdvanceInteraction(float DeltaSeconds)
{
    AActor* Target = ActiveHit.GetActor();
    if (!ActiveAbility.IsValid() || !IsValid(Target) || Target->IsActorBeingDestroyed())
    {
        CancelInteract();
        return;
    }
    if (ActiveType == EInteractType::Hold)
    {
        if (Pawn()->HasAuthority() && !ValidateInteractTarget(Target, ActiveHit))
        {
            Complete(EInteractResult::NetworkInvalid);
            return;
        }
        if (LocalPlayerController() && ShouldInterruptInteract())
        {
            CancelInteract();
            return;
        }
        if (!bInteracting || !IsValid(Target))
        {
            CancelInteract();
            return;
        }
        if (bUseCustomAlpha)
        {
            float Value = 0.f;
            // Ignore changes to the return flag. Only the custom value is sampled again.
            IInteractInterface::Execute_GetInteractAlpha(Target, Pawn(), this, ActiveHit, Value);
            if (!bInteracting)
            {
                return;
            }
            SetInteractAlpha(Value);
        }
        else
        {
            HoldElapsedTime += FMath::Max(DeltaSeconds, 0.f);
            SetInteractAlpha(static_cast<float>(HoldElapsedTime / CurrentHoldTime));
        }
        // Completing an interaction can itself make the target unavailable.
        if (Alpha >= 1.f)
        {
            FinishInteract();
            return;
        }
    }
    if (bInteracting && !CanUse(ActiveHit))
    {
        CancelInteract();
    }
}

void UInteractComponent::FinishInteract()
{
    if (!bInteracting)
    {
        return;
    }
    AActor* Target = ActiveHit.GetActor();
    if (!IsValid(Target) || Target->IsActorBeingDestroyed() || !Target->HasActorBegunPlay())
    {
        CancelInteract();
        return;
    }
    // Only authority can force a Hold to finish early. An early predicted end would
    // drop subsequent release input while leaving the server waiting for progress.
    if (ActiveType == EInteractType::Hold && !Pawn()->HasAuthority() && Alpha < 1.f)
    {
        return;
    }
    if (ActiveType == EInteractType::Hold && Pawn()->HasAuthority()
        && !ValidateInteractTarget(Target, ActiveHit))
    {
        Complete(EInteractResult::NetworkInvalid);
        return;
    }
    Complete(EInteractResult::Finished);
}

void UInteractComponent::CancelInteract()
{
    Complete(EInteractResult::Cancelled);
}

void UInteractComponent::Complete(EInteractResult Result, bool bFromAuthority)
{
    if (!bInteracting)
    {
        return;
    }
    UGA_Interact* Ability = ActiveAbility.Get();
    const FHitResult Hit = ActiveHit;
    const FGameplayAbilityTargetDataHandle Data = MoveTemp(ActiveTargetData);
    bInteracting = false;
    if (AActor* Target = Hit.GetActor(); Target && ActiveType != EInteractType::Instant)
    {
        Target->OnEndPlay.RemoveDynamic(this, &ThisClass::OnInteractTargetEndPlay);
    }
    ActiveAbility.Reset();
    ActiveHit = FHitResult();
    ActiveType = EInteractType::Instant;
    CurrentHoldTime = 0.f;
    HoldElapsedTime = 0.0;
    bUseCustomAlpha = false;
    const uint32 PreviousRequest = MontageData.Revision;
    SetInteractAlpha(0.f);
    if (Ability)
    {
        if (FPendingPrediction* Pending = PendingPredictions.Find(Ability->Key()))
        {
            Pending->PredictedResult = Result;
        }
        Ability->Resolve(Result, bFromAuthority);
    }
    NotifyResult(Result, Hit, Data);
    // Let the target explicitly stop the old montage during its exit callback.
    // Do not erase a new request made by that callback or by a new interaction.
    if (MontageData.Revision == PreviousRequest)
    {
        ClearInteractMontage();
    }
}

void UInteractComponent::NotifyResult(EInteractResult Result, const FHitResult& Hit,
    const FGameplayAbilityTargetDataHandle& Data)
{
    TGuardValue<const FGameplayAbilityTargetDataHandle*> EventData(CallbackTargetData, &Data);
    AActor* Target = Hit.GetActor();
    if (!IsValid(Target) || Target->IsActorBeingDestroyed() || !Target->HasActorBegunPlay())
    {
        Target = nullptr;
    }
    switch (Result)
    {
    case EInteractResult::Released:
        if (Target) IInteractInterface::Execute_InteractReleased(Target, Pawn(), this, Hit);
        OnInteractReleased.Broadcast(Target);
        break;
    case EInteractResult::Finished:
        if (Target) IInteractInterface::Execute_InteractFinish(Target, Pawn(), this, Hit);
        OnInteractFinished.Broadcast(Target);
        break;
    case EInteractResult::Cancelled:
        if (Target) IInteractInterface::Execute_InteractCancelled(Target, Pawn(), this, Hit);
        OnInteractCancelled.Broadcast(Target);
        break;
    case EInteractResult::NetworkInvalid:
        if (Target) IInteractInterface::Execute_InteractNetworkInvalid(Target, Pawn(), this, Hit);
        OnInteractNetworkInvalid.Broadcast(Target);
        break;
    case EInteractResult::Instant:
        break;
    }
}

void UInteractComponent::RejectPrediction(int32 Key)
{
    ClientResolveInteract_Implementation(Key, EInteractResult::NetworkInvalid);
}

void UInteractComponent::ClientResolveInteract_Implementation(int32 Key, EInteractResult Result)
{
    FPendingPrediction Pending;
    if (!PendingPredictions.RemoveAndCopyValue(Key, Pending))
    {
        return;
    }
    if (ActiveAbility.IsValid() && ActiveAbility->Key() == Key)
    {
        Complete(Result, true);
    }
    else if (Pending.PredictedResult != Result)
    {
        // Late rejection of A must never end interaction B or clear B's montage.
        NotifyResult(EInteractResult::NetworkInvalid, Pending.Hit, Pending.TargetData);
    }
}
