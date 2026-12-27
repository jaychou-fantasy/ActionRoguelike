// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "SSaveGame.generated.h"

USTRUCT()
struct FActorSaveData
{
	GENERATED_BODY()
public:
	UPROPERTY()
	FString ActorName;
	
	UPROPERTY()
	FTransform Transform;
	
	UPROPERTY()
	//uint8 means Byte
	TArray<uint8> ByteData;
};

/**
 * 
 */
UCLASS()
class ACTIONROGUELIKE_API USSaveGame : public USaveGame
{
	GENERATED_BODY()
	

public:
	static constexpr int32 CurrentVersion = 1;

	// Keep the CDO at zero: old tagged saves have no DataVersion property.
	UPROPERTY()
	int32 DataVersion = 0;

	bool UpgradeToCurrentVersion();

	UPROPERTY()
	int32 Credits = 0;
	
	UPROPERTY()
	TArray<FActorSaveData> SavedActors;

};
