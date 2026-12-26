Scriptname LAQ_Resident extends ReferenceAlias
{Lives After Quests: once a quest is done with one of its people, move that same person to a new home.
Each person has their own small quest; this script sits on its Player alias.
Runs only after a location change or a load, and stops doing anything once the person is settled.
Properties are filled by build_esl.py.}

Quest Property SourceQuest Auto
Int Property DoneStage Auto             ; the stage that ends this person's part in the quest
Actor Property Person Auto              ; the original, unedited actor placed by the game
ReferenceAlias Property PersonAlias Auto
ObjectReference Property HomeMarker Auto
Faction Property BedFaction Auto        ; may be empty: nobody shares a bed there
Faction Property PotentialFollowerFaction Auto
String Property SettledMessage Auto

; 0 = waiting for the quest, 1 = living at the new home, 2 = dead, never comes back
Int Property Status = 0 Auto

Event OnInit()
	RegisterForSingleUpdate(5.0)
EndEvent

Event OnPlayerLoadGame()
	Schedule()
EndEvent

Event OnLocationChange(Location akOldLoc, Location akNewLoc)
	Schedule()
EndEvent

Function Schedule()
	; The delay lets the quest finish its own cleanup first.
	If Status == 0
		RegisterForSingleUpdate(10.0)
	EndIf
EndFunction

Event OnUpdate()
	If Status != 0
		Return
	EndIf
	If Person.IsDead()
		Status = 2
		Return
	EndIf
	If !SourceQuest.GetStageDone(DoneStage)
		Return
	EndIf
	; Never let someone vanish or appear in front of the player, or leave while travelling together.
	If Person.Is3DLoaded() || Person.IsPlayerTeammate()
		Return
	EndIf
	If Game.GetPlayer().GetParentCell() == HomeMarker.GetParentCell()
		Return
	EndIf
	Settle()
EndEvent

Function Settle()
	Status = 1
	PersonAlias.ForceRefTo(Person)
	Person.MoveTo(HomeMarker)
	Person.Enable()
	Person.SetGhost(False)              ; some quests make their people untouchable while they flee
	; Drop the dungeon factions, which can be hostile to the player or to townspeople.
	Person.RemoveFromAllFactions()
	If BedFaction
		Person.AddToFaction(BedFaction)
	EndIf
	Person.AddToFaction(PotentialFollowerFaction)
	Person.SetRelationshipRank(Game.GetPlayer(), 3)
	; Prisoners are set to flee and to help nobody, which makes for a useless follower.
	If Person.GetBaseActorValue("Confidence") < 3.0
		Person.SetActorValue("Confidence", 3.0)
	EndIf
	If Person.GetBaseActorValue("Assistance") < 2.0
		Person.SetActorValue("Assistance", 2.0)
	EndIf
	Person.EvaluatePackage()
	Debug.Notification(SettledMessage)
EndFunction
