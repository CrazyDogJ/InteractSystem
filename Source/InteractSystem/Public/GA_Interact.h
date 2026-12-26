#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "InteractTypes.h"
#include "GA_Interact.generated.h"

class UInteractComponent;

/** A predicted GAS activation carries exactly one interaction request. */
UCLASS(Blueprintable)
class INTERACTSYSTEM_API UGA_Interact : public UGameplayAbility
{
    GENERATED_BODY()

public:
    UGA_Interact();
    virtual bool CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
        const FGameplayTagContainer* SourceTags = nullptr, const FGameplayTagContainer* TargetTags = nullptr,
        FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;

protected:
    virtual void ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
        FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
    virtual void InputPressed(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
        FGameplayAbilityActivationInfo ActivationInfo) override;
    virtual void InputReleased(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
        FGameplayAbilityActivationInfo ActivationInfo) override;
    virtual void EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
        FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

private:
    friend class UInteractComponent;
    static FGameplayTag BlockInteractTag();
    void ReceiveTarget(const FGameplayAbilityTargetDataHandle& Data, FGameplayTag TypeTag);
    void ReceiveInput(EAbilityGenericReplicatedEvent::Type Event);
    void Start(const FHitResult& Hit, FGameplayTag ExpectedType, FGameplayAbilityTargetDataHandle Extra = {});
    void OnBlockChanged(FGameplayTag Tag, int32 Count);
    void Reject();
    void Resolve(EInteractResult Result, bool bFromAuthority);
    int32 Key() const { return CurrentActivationInfo.GetActivationPredictionKey().Current; }

    TWeakObjectPtr<UInteractComponent> Component;
    FDelegateHandle BlockHandle;
    FTimerHandle TargetTimeout;
    bool bRemoteAuthority = false;
    bool bAwaitingTarget = false;
    bool bWasToggle = false;
    bool bResolved = false;
    bool bInsideEnd = false;
};
