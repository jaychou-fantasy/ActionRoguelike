// Fill out your copyright notice in the Description page of Project Settings.


#include "SSaveGame.h"

bool USSaveGame::UpgradeToCurrentVersion()
{
	if (Credits < 0 || DataVersion < 0 || DataVersion > CurrentVersion)
	{
		return false;
	}
	if (DataVersion == 0)
	{
		// Version 1 adds only the marker. Preserve Credits and SavedActors verbatim.
		DataVersion = 1;
	}
	return DataVersion == CurrentVersion;
}


