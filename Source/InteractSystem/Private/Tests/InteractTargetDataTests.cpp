#if WITH_DEV_AUTOMATION_TESTS
#include "InteractComponent.h"
#include "InteractTargetPacket.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FInteractTargetDataTest, "InteractSystem.TargetData.Transport",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FInteractTargetDataTest::RunTest(const FString&)
{
    const auto* IC = GetDefault<UInteractComponent>();
    FHitResult Hit;
    Hit.Item = 717;
    FGameplayAbilityTargetDataHandle Extra;
    TestTrue(TEXT("default builder is empty"), IC->BuildInteractTargetData(nullptr, Hit, Extra) && Extra.Num() == 0);
    TestTrue(TEXT("legacy validation"), IC->ValidateInteractTargetData(nullptr, Hit, Extra));
    FHitResult Decoded;
    auto Packet = InteractTargetPacket::Pack(Hit, Extra);
    TestTrue(TEXT("legacy packet"), InteractTargetPacket::Unpack(Packet, Decoded, Extra)
        && Decoded.Item == Hit.Item && !Extra.Num());

    const auto Type = FGameplayTag::RequestGameplayTag(TEXT("InteractSystem.Request.Toggle"));
    auto Choice = UInteractComponent::MakeInteractSelection(Type, 0, 19);
    TestFalse(TEXT("deny unsolicited data"), IC->ValidateInteractTargetData(nullptr, Hit, Choice));
    FGameplayTag OutType;
    int32 Index, Revision;
    FGuid Id, Id2;
    TestTrue(TEXT("read fresh choice"), UInteractComponent::ReadInteractSelection(Choice, OutType, Index, Revision, Id)
        && Id.IsValid() && Index == 0 && Revision == 19 && Type == OutType);
    Packet = InteractTargetPacket::Pack(Hit, Choice);
    TestTrue(TEXT("decode augmented packet"), InteractTargetPacket::Unpack(Packet, Decoded, Extra));
    Packet.Clear();
    Choice.Clear();
    TestTrue(TEXT("survives consuming ASC cache"), UInteractComponent::ReadInteractSelection(Extra, OutType, Index, Revision, Id2)
        && Id2 == Id && Index == 0 && Revision == 19 && OutType == Type && Decoded.Item == Hit.Item);
    Packet = InteractTargetPacket::Pack(Hit, Extra);
    Packet.Append(Extra);
    TestFalse(TEXT("reject unexpected third item"), InteractTargetPacket::Unpack(Packet, Decoded, Extra));
    const auto WrongFirst = UInteractComponent::MakeInteractSelection(Type, 1, 3);
    TestFalse(TEXT("mandatory hit"), InteractTargetPacket::Unpack(WrongFirst, Decoded, Extra));
    auto* Invalid = new FInteractSelectionTargetData();
    FGameplayAbilityTargetDataHandle MissingId(Invalid);
    TestFalse(TEXT("missing ID"), InteractTargetPacket::IsValidExtra(MissingId));
    TestFalse(TEXT("reject missing ID on BP read"), UInteractComponent::ReadInteractSelection(MissingId, OutType, Index, Revision, Id2));
    TestTrue(TEXT("failure clears all outputs"), !OutType.IsValid() && Index == INDEX_NONE && !Revision && !Id2.IsValid());
    return true;
}
#endif
