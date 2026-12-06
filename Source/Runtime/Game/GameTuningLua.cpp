#include "EnginePCH.h"
#include "Game/GameTuningLua.h"
#include "Game/GameTypes.h"
#include "Game/ItemTable.h"
#include "Script/LuaScriptManager.h"
#include <sol/sol.hpp>
#include <chrono>
#include <cmath>
#include <fstream>

namespace
{
	using FClock = std::chrono::steady_clock;
	constexpr auto CheckInterval = std::chrono::milliseconds(500);

	bool bTriedOnce = false;
	bool bMissingLogged = false;
	fs::file_time_type LastWriteTime;
	FClock::time_point NextCheck;
	uint32_t Version = 0;

	// Lua 이름 → C++ 값. 이름은 GameTypes.h의 GameTuning 이름과 같다
	struct FFloatField { const char* Name; float* Value; };
	const FFloatField TuningFields[] =
	{
#define TUNING_FIELD(N) { #N, &GameTuning::N },
		TUNING_FIELD(MoveSpeed) TUNING_FIELD(CrouchMoveSpeed) TUNING_FIELD(JumpHeight) TUNING_FIELD(CrouchSpreadBonus)
		TUNING_FIELD(LowHealthThreshold) TUNING_FIELD(LowHealthSpeedScale) TUNING_FIELD(ZombieHitSlowTime) TUNING_FIELD(ZombieHitSlowScale)
		TUNING_FIELD(DefaultMaxHealth) TUNING_FIELD(TempHealthDecayPerSec) TUNING_FIELD(TempHealthKeepHealth) TUNING_FIELD(FriendlyFireScale)
		TUNING_FIELD(FallDamageMinSpeed) TUNING_FIELD(FallDamagePerSpeed)
		TUNING_FIELD(ZombieMaxHealth) TUNING_FIELD(ZombieAttackDamage) TUNING_FIELD(ZombieDetectionRadius)
		TUNING_FIELD(ZombieSightRadius) TUNING_FIELD(ZombieSightHalfAngleDeg) TUNING_FIELD(ZombieGunNoiseRadius)
		TUNING_FIELD(ZombieAggroMemory) TUNING_FIELD(ZombieLoseRadius)
		TUNING_FIELD(ZombieAttackRadius) TUNING_FIELD(ZombieChaseStopDistance) TUNING_FIELD(ZombieAttackCooldown) TUNING_FIELD(ZombieWalkSpeed)
		TUNING_FIELD(DownedMaxHealth) TUNING_FIELD(DownedDecayPerSec) TUNING_FIELD(ReviveTime) TUNING_FIELD(ReviveHealth)
		TUNING_FIELD(ReviveTempHealth) TUNING_FIELD(RespawnDelay) TUNING_FIELD(SlotSwitchTime)
		TUNING_FIELD(ShoveRange) TUNING_FIELD(ShoveAngleDeg) TUNING_FIELD(ShoveStunTime) TUNING_FIELD(ShovePushDistance) TUNING_FIELD(ShoveCooldown)
		TUNING_FIELD(InteractTraceDistance) TUNING_FIELD(InteractCancelDistance) TUNING_FIELD(PickupOutlineRadius)
		TUNING_FIELD(AdrenalineDuration) TUNING_FIELD(AdrenalineMoveBonus) TUNING_FIELD(AdrenalineInteractBonus)
#undef TUNING_FIELD
	};

	bool ReadNumber(const sol::object& Value, const FString& Where, double& Out)
	{
		if (Value.get_type() != sol::type::number)
		{
			KRS_LOG(Warning, "[GameTuning] {} : 숫자가 아니어서 무시한다", Where);
			return false;
		}
		Out = Value.as<double>();
		if (!std::isfinite(Out))
		{
			KRS_LOG(Warning, "[GameTuning] {} : 유한한 숫자가 아니어서 무시한다", Where);
			return false;
		}
		return true;
	}

	void ApplyTuning(const sol::table& Table)
	{
		for (const auto& [Key, Value] : Table)
		{
			if (Key.get_type() != sol::type::string) continue;
			const FString Name = Key.as<FString>();
			const FFloatField* Field = nullptr;
			for (const FFloatField& Candidate : TuningFields)
				if (Name == Candidate.Name) { Field = &Candidate; break; }
			if (!Field)
			{
				KRS_LOG(Warning, "[GameTuning] Tuning.{} : 모르는 이름이다 (오타?)", Name);
				continue;
			}
			double Number = 0.0;
			if (ReadNumber(Value, "Tuning." + Name, Number))
				*Field->Value = static_cast<float>(Number);
		}
	}

	// 아이템 칸 하나를 덮어쓴다. 모르는 이름이면 false
	bool ApplyItemField(FItemDef& Def, const FString& Name, const sol::object& Value, const FString& Where)
	{
		auto Float = [&](float& Target) { double N; if (ReadNumber(Value, Where, N)) Target = static_cast<float>(N); return true; };
		auto Int = [&](int32& Target) { double N; if (ReadNumber(Value, Where, N)) Target = static_cast<int32>(std::lround(N)); return true; };
		auto Bool = [&](bool& Target)
		{
			if (Value.get_type() == sol::type::boolean) Target = Value.as<bool>();
			else KRS_LOG(Warning, "[GameTuning] {} : true/false가 아니어서 무시한다", Where);
			return true;
		};

		if (Name == "Damage")     return Float(Def.Damage);
		if (Name == "FireRate")   return Float(Def.FireRate);
		if (Name == "Auto")       return Bool(Def.bAuto);
		if (Name == "MagSize")    return Int(Def.MagSize);
		if (Name == "MaxReserve") return Int(Def.MaxReserve);
		if (Name == "ReloadTime") return Float(Def.ReloadTime);
		if (Name == "SpreadDeg")  return Float(Def.SpreadDeg);
		if (Name == "Pellets")    return Int(Def.Pellets);
		if (Name == "CanAim")     return Bool(Def.bCanAim);
		if (Name == "SwingTime")  return Float(Def.SwingTime);
		if (Name == "Range")      return Float(Def.Range);
		if (Name == "ArcDeg")     return Float(Def.ArcDeg);
		if (Name == "Heal")       return Float(Def.Heal);
		if (Name == "TempHeal")   return Float(Def.TempHeal);
		if (Name == "UseTime")    return Float(Def.UseTime);
		return false;
	}

	void ApplyItems(const sol::table& Table)
	{
		for (const auto& [Key, Value] : Table)
		{
			if (Key.get_type() != sol::type::string) continue;
			const FString ItemKey = Key.as<FString>();
			FItemDef* Def = GetMutableItemDef(FindItemIdByKey(ItemKey));
			if (!Def)
			{
				KRS_LOG(Warning, "[GameTuning] Items.{} : 모르는 아이템이다 (오타?)", ItemKey);
				continue;
			}
			if (Value.get_type() != sol::type::table)
			{
				KRS_LOG(Warning, "[GameTuning] Items.{} : 표가 아니어서 무시한다", ItemKey);
				continue;
			}
			for (const auto& [FieldKey, FieldValue] : Value.as<sol::table>())
			{
				if (FieldKey.get_type() != sol::type::string) continue;
				const FString FieldName = FieldKey.as<FString>();
				const FString Where = "Items." + ItemKey + "." + FieldName;
				if (!ApplyItemField(*Def, FieldName, FieldValue, Where))
					KRS_LOG(Warning, "[GameTuning] {} : 모르는 이름이다 (오타?)", Where);
			}
		}
	}

	void Load()
	{
		std::ifstream File(FLuaScriptManager::ToPath(GameTuningLua::ScriptPath), std::ios::binary);
		if (!File)
		{
			KRS_LOG(Error, "[GameTuning] {} 을 열 수 없다. C++ 기본값을 쓴다", GameTuningLua::ScriptPath);
			return;
		}
		const FString Code{ std::istreambuf_iterator<char>(File), std::istreambuf_iterator<char>() };

		sol::state& Lua = FLuaScriptManager::Get().GetState();
		sol::environment Env(Lua, sol::create, Lua.globals());
		sol::protected_function_result Result = Lua.safe_script(Code, Env, sol::script_pass_on_error,
			FString("@") + GameTuningLua::ScriptPath);
		if (!Result.valid())
		{
			sol::error Err = Result;
			KRS_LOG(Error, "[GameTuning] {} 오류. 값을 바꾸지 않는다\n{}", GameTuningLua::ScriptPath, Err.what());
			return;
		}

		if (sol::optional<sol::table> Tuning = Env["Tuning"]) ApplyTuning(*Tuning);
		if (sol::optional<sol::table> Items = Env["Items"]) ApplyItems(*Items);
		++Version;
		KRS_LOG(Info, "[GameTuning] {} 적용 (버전 {})", GameTuningLua::ScriptPath, Version);
	}
}

namespace GameTuningLua
{
	void Update()
	{
		const FClock::time_point Now = FClock::now();
		if (bTriedOnce && Now < NextCheck) return;
		NextCheck = Now + CheckInterval;

		std::error_code Ec;
		const fs::file_time_type WriteTime = fs::last_write_time(FLuaScriptManager::ToPath(ScriptPath), Ec);
		if (Ec)
		{
			if (!bMissingLogged)
				KRS_LOG(Warning, "[GameTuning] {} 이 없다. C++ 기본값을 쓴다", ScriptPath);
			bMissingLogged = true;
			bTriedOnce = true;
			return;
		}
		if (bTriedOnce && WriteTime == LastWriteTime) return;
		bTriedOnce = true;
		bMissingLogged = false;
		LastWriteTime = WriteTime;
		Load();
	}

	uint32_t GetVersion()
	{
		return Version;
	}
}
