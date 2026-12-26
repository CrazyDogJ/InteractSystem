#include "InteractTargetData.h"
#include "InteractComponent.h"

bool UInteractComponent::BuildInteractTargetData_Implementation(AActor*, const FHitResult&,
    FGameplayAbilityTargetDataHandle& OutData) const
{
    OutData.Clear();
    return true;
}

bool UInteractComponent::ValidateInteractTargetData_Implementation(AActor*, const FHitResult&,
    const FGameplayAbilityTargetDataHandle& Data) const
{
    // No project validator installed: never trust an unsolicited payload.
    return Data.Num() == 0;
}

FGameplayAbilityTargetDataHandle UInteractComponent::GetInteractTargetData() const
{
    return CallbackTargetData ? *CallbackTargetData : ActiveTargetData;
}

FGameplayAbilityTargetDataHandle UInteractComponent::MakeInteractSelection(FGameplayTag Type, int32 Index, int32 Revision)
{
    auto* Selection = new FInteractSelectionTargetData();
    Selection->Type = Type;
    Selection->Index = Index;
    Selection->Revision = Revision;
    Selection->RequestId = FGuid::NewGuid();
    return FGameplayAbilityTargetDataHandle(Selection);
}

bool UInteractComponent::ReadInteractSelection(const FGameplayAbilityTargetDataHandle& Data, FGameplayTag& OutType,
    int32& OutIndex, int32& OutRevision, FGuid& OutRequestId)
{
    OutType = {};
    OutIndex = INDEX_NONE;
    OutRevision = 0;
    OutRequestId.Invalidate();
    const auto* Item = Data.Num() == 1 ? Data.Get(0) : nullptr;
    if (!Item || Item->GetScriptStruct() != FInteractSelectionTargetData::StaticStruct()) return false;
    const auto* Selection = static_cast<const FInteractSelectionTargetData*>(Item);
    if (!Selection->RequestId.IsValid()) return false;
    OutType = Selection->Type;
    OutIndex = Selection->Index;
    OutRevision = Selection->Revision;
    OutRequestId = Selection->RequestId;
    return true;
}
