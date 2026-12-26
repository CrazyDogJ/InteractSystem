#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayAbilitySpecHandle.h"
#include "GameplayTagContainer.h"
#include "Engine/HitResult.h"
#include "InteractTypes.h"
#include "InteractTargetData.h"
#include "InteractComponent.generated.h"

class UAbilitySystemComponent;
class UGameplayAbility;
class UGA_Interact;
class UInteractUserWidget;
class UInteractCameraModifier;
class UMaterialInterface;
class APlayerCameraManager;
class UAnimInstance;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FInteractActorEvent, AActor*, Target);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FInteractCanEvent, bool, bAllowed);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FInteractProgressEvent, float, Alpha);

UCLASS(Blueprintable, ClassGroup=(Interaction), meta=(BlueprintSpawnableComponent, DisplayName="Interact Component"))
class INTERACTSYSTEM_API UInteractComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UInteractComponent();
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Interact|Ability")
    TSubclassOf<UGameplayAbility> InteractAbilityClass;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Interact|Display")
    TSubclassOf<UInteractUserWidget> InteractWidgetClass;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Interact|Display")
    TObjectPtr<UMaterialInterface> InteractPostProcessMaterial;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Interact|Stencil")
    FGameplayTag StencilSourceTag;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Interact|Stencil", meta=(ClampMin="0", ClampMax="255"))
    int32 StencilValue = 1;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Interact|Stencil")
    int32 StencilPriority = 0;

    /** Controls only the highlight during an active Toggle. The widget and exit input stay on the original actor. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Interact|Stencil")
    EInteractToggleHighlightMode ToggleHighlightMode = EInteractToggleHighlightMode::Disabled;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Interact|Trace", meta=(ClampMin="0", Units="cm"))
    float TraceDistance = 500.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Interact|Trace")
    TEnumAsByte<ECollisionChannel> TraceChannel = ECC_Visibility;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Interact|Validation", meta=(ClampMin="0", Units="cm"))
    float ValidationDistance = 500.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Interact|Validation")
    TEnumAsByte<ECollisionChannel> ValidationTraceChannel = ECC_Visibility;

    /** For Pawn targets such as clustered vehicles, use the authoritative actor origin for both
     * distance and obstruction checks. Disabled preserves collision-bounds center validation. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Interact|Validation")
    bool bValidatePawnAtActorLocation = false;

    UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Interact")
    bool GetInteractHitResult(FHitResult& OutHitResult) const;

    UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Interact")
    int32 GetInteractInputID() const;

    UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Interact")
    bool ShouldInterruptInteract() const;

    UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Interact")
    bool ValidateInteractTarget(AActor* TargetActor, const FHitResult& HitResult) const;

    /** Called once on the initiating machine, before commit. Empty data preserves the original hit-only path. */
    UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Interact|Target Data")
    bool BuildInteractTargetData(AActor* TargetActor, const FHitResult& HitResult, FGameplayAbilityTargetDataHandle& OutData) const;

    /** Authority-only, before commit. Validate against this pawn and the authoritative target, including missing data. */
    UFUNCTION(BlueprintNativeEvent, BlueprintCallable, BlueprintAuthorityOnly, Category="Interact|Target Data")
    bool ValidateInteractTargetData(AActor* TargetActor, const FHitResult& HitResult,
        const FGameplayAbilityTargetDataHandle& Data) const;

    /** Reads this callback's data, including late rejection, or the active interaction outside callbacks. */
    UFUNCTION(BlueprintPure, Category="Interact|Target Data")
    FGameplayAbilityTargetDataHandle GetInteractTargetData() const;

    /** A fresh correlation ID is generated once per execution. */
    UFUNCTION(BlueprintCallable, Category="Interact|Target Data")
    static FGameplayAbilityTargetDataHandle MakeInteractSelection(FGameplayTag Type, int32 Index, int32 Revision);

    UFUNCTION(BlueprintPure, Category="Interact|Target Data")
    static bool ReadInteractSelection(const FGameplayAbilityTargetDataHandle& Data, FGameplayTag& OutType,
        int32& OutIndex, int32& OutRevision, FGuid& OutRequestId);

    UFUNCTION(BlueprintPure, Category="Interact|Target Data")
    static bool HasInteractTargetData(const FGameplayAbilityTargetDataHandle& Data) { return Data.Num() != 0; }

    UFUNCTION(BlueprintCallable, Category="Interact")
    void CancelInteract();

    /** Force completion on authority. Predicting clients can finish Hold only at full progress. */
    UFUNCTION(BlueprintCallable, Category="Interact")
    void FinishInteract();

    UFUNCTION(BlueprintPure, Category="Interact")
    bool IsInteracting() const { return bInteracting; }

    UFUNCTION(BlueprintPure, Category="Interact")
    AActor* GetCurrentFocusActor() const { return FocusActor.Get(); }

    UFUNCTION(BlueprintPure, Category="Interact")
    AActor* GetCurrentDisplayActor() const { return DisplayActor.Get(); }

    UFUNCTION(BlueprintPure, Category="Interact")
    AActor* GetCurrentInteractingActor() const { return ActiveHit.GetActor(); }

    UFUNCTION(BlueprintPure, Category="Interact")
    EInteractType GetCurrentInteractType() const { return ActiveType; }

    /** Cached progress for both timed and custom Holds. Safe to read from the UI. */
    UFUNCTION(BlueprintPure, Category="Interact")
    float GetCurrentInteractAlpha() const { return Alpha; }

    /** Duration captured for this Hold in seconds. Zero outside a Hold. */
    UFUNCTION(BlueprintPure, Category="Interact")
    float GetCurrentHoldTime() const { return CurrentHoldTime; }

    /** Seconds left. With custom progress this is a linear estimate. */
    UFUNCTION(BlueprintPure, Category="Interact")
    float GetRemainingHoldTime() const { return CurrentHoldTime * (1.f - Alpha); }

    UFUNCTION(BlueprintPure, Category="Interact")
    FHitResult GetCurrentFocusHitResult() const { return FocusHit; }

    UFUNCTION(BlueprintPure, Category="Interact")
    FHitResult GetInteractStartHitResult() const { return ActiveHit; }

    UFUNCTION(BlueprintPure, Category="Interact")
    bool CanCurrentFocusInteract() const;

    UPROPERTY(Transient, BlueprintReadOnly, Category="Interact|Display")
    TObjectPtr<UInteractUserWidget> InteractWidget;

    UPROPERTY(Transient, BlueprintReadOnly, Category="Interact|Display")
    TObjectPtr<UInteractCameraModifier> InteractCameraModifier;

    UPROPERTY(BlueprintAssignable, Category="Interact")
    FInteractActorEvent OnFocusActorChanged;

    UPROPERTY(BlueprintAssignable, Category="Interact")
    FInteractActorEvent OnInteractStarted;

    UPROPERTY(BlueprintAssignable, Category="Interact")
    FInteractActorEvent OnInteractReleased;

    UPROPERTY(BlueprintAssignable, Category="Interact")
    FInteractActorEvent OnInteractFinished;

    UPROPERTY(BlueprintAssignable, Category="Interact")
    FInteractActorEvent OnInteractCancelled;

    UPROPERTY(BlueprintAssignable, Category="Interact")
    FInteractActorEvent OnInteractNetworkInvalid;

    UPROPERTY(BlueprintAssignable, Category="Interact")
    FInteractCanEvent OnCanInteractChanged;

    UPROPERTY(BlueprintAssignable, Category="Interact")
    FInteractProgressEvent OnInteractAlphaChanged;

    UFUNCTION(BlueprintCallable, Category="Interact|Montage")
    void RequestInteractMontage(UAnimMontage* Montage, FName SectionName = NAME_None, bool bPlayImmediately = true);

    /** Forget the restore request without interfering with an exit animation. */
    UFUNCTION(BlueprintCallable, Category="Interact|Montage")
    void ClearInteractMontage();

    UFUNCTION(BlueprintCallable, Category="Interact|Montage")
    void StopInteractMontage();

    UFUNCTION(BlueprintCallable, Category="Interact|Montage")
    bool RestoreInteractMontage();

    UFUNCTION(BlueprintPure, Category="Interact|Montage")
    FInteractMontageData GetInteractMontage() const { return MontageData; }

private:
    friend class UGA_Interact;
    APawn* Pawn() const;
    APlayerController* LocalPlayerController() const;
    UAbilitySystemComponent* FindInteractASC() const;
    void UpdateGrant();
    void RevokeGrant();
    void UpdateLocalDisplay(APlayerController* PC);
    void RemoveLocalDisplay();
    void UpdateFocus();
    void RefreshDisplay();
    void SetDisplayASC(UAbilitySystemComponent* ASC);
    void OnDisplayBlockChanged(FGameplayTag Tag, int32 Count);
    void RefreshAvailability(bool bNewTarget);
    bool IsInteractAvailable(const FHitResult& Hit) const;
    void ClearDisplayTarget();
    void SetStencil(AActor* Target);
    bool CanUse(const FHitResult& Hit) const;
    void AdvanceInteraction(float DeltaSeconds);
    void StartInteraction(UGA_Interact* Ability, const FHitResult& Hit, EInteractType Type, float HoldTime, const FGameplayAbilityTargetDataHandle& Data);
    void SetInteractAlpha(float Value);
    void Complete(EInteractResult Result, bool bFromAuthority = false);
    void NotifyResult(EInteractResult Result, const FHitResult& Hit, const FGameplayAbilityTargetDataHandle& Data);
    void RejectPrediction(int32 Key);

    UFUNCTION(Client, Reliable)
    void ClientResolveInteract(int32 Key, EInteractResult Result);

    UFUNCTION()
    void OnControllerChanged(APawn* InPawn, AController* OldController, AController* NewController);

    UFUNCTION()
    void OnInteractTargetEndPlay(AActor* Target, EEndPlayReason::Type Reason);

    TWeakObjectPtr<UAbilitySystemComponent> GrantedASC;
    FGameplayAbilitySpecHandle GrantHandle;
    float GrantRetrySeconds = 0.f;
    TWeakObjectPtr<APlayerController> DisplayController;
    TWeakObjectPtr<UAbilitySystemComponent> DisplayASC;
    FDelegateHandle DisplayBlockHandle;
    TWeakObjectPtr<APlayerCameraManager> CameraManager;
    TWeakObjectPtr<AActor> StencilActor;
    TWeakObjectPtr<AActor> DisplayActor;
    TWeakObjectPtr<AActor> FocusActor;
    TWeakObjectPtr<UGA_Interact> ActiveAbility;
    FHitResult FocusHit;
    FHitResult ActiveHit;
    EInteractType ActiveType = EInteractType::Instant;
    float CurrentHoldTime = 0.f;
    double HoldElapsedTime = 0.0;
    bool bUseCustomAlpha = false;
    float Alpha = 0.f;
    bool bInteracting = false;
    bool bLastCanInteract = false;
    bool bRemovingDisplay = false;
    bool bEndingPlay = false;

    struct FPendingPrediction
    {
        FHitResult Hit;
        TOptional<EInteractResult> PredictedResult;
        FGameplayAbilityTargetDataHandle TargetData;
    };
    TMap<int32, FPendingPrediction> PendingPredictions;

    UPROPERTY(ReplicatedUsing=OnRep_MontageData)
    FInteractMontageData MontageData;

    UFUNCTION()
    void OnRep_MontageData();

    UFUNCTION(NetMulticast, Reliable)
    void MulticastStopMontage(UAnimMontage* Montage);

    UAnimInstance* FindAnimInstance() const;
    void RefreshMontage();
    FGameplayAbilityTargetDataHandle ActiveTargetData;
    const FGameplayAbilityTargetDataHandle* CallbackTargetData = nullptr;

    TWeakObjectPtr<UAnimInstance> LastAnimInstance;
    bool bRestorePending = false;
};
