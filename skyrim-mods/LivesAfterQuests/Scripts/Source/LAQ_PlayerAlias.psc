Scriptname LAQ_PlayerAlias extends ReferenceAlias
{Lives After Quests: once a quest has thrown away one of its people, bring her back at the Nightgate Inn.
She is spawned from her original, unedited NPC record, so any replacer applies to her.
Runs only after a location change or a load, and stops doing anything once everyone is settled.
Properties are filled by build_esl.py.}

Quest Property FrostmereQuest Auto      ; dunFrostmereCryptQST, "The Pale Lady"
ActorBase Property EisaBase Auto
ReferenceAlias Property EisaAlias Auto

Quest Property IronbindQuest Auto       ; dunIronbindQST, "Coming of Age"
ActorBase Property SalmaBase Auto
ReferenceAlias Property SalmaAlias Auto

ObjectReference Property InnMarker Auto
Cell Property InnCell Auto
Faction Property PotentialFollowerFaction Auto
Faction Property InnBedFaction Auto

; 0 = waiting for the quest, 1 = living at the inn, 2 = dead or an enemy, never comes back
Int Property EisaState = 0 Auto
Int Property SalmaState = 0 Auto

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
	; The delay lets the quests finish their own cleanup first.
	If EisaState == 0 || SalmaState == 0
		RegisterForSingleUpdate(10.0)
	EndIf
EndFunction

Event OnUpdate()
	; Never let someone appear in front of the player.
	If Game.GetPlayer().GetParentCell() == InnCell
		Return
	EndIf
	If EisaState == 0
		CheckEisa()
	EndIf
	If SalmaState == 0
		CheckSalma()
	EndIf
EndEvent

Function CheckEisa()
	; Stage 19: she turned on the player. Stage 16: they parted in peace. Stage 100: quest over.
	; The game deletes her at stage 20, when the player walks into the crypt.
	If FrostmereQuest.GetStageDone(19) || EisaBase.GetDeadCount() > 0
		EisaState = 2
	ElseIf FrostmereQuest.GetStageDone(16) && FrostmereQuest.GetStageDone(100)
		If Settle(EisaBase, EisaAlias)
			EisaState = 1
			Debug.Notification("Eisa Blackthorn has taken a room at the Nightgate Inn.")
		EndIf
	EndIf
EndFunction

Function CheckSalma()
	; Stage 80: Warlord Gathrik is dead. The quest only stops after Beem-Ja has died and the
	; player has left the barrow, and at that moment the game deletes her.
	If SalmaBase.GetDeadCount() > 0
		SalmaState = 2
	ElseIf IronbindQuest.GetStageDone(80) && !IronbindQuest.IsRunning()
		If Settle(SalmaBase, SalmaAlias)
			SalmaState = 1
			Debug.Notification("Salma has taken a room at the Nightgate Inn.")
		EndIf
	EndIf
EndFunction

Bool Function Settle(ActorBase akBase, ReferenceAlias akAlias)
	Actor who = InnMarker.PlaceActorAtMe(akBase)
	If !who
		Return False
	EndIf
	akAlias.ForceRefTo(who)
	; Drop the dungeon factions, which can be hostile to the player or to townspeople.
	who.RemoveFromAllFactions()
	who.AddToFaction(InnBedFaction)
	who.AddToFaction(PotentialFollowerFaction)
	who.SetRelationshipRank(Game.GetPlayer(), 3)
	who.EvaluatePackage()
	Return True
EndFunction
