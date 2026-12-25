#include "Ember/EmberwatchSubsystem.h"
#include "Components/PointLightComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/GameViewportClient.h"
#include "Engine/GameInstance.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Pawn.h"
#include "Subsystems/TimeManager.h"
#include "Subsystems/NarrativeHistorySubsystem.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "Styling/CoreStyle.h"

FString UEmberwatchSubsystem::Clock() const
{
	auto* Time = GetWorld()->GetGameInstance()->GetSubsystem<UTimeManager>();
	const int32 Minutes = Time ? int32(Time->GetCurrentHour() * 60.f) : 0;
	return FString::Printf(TEXT("%02d:%02d"), Minutes / 60, Minutes % 60);
}

void UEmberwatchSubsystem::Report(const FString& Event)
{
	const auto* Time = GetWorld()->GetGameInstance()->GetSubsystem<UTimeManager>();
	const FString Entry = FString::Printf(TEXT("%d日 %s   %s"), Time->GetCurrentDay()+1, *Clock(), *Event);
	if (Chronicle.Num() >= 48) Chronicle.RemoveAt(0);
	Chronicle.Add(Entry);
	LastNews = Elapsed;
	UE_LOG(LogTemp, Log, TEXT("[Village] %s"), *Entry);
	if (auto* History = GetWorld()->GetSubsystem<UNarrativeHistorySubsystem>())
		History->RecordEvent(Entry, FGameplayTagContainer());
}

void UEmberwatchSubsystem::SetUpScene()
{
	UWorld* World = GetWorld();
	auto* Site = World->SpawnActor<AActor>();
	if (Site)
	{
		auto* Base = NewObject<USceneComponent>(Site);
		Site->SetRootComponent(Base);
		Base->RegisterComponent();
		BuildVillage(Site);
		for (const FVector& Center : {Hearth, Depot, Seam})
		{
			auto* Bounds = NewObject<UBoxComponent>(Site);
			Bounds->SetupAttachment(Base);
			Bounds->SetRelativeLocation(Center + FVector(0,0,80));
			Bounds->SetBoxExtent(Center == Depot ? FVector(112,76,80) : FVector(82,82,80));
			Bounds->SetCanEverAffectNavigation(false);
			Bounds->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
			Bounds->SetCollisionResponseToAllChannels(ECR_Ignore);
			Bounds->SetCollisionResponseToChannel(ECC_Camera, ECR_Block);
			// The existing baked navigation mesh has no obstacle here. Keep the reserved approaches open.
			Bounds->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
			Bounds->RegisterComponent();
			if (Center == Depot) continue;
			Village::BuildMarker(Center == Hearth, Center == Seam, [&](const TCHAR* Mesh, FVector Offset, FVector Size, FRotator Rotation)
			{
				const FString Path = FString::Printf(TEXT("/Engine/BasicShapes/%s.%s"), Mesh, Mesh);
				auto* Asset = LoadObject<UStaticMesh>(nullptr, *Path);
				if (!Asset) return;
				auto* Part = NewObject<UStaticMeshComponent>(Site);
				Part->SetStaticMesh(Asset);
				Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				Part->SetCanEverAffectNavigation(false);
				Part->SetupAttachment(Base);
				Part->SetRelativeTransform(FTransform(Rotation, Center + Offset, Size / 100.));
				Part->RegisterComponent();
				const bool Flame = Center == Hearth && FCString::Strcmp(Mesh,TEXT("Cone")) == 0;
				if (Flame) Flames.Add(Part);
				if (auto* Mat = Part->CreateDynamicMaterialInstance(0))
				{
					const FLinearColor Tint = Flame ? FLinearColor(5.f,0.6f,0.02f) :
						Center == Depot ? FLinearColor(0.31f,0.13f,0.04f) : FLinearColor(0.085f,0.12f,0.16f);
					Mat->SetVectorParameterValue(TEXT("Color"), Tint);
				}
			});
		}
		auto* Light = NewObject<UPointLightComponent>(Site);
		Light->SetupAttachment(Base);
		Light->SetRelativeLocation(Hearth + FVector(0,0,240));
		Light->SetLightColor(FLinearColor(1.f,0.33f,0.045f));
		Light->SetCastShadows(false);
		Light->RegisterComponent();
		Fire = Light;
	}

	Viewport = World->GetGameViewport();
	if (!Viewport.IsValid() || !FSlateApplication::IsInitialized()) return;
	auto Line = [this](FText UEmberwatchSubsystem::* Field, int32 Size, FLinearColor Color)
	{
		return SNew(STextBlock)
			.Text_Lambda([Weak = TWeakObjectPtr<UEmberwatchSubsystem>(this),Field] {
				return Weak.IsValid() ? Weak.Get()->*Field : FText::GetEmpty();
			})
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", Size))
			.ColorAndOpacity(Color).WrapTextAt(420.f).LineHeightPercentage(1.2f);
	};
	Panel = SNew(SOverlay).Visibility(EVisibility::HitTestInvisible)
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(30.f)
		[
			SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(FLinearColor(0.016f,0.027f,0.042f,0.82f)).Padding(15.f,10.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Line(&UEmberwatchSubsystem::Heading, 14, FLinearColor(1.f,0.77f,0.41f))]
				+ SVerticalBox::Slot().AutoHeight()[Line(&UEmberwatchSubsystem::News, 12, FLinearColor::White)]
				+ SVerticalBox::Slot().AutoHeight()[Line(&UEmberwatchSubsystem::Nearby, 12, FLinearColor(0.53f,0.9f,0.95f))]
			]
		];
	Viewport->AddViewportWidgetContent(Panel.ToSharedRef(), 6);
}

void UEmberwatchSubsystem::UpdatePanel(APawn* Player, bool Night)
{
	for (const auto& Part : Flames)
		if (Part.IsValid()) Part->SetVisibility(Town.Heat > 0.f);
	if (Fire.IsValid()) Fire->SetIntensity(Town.Heat * (140.f + 12.f * FMath::Sin(Elapsed * 6.f)));
	auto* Time = GetWorld()->GetGameInstance()->GetSubsystem<UTimeManager>();
	Heading = FText::FromString(FString::Printf(TEXT("余烬村     第 %d 天   %s     %s当值"),
		Time->GetCurrentDay()+1, *Clock(), Village::Faction(Town.Leader)));
	FString Bulletin = FString::Printf(TEXT("%s   炉温 %d    存煤 %d    麦粥 %d 份"),
		Night ? TEXT("夜班") : TEXT("白班"), FMath::CeilToInt(Town.Heat), Town.Fuel, Town.Meals);
	bByBoard = Player && FVector::Dist2D(Player->GetActorLocation(),FVector(7870,-960,0)) < 180;
	if (bByBoard) Bulletin += TEXT("\n村口信箱    近期记事");
	if (bByBoard || Elapsed - LastNews < 12.f)
	{
		for (int32 I=FMath::Max(0,Chronicle.Num() - (bByBoard ? 10 : 3)); I<Chronicle.Num(); ++I)
			Bulletin += TEXT("\n") + Chronicle[I];
	}
	News = FText::FromString(Bulletin);
	FString Context;
	if (Player)
	{
		const FVector Position = Player->GetActorLocation();
		if (bByBoard) Context = TEXT("离开信箱即可收起记事。");
		else if (Visitor.Grain) Context = TEXT("带麦子到炉边煮粥，或停步看向信任你的商人、矿工或管事。");
		else if (Visitor.Fuel) Context = TEXT("带煤到炉边添火，或停步看向信任你的守卫或管事。");
		else if (FVector::Dist2D(Position, Depot) < 480)
			Context = FString::Printf(TEXT("蓝棚   %d 筐矿石   %s"), Town.Ore,
				Town.Fuel ? TEXT("靠近停留片刻可背一袋煤。") : TEXT("商人还没炼好煤。"));
		else if (FVector::Dist2D(Position, Hearth) < 450)
			Context = TEXT("炉边   左边蓝棚运煤，右边麦田收粮。");
		else if (FVector::Dist2D(Position, Field) < 480)
			Context = Town.Meals > 9 ? TEXT("粮仓满了，留些麦子明天再割。") : TEXT("麦田   走进金色麦穗，停留片刻收麦。");
		else if (FVector::Dist2D(Position, Seam) < 460) Context = TEXT("矿口   跟着矿工走就能找到蓝棚。");
		else if (Elapsed < 18) Context = TEXT("左边蓝棚取煤，右边麦田收粮。送到火炉旁就能帮忙。");
	}
	if (!bByBoard && !OfferText.IsEmpty()) Context = OfferText;
	else if (!bByBoard && SpeechDelay > 0) Context = LastSpeech + (Context.IsEmpty() ? FString() : TEXT("\n") + Context);
	if (bSaveProblem || bReadOnly) Context = TEXT("存档异常，旧记录已保留。本次进度可能无法保存。");
	Nearby = FText::FromString(Context);
}
