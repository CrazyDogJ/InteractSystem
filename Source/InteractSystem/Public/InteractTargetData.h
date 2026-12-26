#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbilityTargetTypes.h"
#include "GameplayTagContainer.h"
#include "InteractTargetData.generated.h"

/** Small, typed option selected by the caller. Projects can also supply their own GAS target data struct. */
USTRUCT()
struct INTERACTSYSTEM_API FInteractSelectionTargetData : public FGameplayAbilityTargetData
{
    GENERATED_BODY()

    UPROPERTY()
    FGameplayTag Type;

    UPROPERTY()
    int32 Index = INDEX_NONE;

    UPROPERTY()
    int32 Revision = 0;

    UPROPERTY()
    FGuid RequestId;

    virtual UScriptStruct* GetScriptStruct() const override { return StaticStruct(); }

    bool NetSerialize(FArchive& Ar, UPackageMap* Map, bool& bOutSuccess)
    {
        bool bTagOK = false;
        const bool bMapped = Type.NetSerialize(Ar, Map, bTagOK);
        Ar << Index << Revision << RequestId;
        bOutSuccess = bTagOK && !Ar.IsError();
        return bMapped;
    }
};

template<>
struct TStructOpsTypeTraits<FInteractSelectionTargetData> : TStructOpsTypeTraitsBase2<FInteractSelectionTargetData>
{
    enum { WithNetSerializer = true };
};
