#include "EnginePCH.h"
#include "Game/EscapeHUD.h"
#include "Game/ItemTable.h"
#include "Game/Survivor/SurvivorCharacter.h"
#include "Game/Survivor/SurvivorHealthComponent.h"
#include "Game/Survivor/InventoryComponent.h"
#include "Game/Survivor/WeaponComponent.h"
#include "Game/Survivor/InteractionComponent.h"
#include "GameFramework/PlayerController.h"
#include "UI/TextBlock.h"
#include "UI/UserWidget.h"
#include <cmath>
#include <format>

namespace
{
	const char* StateName(ELifeState State)
	{
		switch (State)
		{
		case ELifeState::Alive:  return "생존";
		case ELifeState::Downed: return "빈사";
		case ELifeState::Dead:   return "사망";
		}
		return "";
	}

	int32 Round(float Value) { return static_cast<int32>(std::lround(Value)); }
}

AEscapeHUD::AEscapeHUD()
{
	PrimaryActorTick.bCanEverTick = true;
	WidgetAssetPath = "UI/DebugHUD.widget";
}

void AEscapeHUD::SetLine(int32 Index, const FString& Text)
{
	UUserWidget* Widget = GetWidget();
	if (!Widget) return;
	if (UTextBlock* Line = Widget->GetWidget<UTextBlock>(std::format("Line{}", Index)))
		Line->SetText(Text);
}

void AEscapeHUD::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	APlayerController* PC = GetOwningPlayerController();
	ASurvivorCharacter* Survivor = PC ? Cast<ASurvivorCharacter>(PC->GetPawn()) : nullptr;
	if (!Survivor)
	{
		for (int32 i = 0; i < LineCount; ++i) SetLine(i, "");
		return;
	}

	// 0: 체력
	if (USurvivorHealthComponent* Health = Survivor->GetHealth())
	{
		if (Health->IsDowned())
			SetLine(0, std::format("[{}] 빈사 체력 {}", StateName(Health->GetState()), Round(Health->GetDownedHealth())));
		else
			SetLine(0, std::format("[{}] 체력 {} + 임시 {}", StateName(Health->GetState()),
				Round(Health->GetHealth()), Round(Health->GetTempHealth())));
	}

	// 1: 들고 있는 것 / 2: 슬롯 목록
	if (UInventoryComponent* Inventory = Survivor->GetInventory())
	{
		const ESlot Current = Inventory->GetCurrentSlot();
		FString Held = "-";
		if (Current != ESlot::None)
		{
			const FInventorySlot& Slot = Inventory->GetSlot(Current);
			const FItemDef& Def = GetItemDef(Slot.Id);
			if (Def.IsGun())
				Held = Def.HasInfiniteReserve()
					? std::format("{}  {} / 무한", Def.Name, Slot.Clip)
					: std::format("{}  {} / {}", Def.Name, Slot.Clip, Slot.Reserve);
			else
				Held = Def.Name;
		}
		if (Inventory->IsSwitching()) Held += "  (교체 중)";
		if (UWeaponComponent* Weapon = Survivor->GetWeapon())
		{
			if (Weapon->IsReloading()) Held += std::format("  재장전 {}%", Round(Weapon->GetReloadProgress() * 100.0f));
			if (Weapon->IsAiming()) Held += "  (조준)";
		}
		SetLine(1, Held);

		FString Slots;
		for (int32 i = 0; i < static_cast<int32>(ESlot::Count); ++i)
		{
			const ESlot SlotIndex = static_cast<ESlot>(i);
			const FInventorySlot& Slot = Inventory->GetSlot(SlotIndex);
			const char* Name = Slot.Id == EItemId::None ? "-" : GetItemDef(Slot.Id).Name;
			Slots += SlotIndex == Current ? std::format("[{}:{}] ", i + 1, Name) : std::format(" {}:{}  ", i + 1, Name);
		}
		SetLine(2, Slots);
	}

	// 3: 상호작용 진행
	UInteractionComponent* Interaction = Survivor->GetInteraction();
	if (Interaction && Interaction->IsBusy())
		SetLine(3, std::format("{} {}%", Interaction->GetText(), Round(Interaction->GetProgress() * 100.0f)));
	else
		SetLine(3, "");

	// 4: 자세
	SetLine(4, Survivor->IsCrouching() ? "앉음" : "");
	// 5: 마지막 명중 (2초간)
	UWeaponComponent* Weapon = Survivor->GetWeapon();
	if (Weapon && Weapon->GetLastHitAge() < 2.0f)
		SetLine(5, std::format("명중: {}", Weapon->GetLastHitText()));
	else
		SetLine(5, "");
}
