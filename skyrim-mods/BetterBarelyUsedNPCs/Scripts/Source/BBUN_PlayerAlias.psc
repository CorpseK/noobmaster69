Scriptname BBUN_PlayerAlias extends ReferenceAlias
{Better Barely Used NPCs: once a quest has thrown away one of its people, bring her back at an inn:
Eisa in Morthal, where the game last sees her, and Salma at the Nightgate Inn. The player is not told.
She is spawned from her original, unedited NPC record, so any replacer applies to her.
Runs only after a location change or a load, and stops doing anything once everyone is settled.
Properties are filled by build_esl.py.}

Quest Property FrostmereQuest Auto      ; dunFrostmereCryptQST, "The Pale Lady"
ActorBase Property EisaBase Auto
ReferenceAlias Property EisaAlias Auto
ObjectReference Property EisaMarker Auto ; Moorside Inn

Quest Property IronbindQuest Auto       ; dunIronbindQST, "Coming of Age"
ActorBase Property SalmaBase Auto
ReferenceAlias Property SalmaAlias Auto
ObjectReference Property SalmaMarker Auto ; Nightgate Inn
Faction Property SalmaBedFaction Auto

Faction Property PotentialFollowerFaction Auto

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
		If Settle(EisaBase, EisaAlias, EisaMarker, None)
			EisaState = 1
		EndIf
	EndIf
EndFunction

Function CheckSalma()
	; Stage 80: Warlord Gathrik is dead. The quest only stops after Beem-Ja has died and the
	; player has left the barrow, and at that moment the game deletes her.
	If SalmaBase.GetDeadCount() > 0
		SalmaState = 2
	ElseIf IronbindQuest.GetStageDone(80) && !IronbindQuest.IsRunning()
		If Settle(SalmaBase, SalmaAlias, SalmaMarker, SalmaBedFaction)
			SalmaState = 1
		EndIf
	EndIf
EndFunction

Bool Function Settle(ActorBase akBase, ReferenceAlias akAlias, ObjectReference akMarker, Faction akBedFaction)
	; Never let someone appear in front of the player.
	If Game.GetPlayer().GetParentCell() == akMarker.GetParentCell()
		Return False
	EndIf
	Actor who = akMarker.PlaceActorAtMe(akBase)
	If !who
		Return False
	EndIf
	akAlias.ForceRefTo(who)
	; Drop the dungeon factions, which can be hostile to the player or to townspeople.
	who.RemoveFromAllFactions()
	If akBedFaction
		who.AddToFaction(akBedFaction)
	EndIf
	who.AddToFaction(PotentialFollowerFaction)
	who.SetRelationshipRank(Game.GetPlayer(), 3)
	who.EvaluatePackage()
	Return True
EndFunction
