#pragma once

#include "InteractTargetData.h"

namespace InteractTargetPacket
{
    // Keep the exact single-hit format as item zero. One optional polymorphic item belongs to the project.
    inline bool IsValidExtra(const FGameplayAbilityTargetDataHandle& Data)
    {
        if (Data.Num() == 0) return true;
        if (Data.Num() != 1 || !Data.IsValid(0)) return false;
        const auto* Item = Data.Get(0);
        const UScriptStruct* Type = Item->GetScriptStruct();
        if (!Type || !(Type->StructFlags & STRUCT_NetSerializeNative)) return false;
        return Type != FInteractSelectionTargetData::StaticStruct()
            || static_cast<const FInteractSelectionTargetData*>(Item)->RequestId.IsValid();
    }

    inline FGameplayAbilityTargetDataHandle Pack(const FHitResult& Hit, const FGameplayAbilityTargetDataHandle& Extra)
    {
        FGameplayAbilityTargetDataHandle Packet(new FGameplayAbilityTargetData_SingleTargetHit(Hit));
        Packet.Append(Extra);
        return Packet;
    }

    inline bool Unpack(const FGameplayAbilityTargetDataHandle& Packet, FHitResult& Hit, FGameplayAbilityTargetDataHandle& Extra)
    {
        Extra.Clear();
        Hit = FHitResult();
        const auto* Item = Packet.Get(0);
        if (!Item || Packet.Num() > 2 || Item->GetScriptStruct() != FGameplayAbilityTargetData_SingleTargetHit::StaticStruct())
            return false;
        if (Packet.Num() == 2)
        {
            Extra.Data.Add(Packet.Data[1]);
            if (!IsValidExtra(Extra)) return false;
        }
        Hit = *Item->GetHitResult();
        return true;
    }
}
