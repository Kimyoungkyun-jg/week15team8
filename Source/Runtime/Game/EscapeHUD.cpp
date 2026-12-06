#include "EnginePCH.h"
#include "Game/EscapeHUD.h"
#include "Components/ScriptComponent.h"
#include "Game/Survivor/SurvivorPlayerController.h"
#include "Game/Lobby/CoopGameInstance.h"
#include "Engine/GameplayStatics.h"

#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "Game/ItemTable.h"
#include "Game/Lobby/CoopGameInstance.h"
#include "Core/CoreGlobals.h"
#include "Engine/GameplayStatics.h"

#include "Game/Survivor/InteractionComponent.h"
#include "Game/Survivor/InventoryComponent.h"
#include "Game/Survivor/SurvivorCharacter.h"
#include "Game/Survivor/SurvivorHealthComponent.h"
#include "Game/Survivor/WeaponComponent.h"
#include "Game/Survivor/WeaponFeelComponent.h"
#include "Game/World/PickupActor.h"
#include "Game/World/SaferoomVolume.h"
#include "Game/World/HeliFinaleRadio.h"
#include "GameFramework/Actor/ZombieActor.h"
#include "GameFramework/PlayerController.h"
#include "Math/MathUtility.h"
#include "Network/LanProtocol.h"
#include "Render/Texture2D.h"
#include "UI/Button.h"
#include "UI/Image.h"
#include "UI/TextBlock.h"
#include "UI/UserWidget.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>

namespace
{
	constexpr int32 TeamCardCount = 3;
	constexpr int32 SlotCount = static_cast<int32>(ESlot::Count);
	constexpr float DesignHalfHeight = 540.0f;
	constexpr float CrosshairMinGap = 6.0f;
	constexpr float CrosshairBarLength = 14.0f;
	constexpr float HitMarkerTime = 0.15f;
	constexpr float LowHealthVignetteIntensity = 0.5f;
	constexpr float RespawnVignetteIntensity = 0.65f;
	constexpr float DeathLetterboxHeight = 0.125f;
	constexpr float AimVignetteIntensity = 1.2f;   // 정조준: 스코프처럼 가장자리를 강하게 어둡게 한다
	constexpr float AmmoPickupHoldTime = 0.12f;
	constexpr float AmmoPickupFlightTime = 0.46f;
	constexpr float AmmoPickupDuration = AmmoPickupHoldTime + AmmoPickupFlightTime;

	using EAction = ELanSurvivorAction;
	struct FDeveloperChoice
	{
		const char* Label;
		EAction Action;
	};
	constexpr FDeveloperChoice ZombieChoices[] = {
		{ "일반 좀비", EAction::SpawnZombie }, { "스모커", EAction::SpawnSmoker },
		{ "헌터", EAction::SpawnHunter }, { "스피터", EAction::SpawnSpitter },
		{ "차저", EAction::SpawnCharger }, { "탱크", EAction::SpawnTank },
		{ "자키", EAction::SpawnJockey },
	};
	constexpr FDeveloperChoice CharacterChoices[] = {
		{ "닉", EAction::SelectNick }, { "코치", EAction::SelectCoach },
		{ "로셸", EAction::SelectRochelle }, { "엘리스", EAction::SelectEllis },
	};

	constexpr auto HealthFill = "Content/UI/HUD/Gauges/Fill_Green.png";
	constexpr auto DangerFill = "Content/UI/HUD/Gauges/Fill_Red.png";

	template <typename T>
	T* FindChild(const UPanelWidget& Panel, const FString& Name)
	{
		return Cast<T>(Panel.FindWidget(Name));
	}

	void SetShown(UWidget& Widget, bool bShown)
	{
		Widget.Visibility = static_cast<int32>(bShown ? EUIVisibility::HitTestInvisible : EUIVisibility::Collapsed);
	}

	void SetDeathLetterboxBar(UPanelWidget& Root, const char* Name, float Top, float Bottom, bool bShown)
	{
		UImage* Bar = FindChild<UImage>(Root, Name);
		if (!Bar && bShown)
		{
			Bar = NewObject<UImage>(nullptr);
			Bar->WidgetName = Name;
			Bar->Anchors = FVector4(0.0f, Top, 1.0f, Bottom);
			Bar->Offsets = FVector4(0.0f, 0.0f, 0.0f, 0.0f);
			Bar->ColorAndOpacity = FLinearColor(0.0f, 0.0f, 0.0f, 1.0f);
			Root.AddChild(Bar);
		}
		if (Bar) SetShown(*Bar, bShown);
	}

	void SetText(const UPanelWidget& Panel, const FString& Name, const FString& Text)
	{
		if (UTextBlock* Label = FindChild<UTextBlock>(Panel, Name))
			Label->SetText(Text);
	}

	int32 Round(float Value)
	{
		return static_cast<int32>(std::lround(Value));
	}

	std::string_view GetItemIcon(EItemId Id)
	{
		switch (Id)
		{
		case EItemId::Pistol:       return "Content/UI/HUD/Icons/P220.png";
		case EItemId::SMG:          return "Content/UI/HUD/Icons/Uzi.png";
		case EItemId::AssaultRifle: return "Content/UI/HUD/Icons/M16.png";
		case EItemId::Shotgun:      return "Content/UI/HUD/Icons/SPAS.png";
		case EItemId::Sniper:       return "Content/UI/HUD/Icons/MilitarySniper.png";
		case EItemId::Axe:          return "Content/UI/HUD/Icons/FireAxe.png";
		case EItemId::Katana:       return "Content/UI/HUD/Icons/Katana.png";
		case EItemId::Machete:      return "Content/UI/HUD/Icons/Machete.png";
		case EItemId::Medkit:       return "Content/UI/HUD/Icons/FirstAidKit.png";
		case EItemId::Pills:        return "Content/UI/HUD/Icons/PainPills.png";
		case EItemId::Adrenaline:   return "Content/UI/HUD/Icons/Adrenaline.png";
		default:                   return {};
		}
	}

	void UpdateItemIcon(const UPanelWidget& Panel, const FString& Name, EItemId Id)
	{
		if (UImage* Icon = FindChild<UImage>(Panel, Name))
		{
			const std::string_view Path = GetItemIcon(Id);
			SetShown(*Icon, !Path.empty());
			if (!Path.empty()) Icon->SetTexturePath(Path);
		}
	}

	void UpdateHealth(UPanelWidget& Card, const ASurvivorCharacter* Survivor)
	{
		const USurvivorHealthComponent* Health = Survivor ? Survivor->GetHealth() : nullptr;
		SetShown(Card, Health != nullptr);
		if (!Health) return;

		float Permanent = 0.0f;
		float Total = 0.0f;
		bool bDanger = false;
		FString Value;

		if (Health->IsDead())
		{
			Value = "사망";
		}
		else if (Health->IsDowned())
		{
			const float Maximum = GameTuning::DownedMaxHealth;
			Permanent = Maximum > 0.0f ? Health->GetDownedHealth() / Maximum : 0.0f;
			Total = Permanent;
			bDanger = true;
			Value = std::format("빈사 {}", Round(Health->GetDownedHealth()));
		}
		else
		{
			const float Maximum = Health->GetMaxHealth();
			const float TotalHealth = Health->GetTotalHealth();
			Permanent = Maximum > 0.0f ? Health->GetHealth() / Maximum : 0.0f;
			Total = Maximum > 0.0f ? TotalHealth / Maximum : 0.0f;
			bDanger = Survivor->IsLowHealth();
			Value = std::format("{}", Round(TotalHealth));
		}

		SetText(Card, "HealthValue", Value);
		if (UImage* Fill = FindChild<UImage>(Card, "HealthFill"))
		{
			Fill->SetTexturePath(bDanger ? DangerFill : HealthFill);
			Fill->SetHorizontalFill(0.0f, Permanent);
		}

		// 임시 체력은 실제 체력 끝에서 이어서 표시한다.
		if (UImage* Fill = FindChild<UImage>(Card, "TemporaryFill"))
		{
			Fill->SetHorizontalFill(Permanent, Total);
			SetShown(*Fill, Total > Permanent);
		}
	}

	void UpdateTeam(const UPanelWidget& Root, const ASurvivorCharacter& Local, bool bShowItems)
	{
		std::array<const ASurvivorCharacter*, TeamCardCount> Teammates{};
		int32 Count = 0;
		if (const UWorld* World = Local.GetWorld())
		{
			for (const ULevel* Level : World->GetLevels())
			{
				for (AActor* Actor : Level->GetActors())
				{
					const auto* Teammate = Cast<ASurvivorCharacter>(Actor);
					if (!Teammate || Teammate == &Local || World->IsPendingDestroy(Teammate)) continue;

					const bool bPlayer = World->IsNetClient()
						? Teammate->IsReplicatedClientActor() && Teammate->GetNetOwnerPlayerId() != LanInvalidPlayerId
						: Teammate->GetController() != nullptr;
					if (!bPlayer) continue;

					Teammates[Count++] = Teammate;
					if (Count == TeamCardCount) break;
				}
				if (Count == TeamCardCount) break;
			}
		}
		std::sort(Teammates.begin(), Teammates.begin() + Count,
			[](const ASurvivorCharacter* A, const ASurvivorCharacter* B)
			{
				return A->GetNetOwnerPlayerId() < B->GetNetOwnerPlayerId();
			});

		for (int32 Index = 0; Index < TeamCardCount; ++Index)
		{
			UPanelWidget* Card = FindChild<UPanelWidget>(Root, std::format("Teammate{}", Index + 1));
			if (!Card) continue;

			const ASurvivorCharacter* Teammate = Teammates[Index];
			UpdateHealth(*Card, Teammate);
			if (Teammate)
				SetText(*Card, "HealthLabel", Teammate->GetPlayerName().empty()
					? std::format("팀원 {}", Index + 1) : Teammate->GetPlayerName());

			if (UImage* Background = FindChild<UImage>(*Card, "Background"))
			{
				const bool bDowned = Teammate && Teammate->GetLifeState() == ELifeState::Downed;
				Background->ColorAndOpacity = bDowned
					? FLinearColor(1.0f, 0.70f, 0.70f, 1.0f)
					: FLinearColor(1.0f, 1.0f, 1.0f, 1.0f);
			}

			if (!Teammate) continue;

			const UInventoryComponent* Inventory = bShowItems ? Teammate->GetInventory() : nullptr;
			for (int32 Slot = 0; Slot < SlotCount; ++Slot)
			{
				const EItemId Id = Inventory ? Inventory->GetSlot(static_cast<ESlot>(Slot)).Id : EItemId::None;
				UpdateItemIcon(*Card, std::format("Item{}", Slot + 1), Id);
			}
		}
	}

	void UpdateInventory(const UPanelWidget& Root, const ASurvivorCharacter& Survivor)
	{
		const UInventoryComponent* Inventory = Survivor.GetInventory();
		const UWeaponComponent* Weapon = Survivor.GetWeapon();
		const FInventorySlot* DownedPistol = Weapon ? Weapon->GetDownedPistol() : nullptr;
		ESlot Current = Inventory ? Inventory->GetCurrentSlot() : ESlot::None;
		if (DownedPistol) Current = ESlot::Secondary;

		if (const auto* Quickbar = FindChild<UPanelWidget>(Root, "Quickbar"))
		{
			for (int32 Index = 0; Index < SlotCount; ++Index)
			{
				const auto* Cell = FindChild<UPanelWidget>(*Quickbar, std::format("Slot{}", Index + 1));
				if (!Cell) continue;

				const ESlot Slot = static_cast<ESlot>(Index);
				const FInventorySlot* Item = Inventory ? &Inventory->GetSlot(Slot) : nullptr;
				if (DownedPistol && Current == Slot) Item = DownedPistol;
				UpdateItemIcon(*Cell, "ItemIcon", Item ? Item->Id : EItemId::None);

				if (UImage* Normal = FindChild<UImage>(*Cell, "Normal"))
					SetShown(*Normal, Slot != Current);
				if (UImage* Selected = FindChild<UImage>(*Cell, "Selected"))
					SetShown(*Selected, Slot == Current);
			}
		}

		auto* Ammo = FindChild<UPanelWidget>(Root, "Ammo");
		if (!Ammo) return;

		const FInventorySlot* Held = DownedPistol;
		if (!Held && Inventory && Current != ESlot::None) Held = &Inventory->GetSlot(Current);
		SetShown(*Ammo, Held && !Held->IsEmpty());
		if (!Ammo->IsVisible()) return;

		const FItemDef& Def = GetItemDef(Held->Id);
		UpdateItemIcon(*Ammo, "HeldIcon", Held->Id);
		SetText(*Ammo, "HeldItem", Def.Name);

		const bool bGun = Def.IsGun();
		SetText(*Ammo, "Clip", bGun ? std::format("{}", Held->Clip) : "");
		SetText(*Ammo, "Reserve", bGun ? (Def.HasInfiniteReserve() ? "무한" : std::format("{}", Held->Reserve)) : "");
		if (UImage* Divider = FindChild<UImage>(*Ammo, "AmmoDivider"))
			SetShown(*Divider, bGun);

		FString Status;
		if (Weapon && Weapon->IsReloading())
			Status = "재장전 중";
		else if (Weapon && Weapon->IsAiming())
			Status = "조준 중";
		SetText(*Ammo, "WeaponStatus", Status);
	}

	// 나를 일으키거나 치료하고 있는 동료. 상호작용 대상은 복제되지 않으므로
	// 진행 문구(ActionText)로 상호작용 중인 가장 가까운 생존자를 찾는다
	const ASurvivorCharacter* FindHelper(const UWorld& World, const ASurvivorCharacter& Self, const char* ActionText)
	{
		constexpr float MaxHelpDistanceSq = 3.0f * 3.0f;
		const ASurvivorCharacter* Best = nullptr;
		float BestDistSq = MaxHelpDistanceSq;
		if (ULevel* Level = World.GetPersistentLevel())
			for (AActor* Actor : Level->GetActors())
			{
				const auto* Other = Cast<ASurvivorCharacter>(Actor);
				if (!Other || Other == &Self) continue;
				const UInteractionComponent* Interaction = Other->GetInteraction();
				if (!Interaction || !Interaction->IsBusy() || Interaction->GetText() != ActionText) continue;
				const float DistSq = (Other->GetActorLocation() - Self.GetActorLocation()).SizeSquared();
				if (DistSq < BestDistSq) { BestDistSq = DistSq; Best = Other; }
			}
		return Best;
	}

	void UpdateInteraction(const UPanelWidget& Root, const UInteractionComponent* Interaction, const FString& LabelOverride = {})
	{
		auto* Panel = FindChild<UPanelWidget>(Root, "Interaction");
		if (!Panel) return;

		const bool bInProgress = Interaction && Interaction->IsBusy();
		SetShown(*Panel, bInProgress);
		if (!bInProgress) return;

		if (UImage* Icon = FindChild<UImage>(*Panel, "ActionIcon"))
			Icon->SetTexturePath(Interaction->GetIcon() == EInteractionIcon::Medical
				? "Content/UI/HUD/Icons/MedicalCross.png"
				: "Content/UI/HUD/Icons/Interact_Focus.png");
		const float Progress = Interaction->GetProgress();
		SetText(*Panel, "InteractionLabel", LabelOverride.empty() ? Interaction->GetText() : LabelOverride);
		SetText(*Panel, "InteractionPercent", std::format("{}%", Round(Progress * 100.0f)));
		if (UImage* Fill = FindChild<UImage>(*Panel, "InteractionFill"))
			Fill->SetHorizontalFill(0.0f, Progress);
	}

	void UpdateRespawnCountdown(const UPanelWidget& Root, float TimeLeft)
	{
		auto* Panel = FindChild<UPanelWidget>(Root, "Respawn");
		if (!Panel) return;

		SetShown(*Panel, TimeLeft > 0.0f);
		if (!Panel->IsVisible()) return;

		const int32 Seconds = static_cast<int32>(std::ceil(TimeLeft));
		const FString Text = std::format("{}초 뒤에 부활", Seconds);
		SetText(*Panel, "RespawnShadow", Text);
		SetText(*Panel, "RespawnCountdown", Text);
	}

	// 총의 탄퍼짐 반각을 세로 FOV 기준 화면 거리로 바꾼다.
	void UpdateCrosshair(const UPanelWidget& Root, const ASurvivorCharacter& Survivor, bool bDead)
	{
		UWeaponComponent* Weapon = Survivor.GetWeapon();
		const float Spread = Weapon ? Weapon->GetCurrentSpreadDeg() : -1.0f;
		const bool bGun = !bDead && Spread >= 0.0f;   // 정조준 중에도 보인다 (간격은 줌된 FOV 기준)

		float Gap = CrosshairMinGap;
		if (bGun)
		{
			const UCameraComponent* Camera = Survivor.GetCamera();
			const float Fov = Camera ? Camera->GetFieldOfView() : 60.0f;
			const float HalfFovTan = std::tan(FMath::DegreesToRadians(Fov) * 0.5f);
			if (HalfFovTan > 0.0f)
				Gap = std::max(Gap, std::tan(FMath::DegreesToRadians(Spread)) / HalfFovTan * DesignHalfHeight);
		}
		const float Offset = Gap + CrosshairBarLength * 0.5f;
		const float Positions[4][2] = { { 0.0f, -Offset }, { 0.0f, Offset }, { -Offset, 0.0f }, { Offset, 0.0f } };
		const char* BarNames[] = { "CrossT", "CrossB", "CrossL", "CrossR" };

		const bool bHit = Weapon && Weapon->GetLastHitAge() < HitMarkerTime;
		const FLinearColor Color = bHit ? FLinearColor(1.0f, 0.2f, 0.2f, 1.0f) : FLinearColor(1.0f, 1.0f, 1.0f, 0.9f);

		for (int32 Index = 0; Index < 4; ++Index)
		{
			if (UImage* Bar = FindChild<UImage>(Root, BarNames[Index]))
			{
				SetShown(*Bar, bGun);
				Bar->Offsets.X = Positions[Index][0];
				Bar->Offsets.Y = Positions[Index][1];
				Bar->ColorAndOpacity = Color;
			}
		}
		if (UImage* Dot = FindChild<UImage>(Root, "CrossDot"))
		{
			SetShown(*Dot, !bDead);
			Dot->ColorAndOpacity = Color;
		}
	}

	void UpdateAimInfo(const UPanelWidget& Root, const ASurvivorCharacter& Survivor, bool bDead, const APickupActor* Pickup)
	{
		auto* Panel = FindChild<UPanelWidget>(Root, "AimInfo");
		if (!Panel) return;
		if (bDead)
		{
			SetShown(*Panel, false);
			return;
		}
		if (Survivor.GetLifeState() == ELifeState::Downed)
		{
			const bool bCanSelfRevive = Survivor.CanSelfRevive();
			SetText(*Panel, "PickupLabel", bCanSelfRevive ? "[E] 자가 소생" : "");
			SetShown(*Panel, bCanSelfRevive);
			return;
		}

		FString Text;
		if (Pickup)
		{
			switch (Pickup->Type)
			{
			case EPickupType::Item:
			{
				const FItemDef& Def = GetItemDef(Pickup->Item.Id);
				Text = Def.Name;
				if (Def.IsGun())
				{
					Text += Def.HasInfiniteReserve() ? std::format("  {} / 무한", Pickup->Item.Clip)
						: std::format("  {} / {}", Pickup->Item.Clip, Pickup->Item.Reserve);
				}
				if (Pickup->bInfinite) Text += "  (무한)";
				break;
			}
			case EPickupType::Ammo:
				Text = "탄약 더미";
				break;
			case EPickupType::Augment:
				Text = "[E] 증강 선택";
				break;
			}
		}
		SetText(*Panel, "PickupLabel", Text);
		SetShown(*Panel, !Text.empty());
	}

	// ---------------- 세이프룸 도착 통계 ----------------
	constexpr int32 StatsRowCount = 4;
	constexpr const char* SurvivorNames[] = { "Nick", "Coach", "Rochelle", "Ellis" };

	struct FStatsPage
	{
		const char* Title;
		const char* Subtitle;
		int32 (ASurvivorCharacter::*Getter)() const;
	};

	// L4D 지역 종료 화면 순서: 특수 감염자 → 근접 무기 → 최고의 방어자
	const FStatsPage StatsPages[EscapeRoundEnd::PageCount] = {
		{ "특수 감염자 사냥꾼", "특수 감염자를 가장 많이 처치한 플레이어", &ASurvivorCharacter::GetSpecialKills },
		{ "근접 무기의 달인", "근접 무기로 가장 많은 좀비를 처치한 플레이어", &ASurvivorCharacter::GetMeleeKills },
		{ "최고의 방어자", "가장 많은 좀비를 죽인 플레이어", &ASurvivorCharacter::GetCommonKills },
	};

	ASaferoomVolume* FindEndedSaferoom(const UWorld& World)
	{
		if (ULevel* Level = World.GetPersistentLevel())
			for (AActor* Actor : Level->GetActors())
				if (auto* Room = Cast<ASaferoomVolume>(Actor))
					if (Room->IsRoundEnded()) return Room;
		return nullptr;
	}

	void UpdateStatsScreen(const UPanelWidget& Root, const UWorld& World, const ASaferoomVolume* Room, float Elapsed)
	{
		auto* Panel = FindChild<UPanelWidget>(Root, "StatsPanel");
		if (!Panel) return;
		SetShown(*Panel, Room != nullptr);
		if (!Room) return;

		const int32 Page = std::clamp(static_cast<int32>(Elapsed / EscapeRoundEnd::PageDuration), 0, EscapeRoundEnd::PageCount - 1);
		const FStatsPage& Info = StatsPages[Page];
		SetText(*Panel, "StatsTitle", Info.Title);
		SetText(*Panel, "StatsSubtitle", Info.Subtitle);

		// 접속한 생존자를 이 페이지 값으로 줄 세운다
		TArray<const ASurvivorCharacter*> Survivors;
		if (ULevel* Level = World.GetPersistentLevel())
			for (AActor* Actor : Level->GetActors())
				if (const auto* Survivor = Cast<ASurvivorCharacter>(Actor)) Survivors.Add(Survivor);
		std::stable_sort(Survivors.begin(), Survivors.end(), [&Info](const ASurvivorCharacter* A, const ASurvivorCharacter* B)
		{
			return (A->*Info.Getter)() > (B->*Info.Getter)();
		});

		const int32 Best = Survivors.IsEmpty() ? 0 : (Survivors[0]->*Info.Getter)();
		for (int32 Row = 0; Row < StatsRowCount; ++Row)
		{
			const bool bUsed = Row < Survivors.Num();
			FString Name, Value;
			if (bUsed)
			{
				const ASurvivorCharacter* Survivor = Survivors[Row];
				const int32 Index = std::clamp(Survivor->GetSurvivorCharacterIndex(), 0, 3);
				const int32 Count = (Survivor->*Info.Getter)();
				// "유저(캐릭터)" — 로비를 거치지 않아 유저 이름이 없으면 캐릭터 이름만
				const FString& User = Survivor->GetPlayerName();
				Name = User.empty() ? std::format("{}.  {}", Row + 1, SurvivorNames[Index])
					: std::format("{}.  {}({})", Row + 1, User, SurvivorNames[Index]);
				Value = std::format("{}", Count);
				// 1등(동점 포함)은 금색으로
				const FLinearColor Color = (Count > 0 && Count == Best)
					? FLinearColor(1.0f, 0.82f, 0.35f, 1.0f) : FLinearColor(0.92f, 0.92f, 0.88f, 1.0f);
				if (auto* Label = FindChild<UTextBlock>(*Panel, std::format("StatsName{}", Row))) Label->ColorAndOpacity = Color;
				if (auto* Label = FindChild<UTextBlock>(*Panel, std::format("StatsValue{}", Row))) Label->ColorAndOpacity = Color;
			}
			SetText(*Panel, std::format("StatsName{}", Row), Name);
			SetText(*Panel, std::format("StatsValue{}", Row), Value);
		}

		const int32 Remaining = std::max(0, static_cast<int32>(std::ceil(EscapeRoundEnd::TravelDelay - Elapsed)));
		SetText(*Panel, "StatsFooter", Room->bCampaignFinale
			? std::format("캠페인 완료!  {}초 뒤 로비로 돌아갑니다", Remaining)
			: std::format("다음 지역으로 이동합니다  {}", Remaining));
	}

	void UpdateHUDState(const UPanelWidget& Root, const ASurvivorCharacter& Survivor)
	{
		FString State = Survivor.IsCrouching() ? "앉음" : "";
		if (AZombieActor::bDebugFreezeAI) State += State.empty() ? "[F6] 좀비 AI 비활성화" : "   [F6] 좀비 AI 비활성화";
		SetText(Root, "HUDState", State);
	}
}

void UAmmoPickupFlight::StartFlight()
{
	if (GetTexture()) FlightAges.Add(0.0f);
}

void UAmmoPickupFlight::Tick(float DeltaTime)
{
	for (int32 Index = FlightAges.Num() - 1; Index >= 0; --Index)
	{
		FlightAges[Index] += DeltaTime;
		if (FlightAges[Index] >= AmmoPickupDuration) FlightAges.RemoveAt(Index);
	}
}

void UAmmoPickupFlight::Paint(FUIDrawList& DrawList, float ParentOpacity) const
{
	UTexture2D* Icon = GetTexture();
	const UPanelWidget* Root = GetParent();
	if (!IsVisible() || !Root || !Icon || FlightAges.IsEmpty()) return;
	const UPanelWidget* Ammo = FindChild<UPanelWidget>(*Root, "Ammo");
	const UWidget* Target = Ammo && Ammo->IsVisible() ? Ammo->FindWidget("Reserve") : nullptr;
	if (!Target)
		if (const auto* Quickbar = FindChild<UPanelWidget>(*Root, "Quickbar")) Target = Quickbar->FindWidget("Slot1");
	if (!Target) return;

	// 레이아웃 계산이 끝난 픽셀 좌표로 중앙과 탄약 숫자의 위치를 읽는다.
	const FUIRect& TargetRect = Target->GetCachedRect();
	const FVector2 Start(CachedRect.X + CachedRect.W * 0.5f, CachedRect.Y + CachedRect.H * 0.5f);
	const FVector2 End(TargetRect.X + TargetRect.W * 0.5f, TargetRect.Y + TargetRect.H * 0.5f);
	const FVector2 Delta = End - Start;
	const FVector2 Lift = Start + FVector2(Delta.X * 0.28f, -46.0f * CachedScale);
	const FVector2 Approach = End - FVector2(Delta.X * 0.18f, Delta.Y * 0.28f);
	const float IconAspect = static_cast<float>(Icon->GetWidth()) / static_cast<float>(Icon->GetHeight());
	for (const float Age : FlightAges)
	{
		const float Progress = FMath::Clamp((Age - AmmoPickupHoldTime) / AmmoPickupFlightTime, 0.0f, 1.0f);
		const float Ease = FMath::CubicInterp(0.0f, 0.0f, 1.0f, 0.0f, Progress);
		const FVector2 Center = FMath::BezierInterp(Start, Lift, Approach, End, Ease);
		const float Height = FMath::Lerp(220.0f, 22.0f, Ease) * CachedScale;
		const float Width = Height * IconAspect;
		const float Fade = FMath::Clamp((Progress - 0.84f) / 0.16f, 0.0f, 1.0f);
		const float Opacity = (1.0f - Fade) * ParentOpacity * RenderOpacity;
		// 원본 PNG의 투명 여백까지 포함한 텍스처에서 아이콘 자체의 중심을 맞춘다.
		const FUIRect ImageRect{Center.X - Width * 0.497f, Center.Y - Height * 0.498f, Width, Height};
		const float ShadowWidth = Width * 1.055f;
		const float ShadowHeight = Height * 1.055f;
		const FUIRect ShadowRect{Center.X - ShadowWidth * 0.497f,
			Center.Y - ShadowHeight * 0.498f + Height * 0.02f, ShadowWidth, ShadowHeight};
		DrawList.AddImage(ShadowRect, Icon, FLinearColor(0.025f, 0.035f, 0.045f, Opacity * 0.65f));
		DrawList.AddImage(ImageRect, Icon, FLinearColor(1.0f, 1.0f, 1.0f, Opacity));
	}
}

AEscapeHUD::AEscapeHUD()
{
	PrimaryActorTick.bCanEverTick = true;
	WidgetAssetPath = "UI/EscapeHUD.widget";
	AugmentUI = CreateDefaultSubobject<UScriptComponent>("AugmentUI");
	AugmentUI->SetScriptPath("Content/PowerUpSystem/PowerUpSystem.lua");
}

void AEscapeHUD::PlayAmmoPickup()
{
	if (UUserWidget* Widget = GetWidget())
		if (auto* Flight = Widget->GetWidget<UAmmoPickupFlight>("AmmoPickupFlight")) Flight->StartFlight();
}

bool AEscapeHUD::ToggleControlsGuide()
{
	UUserWidget* Widget = GetWidget();
	UWidget* Guide = Widget ? Widget->FindWidget("ControlsGuide") : nullptr;
	if (!Guide) return false;

	const bool bShowGuide = !Guide->IsVisible();
	SetShown(*Guide, bShowGuide);
	return bShowGuide;
}

void AEscapeHUD::BuildDeveloperOverlay(UPanelWidget& Root, ASurvivorPlayerController& Controller)
{
	const auto AddPanel = [&Root](float Width, float Height)
	{
		auto* Panel = NewObject<UPanelWidget>(nullptr);
		Panel->Anchors = FVector4(0.0f, 0.5f, 0.0f, 0.5f);
		Panel->AlignmentY = 0.5f;
		Panel->Offsets = FVector4(32.0f, 0.0f, Width, Height);

		auto* Background = NewObject<UImage>(nullptr);
		Background->Anchors = FVector4(0.0f, 0.0f, 1.0f, 1.0f);
		Background->Offsets = FVector4(0.0f, 0.0f, 0.0f, 0.0f);
		Background->ColorAndOpacity = FLinearColor(0.045f, 0.055f, 0.075f, 0.97f);
		Background->Visibility = static_cast<int32>(EUIVisibility::HitTestInvisible);
		Panel->AddChild(Background);
		Root.AddChild(Panel);
		return Panel;
	};

	const auto AddText = [](UPanelWidget& Parent, const char* Text, float Size, const FVector4& Offsets)
	{
		auto* Label = NewObject<UTextBlock>(nullptr);
		Label->SetText(Text);
		Label->FontSize = Size;
		Label->bAutoSize = false;
		Label->Offsets = Offsets;
		Label->Visibility = static_cast<int32>(EUIVisibility::HitTestInvisible);
		Parent.AddChild(Label);
		return Label;
	};
	const auto AddButton = [&](UPanelWidget& Parent, const char* Text, const FVector4& Rect, std::function<void()> OnClicked)
	{
		auto* Button = NewObject<UButton>(nullptr);
		Button->Offsets = Rect;
		Button->OnClicked = std::move(OnClicked);
		Parent.AddChild(Button);

		auto* Label = AddText(*Button, Text, 19.0f, FVector4(0.0f, 4.0f, Rect.Z, 30.0f));
		Label->Justification = 1;
		return Label;
	};
	// 메인 패널은 기능별 하위 패널을 여는 버튼만 둔다. 하위 패널의 뒤로 버튼은 메인 패널로 돌아간다
	constexpr float MenuButtonStep = 44.0f;
	constexpr int32 MenuButtonCount = 7;
	auto* Panel = AddPanel(356.0f, 62.0f + MenuButtonCount * MenuButtonStep + 12.0f);
	AddText(*Panel, "개발자 모드", 27.0f, FVector4(18.0f, 12.0f, 240.0f, 38.0f));
	AddButton(*Panel, "닫기 (`)", FVector4(256.0f, 12.0f, 82.0f, 38.0f), [this]
	{
		if (auto* PC = Cast<ASurvivorPlayerController>(GetOwningPlayerController()))
			PC->SetDeveloperOverlayOpen(false);
	});

	int32 MenuButtonIndex = 0;
	const auto AddSubPanel = [&](const char* Title, float Width, float Height)
	{
		auto* SubPanel = AddPanel(Width, Height);
		SubPanel->Visibility = static_cast<int32>(EUIVisibility::Collapsed);
		AddText(*SubPanel, Title, 27.0f, FVector4(18.0f, 12.0f, Width - 120.0f, 38.0f));
		AddButton(*SubPanel, "뒤로", FVector4(Width - 100.0f, 12.0f, 82.0f, 38.0f), [Panel, SubPanel]
		{
			SubPanel->Visibility = static_cast<int32>(EUIVisibility::Collapsed);
			Panel->Visibility = static_cast<int32>(EUIVisibility::Visible);
		});
		AddButton(*Panel, Title, FVector4(18.0f, 62.0f + MenuButtonIndex++ * MenuButtonStep, 320.0f, 38.0f), [Panel, SubPanel]
		{
			Panel->Visibility = static_cast<int32>(EUIVisibility::Collapsed);
			SubPanel->Visibility = static_cast<int32>(EUIVisibility::Visible);
		});
		return SubPanel;
	};
	// 하위 패널 안의 한 줄짜리 버튼 (세로로 쌓는다)
	const auto AddRowButton = [&](UPanelWidget& SubPanel, const char* Text, float Y, std::function<void()> OnClicked)
	{
		return AddButton(SubPanel, Text, FVector4(18.0f, Y, 320.0f, 38.0f), std::move(OnClicked));
	};
	const auto GridRect = [](int32 Index, float Top)
	{
		return FVector4(18.0f + Index % 2 * 164.0f, Top + Index / 2 * 40.0f, 156.0f, 36.0f);
	};

	// 디버그 오버레이
	auto* DebugPanel = AddSubPanel("디버그 오버레이", 356.0f, 118.0f);
	AddRowButton(*DebugPanel, "픽업 판정 박스 표시", 62.0f,
		[this] { bShowPickupBounds = !bShowPickupBounds; })->WidgetName = "DeveloperPickupBounds";

	// 좀비
	constexpr int32 ZombieRows = (static_cast<int32>(std::size(ZombieChoices)) + 1) / 2;
	auto* ZombiePanel = AddSubPanel("좀비 스폰", 356.0f, 138.0f + ZombieRows * 40.0f + 14.0f);
	AddRowButton(*ZombiePanel, "좀비 AI 비활성화", 62.0f,
		[&Controller] { Controller.QueueAction(EAction::ToggleZombieFreeze); })->WidgetName = "DeveloperZombieAI";
	AddText(*ZombiePanel, "조준한 위치에 스폰", 18.0f, FVector4(18.0f, 110.0f, 320.0f, 28.0f));
	for (int32 Index = 0; Index < static_cast<int32>(std::size(ZombieChoices)); ++Index)
	{
		const auto& Choice = ZombieChoices[Index];
		AddButton(*ZombiePanel, Choice.Label, GridRect(Index, 138.0f),
			[&Controller, Action = Choice.Action] { Controller.QueueAction(Action); });
	}

	// 캐릭터 변경
	constexpr int32 CharacterRows = (static_cast<int32>(std::size(CharacterChoices)) + 1) / 2;
	auto* CharacterPanel = AddSubPanel("캐릭터 변경", 356.0f, 62.0f + CharacterRows * 40.0f + 14.0f);
	for (int32 Index = 0; Index < static_cast<int32>(std::size(CharacterChoices)); ++Index)
	{
		const auto& Choice = CharacterChoices[Index];
		auto* Label = AddButton(*CharacterPanel, Choice.Label, GridRect(Index, 62.0f),
			[&Controller, Action = Choice.Action] { Controller.QueueAction(Action); });
		Label->WidgetName = "DeveloperCharacter" + std::to_string(Index);
	}

	// 무기 획득
	constexpr int32 WeaponCount = static_cast<int32>(EAction::GiveWeaponLast) - static_cast<int32>(EAction::GiveWeaponFirst) + 1;
	auto* WeaponPanel = AddSubPanel("무기 획득", 356.0f, 62.0f + ((WeaponCount + 1) / 2) * 40.0f + 14.0f);
	for (int32 Index = 0; Index < WeaponCount; ++Index)
	{
		const auto Item = static_cast<EItemId>(static_cast<int32>(EItemId::Pistol) + Index);
		const auto Action = static_cast<EAction>(static_cast<int32>(EAction::GiveWeaponFirst) + Index);
		AddButton(*WeaponPanel, GetItemDef(Item).Name, GridRect(Index, 62.0f),
			[&Controller, Action] { Controller.QueueAction(Action); });
	}

	// 증강: 픽업 스폰과 직접 부여
	constexpr int32 FirstAugment = 1;
	constexpr int32 AugmentCount = static_cast<int32>(EEscapeAugment::Count) - FirstAugment;
	constexpr float AugmentTop = 144.0f;
	const float CatalogY = AugmentTop + ((AugmentCount + 1) / 2) * 41.0f;
	auto* AugmentPanel = AddSubPanel("증강", 456.0f, CatalogY + 78.0f);
	AugmentPanel->WidgetName = "DeveloperAugmentPanel";
	AddButton(*AugmentPanel, "증강 픽업 스폰 - 무작위 3택 1", FVector4(18.0f, 62.0f, 420.0f, 38.0f),
		[&Controller] { Controller.QueueAction(EAction::SpawnAugmentPickup); });
	AddText(*AugmentPanel, "선택한 증강을 내 캐릭터에 부여합니다.", 18.0f, FVector4(18.0f, 108.0f, 420.0f, 30.0f));
	for (int32 Index = 0; Index < AugmentCount; ++Index)
	{
		const auto Augment = static_cast<EEscapeAugment>(Index + FirstAugment);
		const auto Action = static_cast<EAction>(static_cast<int32>(EAction::GrantAugmentFirst) + Index);
		const FVector4 Rect(18.0f + Index % 2 * 214.0f, AugmentTop + Index / 2 * 41.0f, 206.0f, 36.0f);
		auto* Label = AddButton(*AugmentPanel, GetEscapeAugmentName(Augment), Rect,
			[&Controller, Action] { Controller.QueueAction(Action); });
		Label->WidgetName = "DeveloperAugment" + std::to_string(Index + FirstAugment);
	}
	AddText(*AugmentPanel, "미구현 증강", 17.0f, FVector4(18.0f, CatalogY, 420.0f, 27.0f));
	auto* CatalogOnly = AddText(*AugmentPanel, "수류탄 보급   -   퓨즈", 17.0f, FVector4(18.0f, CatalogY + 29.0f, 420.0f, 27.0f));
	CatalogOnly->RenderOpacity = 0.6f;

	// 맵: 이동과 헬기 피날레 무전
	auto* MapPanel = AddSubPanel("맵", 356.0f, 162.0f);
	AddButton(*MapPanel, "L4DCity로 이동", GridRect(0, 62.0f),
		[&Controller] { Controller.QueueAction(EAction::TravelL4DCity); });
	AddButton(*MapPanel, "L4DCity2로 이동", GridRect(1, 62.0f),
		[&Controller] { Controller.QueueAction(EAction::TravelL4DCity2); });
	AddRowButton(*MapPanel, "무전 남은 시간 10초 (L4DCity2)", 106.0f,
		[&Controller] { Controller.QueueAction(EAction::SetFinaleRadioTenSeconds); });

	// 치트
	auto* CheatPanel = AddSubPanel("치트", 356.0f, 206.0f);
	AddRowButton(*CheatPanel, "체력 회복", 62.0f, [&Controller] { Controller.QueueAction(EAction::CheatHeal); });
	AddRowButton(*CheatPanel, "즉시 부활", 106.0f, [&Controller] { Controller.QueueAction(EAction::CheatRevive); });
	AddRowButton(*CheatPanel, "나를 노리는 특수 좀비 제거", 150.0f,
		[&Controller] { Controller.QueueAction(EAction::KillTargetingSpecials); });
}

bool AEscapeHUD::SetDeveloperOverlayVisible(bool bVisible)
{
	if (!DeveloperOverlay && bVisible)
	{
		auto* Controller = Cast<ASurvivorPlayerController>(GetOwningPlayerController());
		if (!Controller) return false;

		DeveloperOverlay = NewObject<UUserWidget>(nullptr);
		DeveloperOverlay->SetOwningWorld(GetWorld());
		DeveloperOverlay->OnDestroyed = [this] { DeveloperOverlay = nullptr; };
		auto* Root = NewObject<UCanvasPanel>(nullptr);
		DeveloperOverlay->SetRootWidget(Root);
		BuildDeveloperOverlay(*Root, *Controller);
		DeveloperOverlay->AddToViewport(100);
		if (!DeveloperOverlay->IsInViewport())
		{
			DeveloperOverlay->Destroy();
			return false;
		}
	}
	if (!DeveloperOverlay) return false;
	DeveloperOverlay->Visibility = static_cast<int32>(bVisible ? EUIVisibility::Visible : EUIVisibility::Collapsed);
	return true;
}

bool AEscapeHUD::SetPauseMenuVisible(bool bVisible)
{
	if (!PauseMenu && bVisible)
	{
		PauseMenu = NewObject<UUserWidget>(nullptr);
		PauseMenu->SetOwningWorld(GetWorld());
		PauseMenu->OnDestroyed = [this] { PauseMenu = nullptr; };
		auto* Root = NewObject<UCanvasPanel>(nullptr);
		PauseMenu->SetRootWidget(Root);

		// 화면 전체를 어둡게 덮어 뒤의 게임 화면과 구분한다
		auto* Dim = NewObject<UImage>(nullptr);
		Dim->Anchors = FVector4(0.0f, 0.0f, 1.0f, 1.0f);
		Dim->Offsets = FVector4(0.0f, 0.0f, 0.0f, 0.0f);
		Dim->ColorAndOpacity = FLinearColor(0.0f, 0.0f, 0.0f, 0.62f);
		Root->AddChild(Dim);

		constexpr float Width = 380.0f;
		constexpr float ButtonHeight = 58.0f;
		constexpr float ButtonStep = 72.0f;
		auto* Panel = NewObject<UPanelWidget>(nullptr);
		Panel->Anchors = FVector4(0.5f, 0.5f, 0.5f, 0.5f);
		Panel->AlignmentX = 0.5f;
		Panel->AlignmentY = 0.5f;
		Panel->Offsets = FVector4(0.0f, 0.0f, Width, 110.0f + 3 * ButtonStep);
		Root->AddChild(Panel);

		auto* Title = NewObject<UTextBlock>(nullptr);
		Title->SetText("메뉴");
		Title->FontSize = 48.0f;
		Title->bAutoSize = false;
		Title->Justification = 1;
		Title->Offsets = FVector4(0.0f, 0.0f, Width, 64.0f);
		Title->Visibility = static_cast<int32>(EUIVisibility::HitTestInvisible);
		Panel->AddChild(Title);

		int32 Index = 0;
		const auto AddButton = [&](const char* Text, std::function<void()> OnClicked)
		{
			auto* Button = NewObject<UButton>(nullptr);
			Button->Offsets = FVector4(0.0f, 100.0f + Index++ * ButtonStep, Width, ButtonHeight);
			Button->NormalColor = FLinearColor(0.08f, 0.08f, 0.08f, 0.88f);
			Button->HoveredColor = FLinearColor(0.30f, 0.30f, 0.30f, 0.96f);
			Button->PressedColor = FLinearColor(0.16f, 0.16f, 0.16f, 1.0f);
			Button->CornerRadius = 6.0f;
			Button->OnClicked = std::move(OnClicked);
			Panel->AddChild(Button);

			auto* Label = NewObject<UTextBlock>(nullptr);
			Label->SetText(Text);
			Label->FontSize = 30.0f;
			Label->bAutoSize = false;
			Label->Justification = 1;
			Label->Offsets = FVector4(0.0f, 10.0f, Width, 40.0f);
			Label->Visibility = static_cast<int32>(EUIVisibility::HitTestInvisible);
			Button->AddChild(Label);
		};
		AddButton("계속하기", [this]
		{
			if (auto* PC = Cast<ASurvivorPlayerController>(GetOwningPlayerController())) PC->SetPauseMenuOpen(false);
		});
		AddButton("메인 메뉴로", [this]
		{
			if (auto* PC = Cast<ASurvivorPlayerController>(GetOwningPlayerController())) PC->SetPauseMenuOpen(false);
			// 세션(네트워크)을 정리하고 메인 메뉴 맵을 연다. 협동 게임 인스턴스가 없으면 맵만 바꾼다
			if (auto* Instance = Cast<UCoopGameInstance>(UGameplayStatics::GetGameInstance(GetWorld())))
				Instance->LeaveLobby();
			else if (GetWorld())
				UGameplayStatics::OpenLevel(GetWorld(), "MainMenu");
		});
		AddButton("게임 종료", [] { RequestEngineExit("pause menu quit"); });

		PauseMenu->AddToViewport(110);
		if (!PauseMenu->IsInViewport())
		{
			PauseMenu->Destroy();
			return false;
		}
	}
	if (!PauseMenu) return false;
	PauseMenu->Visibility = static_cast<int32>(bVisible ? EUIVisibility::Visible : EUIVisibility::Collapsed);
	return true;
}

void AEscapeHUD::UpdateDeveloperOverlay(const ASurvivorCharacter& Survivor)
{
	if (!DeveloperOverlay || !DeveloperOverlay->IsVisible()) return;
	const auto* Panel = DeveloperOverlay->GetRootWidget();

	SetText(*Panel, "DeveloperZombieAI", AZombieActor::bDebugFreezeAI ? "좀비 AI 비활성화 [켜짐]" : "좀비 AI 비활성화 [꺼짐]");
	SetText(*Panel, "DeveloperPickupBounds", bShowPickupBounds ? "픽업 판정 박스 표시 [켜짐]" : "픽업 판정 박스 표시 [꺼짐]");
	for (int32 Index = 0; Index < static_cast<int32>(std::size(CharacterChoices)); ++Index)
		SetText(*Panel, "DeveloperCharacter" + std::to_string(Index),
			FString(Survivor.GetSurvivorCharacterIndex() == Index ? "> " : "") + CharacterChoices[Index].Label);

	const auto* AugmentPanel = FindChild<UPanelWidget>(*Panel, "DeveloperAugmentPanel");
	if (!AugmentPanel || !AugmentPanel->IsVisible()) return;
	for (int32 Id = 1; Id < static_cast<int32>(EEscapeAugment::Count); ++Id)
	{
		auto* Label = FindChild<UTextBlock>(*AugmentPanel, "DeveloperAugment" + std::to_string(Id));
		if (!Label) continue;

		const auto Augment = static_cast<EEscapeAugment>(Id);
		const bool bAvailable = Survivor.CanAcquireAugment(Augment);
		Label->SetText(FString(Survivor.HasAugment(Augment) ? "[획득] " : "") + GetEscapeAugmentName(Augment));
		Label->GetParent()->Visibility = static_cast<int32>(bAvailable ? EUIVisibility::Visible : EUIVisibility::HitTestInvisible);
		Label->GetParent()->RenderOpacity = bAvailable ? 1.0f : 0.5f;
	}
}

bool AEscapeHUD::IsGameplayHudHidden() const
{
	// 인트로·사망·컷씬·통계 화면에서 게임플레이 HUD 숨김 여부 반환
	const UUserWidget* Widget = GetWidget();
	const UPanelWidget* Root = Widget ? Widget->GetRootWidget() : nullptr;
	if (!Widget || !Root || !Widget->IsVisible()) return true;
	const UWorld* World = GetWorld();
	if (World)
	{
		const UCoopGameInstance* Instance = Cast<UCoopGameInstance>(UGameplayStatics::GetGameInstance(World));
		if (Instance && Instance->IsIntroPending()) return true;
		const AHeliFinaleRadio* Radio = FinaleRadio ? FinaleRadio : AHeliFinaleRadio::Find(*World);
		if (Radio && Radio->IsCinematic()) return true;
	}
	const APlayerController* PC = GetOwningPlayerController();
	const ASurvivorCharacter* Survivor = PC ? Cast<ASurvivorCharacter>(PC->GetPawn()) : nullptr;
	if (!Survivor || Survivor->IsSurvivorDead() || Survivor->IsIntroLocked() || Survivor->IsRoundEndLocked())
		return true;
	if (EndedSaferoom != nullptr) return true;
	return false;
}

void AEscapeHUD::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	// LAN 클라이언트는 HUD만 직접 틱하고 컴포넌트의 자동 틱은 해제한다.
	if (GetWorld() && GetWorld()->IsNetClient()) AugmentUI->TickComponent(DeltaTime);

	APlayerController* PC = GetOwningPlayerController();
	const auto* Survivor = PC ? Cast<ASurvivorCharacter>(PC->GetPawn()) : nullptr;
	const bool bDead = Survivor && Survivor->IsSurvivorDead();
	if (Survivor) UpdateDeveloperOverlay(*Survivor);
	const AInteractableActor* Target = Survivor ? Survivor->FindAvailableInteractable() : nullptr;
	if (Survivor) Survivor->GetWeaponFeel()->SetInteractionFocus(Target != nullptr);

	UUserWidget* Widget = GetWidget();
	UPanelWidget* Root = Widget ? Widget->GetRootWidget() : nullptr;
	if (!Root)
	{
		SetHudVignette(0.0f);
		return;
	}
	if (auto* Instance = Cast<UCoopGameInstance>(UGameplayStatics::GetGameInstance(GetWorld())))
		if (Instance->IsIntroPending())
		{
			SetShown(*Root, false);
			SetHudVignette(0.0f);
			return;
		}

	const float RespawnTime = bDead ? Survivor->GetRespawnTimeLeft() : 0.0f;
	const UWeaponComponent* AimWeapon = Survivor ? Survivor->GetWeapon() : nullptr;
	const bool bAimingScope = !bDead && AimWeapon && AimWeapon->IsAiming();
	const bool bShowHealthEffects = Survivor && Survivor->ShouldShowHealthEffects();
	float VignetteIntensity = bShowHealthEffects ? LowHealthVignetteIntensity : 0.0f;
	if (bAimingScope) VignetteIntensity = AimVignetteIntensity;
	else if (RespawnTime > 0.0f) VignetteIntensity = RespawnVignetteIntensity;
	SetHudVignette(VignetteIntensity);

	SetShown(*Root, Survivor != nullptr);
	SetDeathLayout(*Root, bDead);
	if (!Survivor) return;

	// 헬기 피날레: 화면 위쪽 목표 문구. 탈출 컷씬부터는 통계 화면만 남기고 HUD를 숨긴다
	if (!bFinaleSearched && GetWorld())
	{
		bFinaleSearched = true;
		FinaleRadio = AHeliFinaleRadio::Find(*GetWorld());
	}
	SetText(*Root, "FinaleObjective", FinaleRadio ? FinaleRadio->GetObjectiveText(Survivor) : FString());
	if (FinaleRadio && FinaleRadio->IsCinematic())
	{
		// 이름이 완전히 표시된 뒤 크레딧 유지 구간에서 탈출 이미지를 나타낸다.
		const bool bCredits = FinaleRadio->GetPhase() == EHeliFinalePhase::Credits;
		if (bCredits)
		{
			CreditsElapsed += DeltaTime;
			if (UPanelWidget* Credits = FindChild<UPanelWidget>(*Root, "FinaleCredits"))
			{
				Credits->RenderOpacity = FinaleRadio->GetCreditsOpacity(CreditsElapsed);
				if (UImage* Escaped = FindChild<UImage>(*Credits, "CreditsEscaped"))
				{
					const float FadeStart = FinaleRadio->CreditsFadeIn + FinaleRadio->CreditsHold * 0.1f;
					const float FadeDuration = FMath::Max(FinaleRadio->CreditsHold * 0.3f, SMALL_NUMBER);
					Escaped->RenderOpacity = FMath::Clamp((CreditsElapsed - FadeStart) / FadeDuration, 0.0f, 1.0f);
				}
			}
			for (UWidget* Child : Root->GetChildren())
				SetShown(*Child, Child->WidgetName == "FinaleCredits");
			return;
		}
		if (!EndedSaferoom && GetWorld()) EndedSaferoom = FindEndedSaferoom(*GetWorld());
		if (EndedSaferoom) StatsElapsed += DeltaTime;
		UpdateStatsScreen(*Root, *GetWorld(), EndedSaferoom, StatsElapsed);
		for (UWidget* Child : Root->GetChildren())
			SetShown(*Child, EndedSaferoom && Child->WidgetName == "StatsPanel");
		return;
	}

	// 끝 세이프룸에 도착했으면 배경을 흐리고 통계를 차례로 보여 준다
	if (!EndedSaferoom && GetWorld()) EndedSaferoom = FindEndedSaferoom(*GetWorld());
	if (EndedSaferoom)
	{
		StatsElapsed += DeltaTime;
		SetStatsBlur(Survivor->GetCamera(), true);
	}
	if (UPanelWidget* Health = FindChild<UPanelWidget>(*Root, "LocalHealth"))
		UpdateHealth(*Health, Survivor);
	UpdateTeam(*Root, *Survivor, !bDead);
	UpdateRespawnCountdown(*Root, RespawnTime);
	if (bDead) return;

	UpdateStatsScreen(*Root, *GetWorld(), EndedSaferoom, StatsElapsed);
	UpdateInventory(*Root, *Survivor);
	// 일으켜지는 쪽·치료받는 쪽도 진행 바를 본다 (L4D처럼)
	const UInteractionComponent* ShownInteraction = Survivor->GetInteraction();
	FString InteractionLabel;
	const USurvivorHealthComponent* LocalHealth = Survivor->GetHealth();
	if ((!ShownInteraction || !ShownInteraction->IsBusy()) && LocalHealth && GetWorld())
	{
		const bool bDowned = LocalHealth->IsDowned();
		const char* HelperText = bDowned ? "일으키는 중" : "동료 치료 중";
		const bool bMayBeHelped = bDowned ? LocalHealth->IsBeingRevived() : LocalHealth->GetState() == ELifeState::Alive;
		if (bMayBeHelped)
			if (const ASurvivorCharacter* Helper = FindHelper(*GetWorld(), *Survivor, HelperText))
			{
				ShownInteraction = Helper->GetInteraction();
				InteractionLabel = bDowned ? "일으켜지는 중" : "치료받는 중";
			}
	}
	UpdateInteraction(*Root, ShownInteraction, InteractionLabel);
	UpdateCrosshair(*Root, *Survivor, bDead);
	UpdateAimInfo(*Root, *Survivor, bDead, Cast<APickupActor>(Target));
	UpdateHUDState(*Root, *Survivor);
}

void AEscapeHUD::SetDeathLayout(UPanelWidget& Root, bool bDead)
{
	constexpr auto TopName = "DeathLetterboxTop";
	constexpr auto BottomName = "DeathLetterboxBottom";
	const UWidget* TopBar = Root.FindWidget(TopName);
	if (bDead == (TopBar && TopBar->IsVisible())) return;

	if (bDead) VisibilityBeforeDeath.Reset();
	for (UWidget* Child : Root.GetChildren())
	{
		const FString& Name = Child->WidgetName;
		if (Name == "Squad" || Name == "Respawn" || Name == TopName || Name == BottomName) continue;

		if (bDead)
		{
			VisibilityBeforeDeath.Add(Name, Child->Visibility);
			SetShown(*Child, false);
		}
		else if (const int32* Previous = VisibilityBeforeDeath.Find(Name))
		{
			Child->Visibility = *Previous;
		}
	}
	if (!bDead) VisibilityBeforeDeath.Reset();

	// 같은 화면 높이 비율을 써서 체력 카드와 하단 레터박스가 함께 움직인다.
	if (UWidget* Squad = Root.FindWidget("Squad"))
	{
		const float Shift = bDead ? -DeathLetterboxHeight : DeathLetterboxHeight;
		Squad->Anchors.Y += Shift;
		Squad->Anchors.W += Shift;
	}
	SetDeathLetterboxBar(Root, TopName, 0.0f, DeathLetterboxHeight, bDead);
	SetDeathLetterboxBar(Root, BottomName, 1.0f - DeathLetterboxHeight, 1.0f, bDead);
}

void AEscapeHUD::EndPlay()
{
	if (auto* Controller = Cast<ASurvivorPlayerController>(GetOwningPlayerController()))
	{
		if (const auto* Survivor = Cast<ASurvivorCharacter>(Controller->GetPawn()))
			Survivor->GetWeaponFeel()->SetInteractionFocus(false);
		Controller->SetAugmentMenuOpen(false);
		Controller->SetDeveloperOverlayOpen(false);
		Controller->SetPauseMenuOpen(false);
	}
	if (DeveloperOverlay) DeveloperOverlay->Destroy();
	if (PauseMenu) PauseMenu->Destroy();
	SetHudVignette(0.0f);
	Super::EndPlay();
}

void AEscapeHUD::SetStatsBlur(UCameraComponent* Camera, bool bBlur)
{
	if (!Camera || bStatsBlurApplied == bBlur) return;
	bStatsBlurApplied = bBlur;
	if (bBlur)
	{
		// 초점을 눈앞 1cm에 두고 원경 블러를 키우면 화면 전체가 흐려진다
		Camera->bEnableDepthOfField = true;
		Camera->FocalDistance = 1.0f;
		Camera->ApertureFStop = 1.2f;
		Camera->FarBlurScale = 4.0f;
		Camera->FarMaxBlurRadius = 24.0f;
	}
	else
	{
		Camera->bEnableDepthOfField = false;
	}
}

void AEscapeHUD::SetHudVignette(float Intensity)
{
	if (Intensity <= 0.0f && !VignetteBeforeHud.has_value()) return;

	// 월드를 닫을 때 LAN 로컬 컨트롤러가 HUD보다 먼저 정리될 수 있다.
	const UWorld* World = GetWorld();
	const APlayerController* PC = GetOwningPlayerController();
	APlayerCameraManager* Camera = PC && World && World->GetPlayerController() == PC
		? PC->GetCameraManager() : nullptr;
	if (Intensity > 0.0f)
	{
		if (!Camera) return;
		// 처음 켤 때만 원래 값을 기억한다 (부활 대기 → 정조준처럼 세기만 바뀔 때는 그대로 둔다)
		if (!VignetteBeforeHud.has_value()) VignetteBeforeHud = Camera->VignetteIntensity;
		Camera->VignetteIntensity = std::max(*VignetteBeforeHud, Intensity);
	}
	else
	{
		if (Camera) Camera->VignetteIntensity = *VignetteBeforeHud;
		VignetteBeforeHud.reset();
	}
}
