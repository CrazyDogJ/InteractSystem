#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "CQTest.h"
#include "Components/PIENetworkComponent.h"
#include "AbilitySystemComponent.h"
#include "Engine/GameInstance.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "InteractComponent.h"
#include "GA_Interact.h"
#include "InteractTargetPacket.h"

// Use the real owning connection: dynamic gameplay tags require the connection's token store.
NETWORK_TEST_CLASS(FInteractTargetNetwork, "InteractSystem.TargetData")
{
    struct FState : FBasePIENetworkComponentState
    {
        UAbilitySystemComponent* ASC = nullptr;
        bool bReceived = false;
    };

    FPIENetworkComponent<FState> Network{TestRunner, TestCommandBuilder, bInitializing};
    FGameplayAbilitySpecHandle Spec;
    FGuid SentId;

    BEFORE_EACH()
    {
        Spec = FGameplayAbilitySpec(UGA_Interact::StaticClass()).Handle;
        FNetworkComponentBuilder<FState>().WithClients(1).AsDedicatedServer()
            .WithGameInstanceClass(FSoftClassPath(UGameInstance::StaticClass()))
            .WithGameMode(AGameModeBase::StaticClass()).Build(Network);
    }

    TEST_METHOD(SelectionRoundTrip)
    {
        Network.ThenServer([this](FState& State)
        {
            auto* Player = State.World->GetFirstPlayerController();
            ASSERT_THAT(IsTrue(Player != nullptr));
            auto* ASC = NewObject<UAbilitySystemComponent>(Player);
            ASC->SetIsReplicated(true);
            ASC->RegisterComponent();
            State.ASC = ASC;
            ASC->AbilityTargetDataSetDelegate(Spec, FPredictionKey()).AddLambda(
                [this, &State](const FGameplayAbilityTargetDataHandle& Data, FGameplayTag Tag)
                {
                    FHitResult Hit;
                    FGameplayAbilityTargetDataHandle Extra;
                    State.bReceived = true;
                    ASSERT_THAT(IsTrue(InteractTargetPacket::Unpack(Data, Hit, Extra)));
                    State.ASC->ConsumeClientReplicatedTargetData(Spec, FPredictionKey());
                    FGameplayTag Type;
                    FGuid Id;
                    int32 Index, Revision;
                    ASSERT_THAT(IsTrue(UInteractComponent::ReadInteractSelection(Extra, Type, Index, Revision, Id)));
                    ASSERT_THAT(IsTrue(Id == SentId && Type == Tag && Tag == FGameplayTag::RequestGameplayTag(TEXT("InteractSystem.Request.Toggle"))));
                    ASSERT_THAT(IsTrue(Index == 2 && Revision == 123 && Hit.Item == 47));
                });
        })
        .UntilClients(TEXT("Owner receives test ASC"), [](FState& State)
        {
            auto* Player = State.World->GetFirstPlayerController();
            State.ASC = Player ? Player->FindComponentByClass<UAbilitySystemComponent>() : nullptr;
            return State.ASC != nullptr;
        })
        .ThenClients([this](FState& State)
        {
            FHitResult Hit;
            Hit.Item = 47;
            FGameplayTag Type = FGameplayTag::RequestGameplayTag(TEXT("InteractSystem.Request.Toggle"));
            const auto Extra = UInteractComponent::MakeInteractSelection(Type, 2, 123);
            int32 Index, Revision;
            ASSERT_THAT(IsTrue(UInteractComponent::ReadInteractSelection(Extra, Type, Index, Revision, SentId)));
            State.ASC->CallServerSetReplicatedTargetData(Spec, FPredictionKey(),
                InteractTargetPacket::Pack(Hit, Extra), Type, FPredictionKey());
        })
        .UntilServer(TEXT("GAS delivers hit and selection to server"), [](FState& State) { return State.bReceived; });
    }
};
#endif
