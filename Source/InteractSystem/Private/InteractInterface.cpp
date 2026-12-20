#include "InteractInterface.h"

EInteractType IInteractInterface::GetInteractType_Implementation(APawn*, UInteractComponent*, const FHitResult&, float& HoldTime) const
{
    HoldTime = DefaultHoldTime;
    return EInteractType::Instant;
}

bool IInteractInterface::GetInteractAlpha_Implementation(APawn*, UInteractComponent*, const FHitResult&, float& OutAlpha) const
{
    OutAlpha = 0.f;
    return false;
}

bool IInteractInterface::CanInteract_Implementation(APawn*, UInteractComponent*, const FHitResult&) const
{
    return true;
}
