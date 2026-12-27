// Fill out your copyright notice in the Description page of Project Settings.


#include "SActionComponent.h"
#include "SAction.h"
#include "../ActionRoguelike.h"
#include "Net/UnrealNetwork.h"
#include "Engine/ActorChannel.h"

//1-the name you see in UEeditor; 2-the real c++ name to be refered; 3-STAT GROUP name
//that's just a registeration.
DECLARE_CYCLE_STAT(TEXT("StartActionByName"),STAT_StartActionByName,STATGROUP_STANFORD);


USActionComponent::USActionComponent()
{

	PrimaryComponentTick.bCanEverTick = true;

	SetIsReplicatedByDefault(true);
}



void USActionComponent::BeginPlay()
{
	Super::BeginPlay();

	//server only
	//let the server be the only owner of action�1�7�1�7others are server'action,then replicated to client
	if (GetOwner()->HasAuthority())
	{
		for (TSubclassOf<USAction> ActionClass : DefaultActions)
		{
			AddAction(GetOwner(), ActionClass);
		}
	}

}

void USActionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	//Stop All
	//why do the copy:  because we call "Stop Action"--this triggered "Remove Action" from Actions.
	//but you can't remove action from Actions while you are iterating it;
	TArray<USAction*> ActionsCopy = Actions;
	for (USAction* Action : ActionsCopy)
	{
		if (Action && Action->IsRunning())
		{
			Action->StopAction(GetOwner());
		}
	}
	
	//do your job, then "endplay"
	Super::EndPlay(EndPlayReason);
}

void USActionComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	//FString DebugMsg = GetNameSafe(GetOwner()) + " : " + ActiveGameplayTags.ToStringSimple();
	//GEngine->AddOnScreenDebugMessage(-1, 0.0f, FColor::White, DebugMsg);
	// Draw All Actions
	for (USAction* Action : Actions)
	{
		FColor TextColor = Action->IsRunning() ? FColor::Blue : FColor::White;
		FString ActionMsg = FString::Printf(TEXT("[%s] Action: %s : IsRunning: %s"),*GetNameSafe(GetOwner()),*Action->ActionName.ToString(),Action->IsRunning() ? TEXT("true") : TEXT("false"));
		LogOnScreen(this, ActionMsg, TextColor, 0.0f);
	}

}

void USActionComponent::AddAction(AActor* Instigator, TSubclassOf<USAction> ActionClass)
{
	if (!ensure(ActionClass))
	{
		return;
	}

	// Skip for clients
	if (!GetOwner()->HasAuthority())
	{
		UE_LOG(LogTemp, Warning, TEXT("Client attempting to AddAction. [Class: %s]"), *GetNameSafe(ActionClass));
		return;
	}
	
	// The Outer can be thought of as a container. When we create a new action here with ActionComponent as the Outer,
	// if the ActionComponent (the Outer) is destroyed, all actions within it will also be destroyed.
	// Here, the action's Outer is set to ActionComponent.
	// This means action->GetOuter() returns ActionComponent, and action->GetOuter()->GetOuter() returns the SCharacter.
	USAction* NewAction = NewObject<USAction>(GetOuter(), ActionClass);
	NewAction->Initialize(this);
	// Similar to CreateDefaultSubobject

	if (ensure(NewAction))
	{
		Actions.Add(NewAction);
		UE_LOG(LogTemp, Log, TEXT("Add action named:%s"), *GetNameSafe(NewAction));

		// Next, we design a way to automatically add actions without needing to specify them in DefaultActions,
		// but instead via bAutoStart.
		// (This is essentially equivalent to manually adding them in UE, but by changing the bAutoStart value in specific action subclasses,
		// you can decide whether to auto-start the action during BeginPlay.)
		if (NewAction->bAutoStart && NewAction->CanStart(Instigator))
		{
			NewAction->StartAction(Instigator);
		}
	}
}

void USActionComponent::RemoveAction(USAction* ActionToRemove)
{
	if (!ensure(ActionToRemove && !ActionToRemove->IsRunning()))
	{
		return;
	}

	Actions.Remove(ActionToRemove);
}

USAction* USActionComponent::GetAction(TSubclassOf<USAction> ActionClass) const
{
	for (USAction* Action :Actions)
	{
		//SubclassToCheck->IsA(SomeParentClass)：is a function to check if SubclassToCheck is a subclass of the SomeParentClass
		if (Action && Action->IsA((ActionClass)))
		{
			return Action;
		}
	}
	return nullptr;
}


bool USActionComponent::StartActionByName(AActor* Instigator, FName ActionName)
{
	//the real timer of STAT.
	SCOPE_CYCLE_COUNTER(STAT_StartActionByName);
	
	for (USAction* Action : Actions)
	{
		if (Action && Action->ActionName == ActionName)
		{
			UE_LOG(LogTemp, Warning, TEXT("Checking Action: %s"), *Action->ActionName.ToString());
			if (!Action->CanStart(Instigator))
			{
				FString FailingMsg = FString::Printf(TEXT("Failed to run: %s"), *ActionName.ToString());
				GEngine->AddOnScreenDebugMessage(-1, 2.0f, FColor::Red, FailingMsg);
				// -1 means create a new message every time

				continue;
			}
			// If running on the client, execute the RPC to notify the server to also start this action.
			// The local action will also call StartAction.
			// This ensures that actions performed on the client are visible to the server and other players.
			if (!GetOwner()->HasAuthority())
			{
				ServerStartActionByName(Instigator, ActionName);
			}
			TRACE_BOOKMARK(TEXT("StartActionByName: %s"), *GetNameSafe(Action));
			Action->StartAction(Instigator);
			// @fixme: If actions performed on the server cannot replicate to the client,
			// we need to replicate the "Actions Container" and the "bIsRunning" state.
			// First replicate the actions, then replicate StartAction.

			return true;
		}
	}
	return false;
}


bool USActionComponent::StopActionByName(AActor* Instigator, FName ActionName)
{
	for (USAction* Action : Actions)
	{
		if (Action && Action->ActionName == ActionName)
		{
			if (Action->IsRunning())
			{
				if (!GetOwner()->HasAuthority())
				{
					ServerStopActionByName(Instigator, ActionName);
				}

				Action->StopAction(Instigator);
				return true;
			}
		}
	}
	return false;
}

void USActionComponent::ServerStartActionByName_Implementation(AActor* Instigator, FName ActionName)
{
	StartActionByName(Instigator, ActionName);
}

void USActionComponent::ServerStopActionByName_Implementation(AActor* Instigator, FName ActionName)
{
	StopActionByName(Instigator, ActionName);
}


// Here, Channel refers to the replication channel between a UObject subclass on the server and its counterpart on the client.
// Bunch -> network data packet
// RepFlags -> replication configuration flags
bool USActionComponent::ReplicateSubobjects(UActorChannel* Channel, FOutBunch* Bunch, FReplicationFlags* RepFlags)
{
	// Call super first, which returns false initially. Only becomes true if any changes occur later, and the || operator will return true.
	bool WroteSomething = Super::ReplicateSubobjects(Channel, Bunch, RepFlags);
	for (USAction* Action : Actions)
	{
		// Serializes the state of a UObject into the network data packet and sends it to the corresponding client (or receiver)
		WroteSomething |= Channel->ReplicateSubobject(Action, *Bunch, *RepFlags);
		// Logical OR: if either side is true, the result is true.
		// If Channel successfully replicates a change in any Action (from server to client), it returns true.
		// This means that as long as at least one Action successfully syncs, the function returns true (and that Action is replicated).
	}

	return WroteSomething;
}
// It's fine that the return value isn't used elsewhere because Channel->ReplicateSubobject(Action, *Bunch, *RepFlags) already handles replicating the Action
// (synchronizing server changes to the client).
// Client-to-server replication is handled via ServerStartActionByName.


void USActionComponent::GetLifetimeReplicatedProps(TArray<class FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	
	DOREPLIFETIME(USActionComponent, Actions);
}