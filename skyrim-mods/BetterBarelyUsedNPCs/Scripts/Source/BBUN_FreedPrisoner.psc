Scriptname BBUN_FreedPrisoner extends ReferenceAlias
{Better Barely Used NPCs: Niyya. Once the player has freed her, she runs for the way out. The moment she is through
the door she is taken to Windhelm, instead of running on to Raven Rock, where she often dies on the way.
She has no quest stage for this, only a global variable, and she is not a persistent reference, so a second
alias has to find her. Polls only inside the prison, or while she is freed and not yet gone.
Properties are filled by build_esl.py.}

GlobalVariable Property Greeted Auto        ; 1 once she has thanked the player
Quest Property SourceQuest Auto
Int Property OverStage Auto                 ; from here on the game no longer lets her thank anyone
ObjectReference Property CellDoor Auto
Location Property Prison Auto

ReferenceAlias Property Finder Auto         ; finds the original, unedited actor placed by the game
ReferenceAlias Property PersonAlias Auto    ; gives her the new home once she is there
ObjectReference Property HomeMarker Auto
Faction Property BedFaction Auto
Faction Property PotentialFollowerFaction Auto

; 0 = waiting, 1 = living at the new home, 2 = dead, never comes back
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
	If Status == 0
		RegisterForSingleUpdate(5.0)
	EndIf
EndFunction

Event OnUpdate()
	If Status != 0
		Return
	EndIf
	Actor person = Finder.GetActorReference()
	If !person
		Return
	EndIf
	If person.IsDead()
		Status = 2
		Return
	EndIf
	Bool freed = IsFreed()
	If freed && CanLeave(person)
		Settle(person)
	ElseIf freed
		RegisterForSingleUpdate(1.0)       ; short, to catch her right behind the door
	ElseIf Game.GetPlayer().IsInLocation(Prison)
		RegisterForSingleUpdate(3.0)
	EndIf
EndEvent

Bool Function IsFreed()
	If Greeted.GetValue() == 1.0
		Return True
	EndIf
	; Freed only after the quest was over: she never speaks up, and would stay in the open cell forever.
	Return SourceQuest.GetStageDone(OverStage) && CellDoor && !CellDoor.IsLocked()
EndFunction

Bool Function CanLeave(Actor akPerson)
	Actor player = Game.GetPlayer()
	If akPerson.IsPlayerTeammate() || player.GetParentCell() == HomeMarker.GetParentCell()
		Return False
	EndIf
	; Not loaded: she went through a door, or the player did and left her behind.
	If !akPerson.Is3DLoaded()
		Return True
	EndIf
	; Inside the tower she keeps running. Outside, the player came out right behind her: wait until nobody is looking.
	Return !akPerson.IsInInterior() && !akPerson.IsInDialogueWithPlayer() && akPerson.GetDistance(player) > 600.0 && !player.HasLOS(akPerson)
EndFunction

Function Settle(Actor akPerson)
	Status = 1
	PersonAlias.ForceRefTo(akPerson)
	akPerson.StopCombat()
	akPerson.MoveTo(HomeMarker)
	akPerson.RemoveFromAllFactions()
	akPerson.AddToFaction(BedFaction)
	akPerson.AddToFaction(PotentialFollowerFaction)
	akPerson.SetRelationshipRank(Game.GetPlayer(), 3)
	; Prisoners are set to flee and to help nobody, which makes for a useless follower.
	If akPerson.GetBaseActorValue("Confidence") < 3.0
		akPerson.SetActorValue("Confidence", 3.0)
	EndIf
	If akPerson.GetBaseActorValue("Assistance") < 2.0
		akPerson.SetActorValue("Assistance", 2.0)
	EndIf
	akPerson.EvaluatePackage()
EndFunction
