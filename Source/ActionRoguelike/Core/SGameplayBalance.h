#pragma once

#include "CoreMinimal.h"

class FConfigSection;

// Read-only process snapshot. Edit Config/DefaultGame.ini, then restart the editor/game.
// These legacy defaults keep the whole preset consistent if validation fails.
struct FSGameplayBalance
{
	static constexpr const TCHAR* SectionName = TEXT("ActionRoguelike.Balance");
	static const FSGameplayBalance& Get();
	static bool TryRead(const FConfigSection* Section, FSGameplayBalance& Out, FString& Error);

	float SpawnTimerInterval = 2.0f;
	int32 FallbackMaxBots = 10;
	int32 CreditsPerKill = 20;
	float RespawnDelay = 2.0f;
	int32 CreditsPickup = 80;
	int32 HealthPotionCost = 50;
	float MagicProjectileDamageScale = 1.0f;
	float ThornsReflectFraction = 0.2f;
	float ProjectileAimRange = 5000.0f;
	float ProjectileAimRadius = 20.0f;

	float ScaleMagicDamage(float BaseDamage) const { return BaseDamage * MagicProjectileDamageScale; }
};
