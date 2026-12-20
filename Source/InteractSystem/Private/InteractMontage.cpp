#include "InteractComponent.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "Net/UnrealNetwork.h"

void UInteractComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UInteractComponent, MontageData);
}

UAnimInstance* UInteractComponent::FindAnimInstance() const
{
    const ACharacter* Character = Cast<ACharacter>(GetOwner());
    const USkeletalMeshComponent* Mesh = Character ? Character->GetMesh()
        : GetOwner()->FindComponentByClass<USkeletalMeshComponent>();
    return IsValid(Mesh) ? Mesh->GetAnimInstance() : nullptr;
}

void UInteractComponent::RequestInteractMontage(UAnimMontage* Montage, FName SectionName, bool bPlayImmediately)
{
    if (!IsValid(Montage) || (!SectionName.IsNone() && Montage->GetSectionIndex(SectionName) == INDEX_NONE))
    {
        return;
    }
    MontageData.Montage = Montage;
    MontageData.SectionName = SectionName;
    MontageData.bPlayImmediately = bPlayImmediately;
    ++MontageData.Revision;
    bRestorePending = bPlayImmediately;
    LastAnimInstance = FindAnimInstance();
    if (bPlayImmediately)
    {
        RestoreInteractMontage();
    }
    if (GetOwner()->HasAuthority())
    {
        GetOwner()->ForceNetUpdate();
    }
}

void UInteractComponent::ClearInteractMontage()
{
    bRestorePending = false;
    LastAnimInstance.Reset();
    if (MontageData.Montage)
    {
        MontageData.Montage = nullptr;
        MontageData.SectionName = NAME_None;
        MontageData.bPlayImmediately = false;
        ++MontageData.Revision;
        if (GetOwner()->HasAuthority() && !bEndingPlay)
        {
            GetOwner()->ForceNetUpdate();
        }
    }
}

void UInteractComponent::StopInteractMontage()
{
    if (UAnimMontage* Montage = MontageData.Montage)
    {
        MulticastStopMontage(Montage);
        ClearInteractMontage();
    }
}

void UInteractComponent::MulticastStopMontage_Implementation(UAnimMontage* Montage)
{
    if (IsValid(Montage))
    {
        if (UAnimInstance* Anim = FindAnimInstance())
        {
            Anim->Montage_Stop(0.15f, Montage);
        }
    }
}

void UInteractComponent::OnRep_MontageData()
{
    // On initial replication BeginPlay restores even a record-only request. For a live
    // pawn, leave the entry animation alone unless the caller requested immediate play.
    UAnimInstance* Anim = FindAnimInstance();
    const bool bPredicted = LocalPlayerController() && Anim && MontageData.Montage
        && Anim->Montage_IsPlaying(MontageData.Montage);
    bRestorePending = MontageData.Montage && (!HasBegunPlay() || (MontageData.bPlayImmediately && !bPredicted));
    LastAnimInstance = Anim;
    if (HasBegunPlay())
    {
        RefreshMontage();
    }
}

void UInteractComponent::RefreshMontage()
{
    if (!MontageData.Montage || GetNetMode() == NM_DedicatedServer)
    {
        return;
    }
    UAnimInstance* Anim = FindAnimInstance();
    if (LastAnimInstance.IsStale() || LastAnimInstance.Get() != Anim)
    {
        LastAnimInstance = Anim;
        bRestorePending = true;
    }
    if (bRestorePending && Anim)
    {
        RestoreInteractMontage();
    }
}

bool UInteractComponent::RestoreInteractMontage()
{
    UAnimInstance* Anim = FindAnimInstance();
    UAnimMontage* Montage = MontageData.Montage;
    if (!Anim || !IsValid(Montage))
    {
        return false;
    }
    LastAnimInstance = Anim;
    bRestorePending = false;
    const FName Section = MontageData.SectionName;
    if (Anim->Montage_Play(Montage, 1.f, EMontagePlayReturnType::MontageLength, 0.f, false) <= 0.f)
    {
        return false;
    }
    if (!Section.IsNone())
    {
        Anim->Montage_JumpToSection(Section, Montage);
    }
    return true;
}
