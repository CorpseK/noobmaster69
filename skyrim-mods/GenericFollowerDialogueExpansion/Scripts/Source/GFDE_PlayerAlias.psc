Scriptname GFDE_PlayerAlias extends ReferenceAlias
{Generic Follower Dialogue Expansion: followers with a vanilla female voice comment on places,
weather, Survival Mode needs, bosses and finished quests.
Needs SKSE and powerofthree's Papyrus Extender. All properties are filled by build_esl.py.}

; ---------------------------------------------------------------- filled by the builder
Topic[] Property Topics Auto              ; one topic per context, index = topic number
VoiceType[] Property Voices Auto          ; voice types that have lines

Location[] Property PlaceLocs Auto        ; temples, special places, cities, towns (most specific first)
Int[] Property PlaceTopic Auto
Keyword[] Property TypeKeywords Auto      ; LocType* keywords of dungeon types
Int[] Property TypeTopic Auto
Location[] Property HoldLocs Auto
Int[] Property HoldTopic Auto

LocationRefType Property BossRefType Auto
Int Property BossStartTopic = -1 Auto
Int Property BossDefeatedTopic = -1 Auto

Int Property RainTopic = -1 Auto
Int Property SnowTopic = -1 Auto
Int Property ClearTopic = -1 Auto
Int Property NightTopic = -1 Auto
Int Property DawnTopic = -1 Auto

Int Property ColdTopic = -1 Auto
Int Property WarmTopic = -1 Auto
Int Property HungryTopic = -1 Auto
Int Property TiredTopic = -1 Auto

Quest[] Property Quests Auto              ; None for DLC quests (see QuestExtra 5-7)
Int[] Property QuestStage Auto
Int[] Property QuestTopic Auto
Int[] Property QuestExtra Auto            ; 0 none, 1 Erandur alive, 2 Erandur dead, 3 player Imperial,
                                          ; 4 player Stormcloak, 5 Dawnguard side, 6 Volkihar side, 7 Dragonborn
Faction Property CWImperialFaction Auto
Faction Property CWSonsFaction Auto
Actor Property ErandurRef Auto

; ---------------------------------------------------------------- tuning
Int Property ChangesBetweenComments = 3 Auto   ; location changes needed between place comments
Float Property CooldownDays = 3.0 Auto         ; a context is not commented again for this many game days
Float Property MinGapDays = 0.0417 Auto        ; at least 1 game hour between any two comments
Float Property MaxDistance = 2000.0 Auto       ; follower must be this close to the player

; ---------------------------------------------------------------- state
Actor PlayerRef
Float[] LastSaid
Bool[] QuestSeen
Bool Ready
Int Changes = 99
Float LastAny
Location CurLoc
Bool InBossLoc
Bool BossFightSaid
Int BossAlive
Int LastWeather = -2
Bool WasCold

String Property SurvivalFile = "ccQDRSSE001-SurvivalMode.esl" AutoReadOnly

Event OnInit()
	Setup()
EndEvent

Event OnPlayerLoadGame()
	Setup()
EndEvent

Function Setup()
	PlayerRef = Game.GetPlayer()
	If LastSaid.Length == 0
		LastSaid = new Float[128]
		QuestSeen = new Bool[64]
	EndIf
	If !Ready
		Ready = True
		MarkDoneQuests()    ; quests finished before the mod was installed stay silent
	EndIf
	CurLoc = PlayerRef.GetCurrentLocation()
	StartBossWatch(CurLoc)
	UnregisterForUpdateGameTime()
	RegisterForSingleUpdateGameTime(0.5)
EndFunction

; ================================================================ places
Event OnLocationChange(Location akOldLoc, Location akNewLoc)
	CurLoc = akNewLoc
	Changes += 1
	StartBossWatch(akNewLoc)
	If CheckQuests()
		Return
	EndIf
	If Changes < ChangesBetweenComments || !akNewLoc
		Return
	EndIf
	Int t = PickPlaceTopic(akOldLoc, akNewLoc)
	If t < 0
		Return
	EndIf
	; followers arrive a moment after the player: wait for the loading screen and for them (about 10 s at most)
	Int tries = 0
	Utility.Wait(2.0)
	While tries < 8 && CurLoc == akNewLoc
		If TrySay(t, False, False)
			Changes = 0
			Return
		EndIf
		tries += 1
		Utility.Wait(1.0)
	EndWhile
EndEvent

Int Function PickPlaceTopic(Location akOld, Location akNew)
	Int i = 0
	While i < PlaceLocs.Length
		If InLoc(akNew, PlaceLocs[i]) && !InLoc(akOld, PlaceLocs[i]) && IsReady(PlaceTopic[i])
			Return PlaceTopic[i]
		EndIf
		i += 1
	EndWhile
	i = 0
	While i < TypeKeywords.Length
		If akNew.HasKeyword(TypeKeywords[i]) && IsReady(TypeTopic[i])
			If !akOld || !akOld.HasKeyword(TypeKeywords[i])
				Return TypeTopic[i]
			EndIf
		EndIf
		i += 1
	EndWhile
	Int h = HoldOf(akNew)
	If h >= 0 && h != HoldOf(akOld) && IsReady(HoldTopic[h])
		Return HoldTopic[h]
	EndIf
	Return -1
EndFunction

Bool Function InLoc(Location akLoc, Location akParent)
	Return akLoc && akParent && (akLoc == akParent || akLoc.IsChild(akParent))
EndFunction

Int Function HoldOf(Location akLoc)
	Int i = 0
	While i < HoldLocs.Length
		If InLoc(akLoc, HoldLocs[i])
			Return i
		EndIf
		i += 1
	EndWhile
	Return -1
EndFunction

; ================================================================ bosses
Function StartBossWatch(Location akLoc)
	InBossLoc = False
	BossFightSaid = False
	BossAlive = 0
	If akLoc && BossRefType && BossStartTopic >= 0
		BossAlive = akLoc.GetRefTypeAliveCount(BossRefType)
		If BossAlive > 0
			InBossLoc = True
			RegisterForSingleUpdate(2.0)
		EndIf
	EndIf
EndFunction

Event OnUpdate()
	If !InBossLoc || !CurLoc
		Return
	EndIf
	Int alive = CurLoc.GetRefTypeAliveCount(BossRefType)
	If alive == 0
		InBossLoc = False
		TrySay(BossDefeatedTopic, True, True)
		Return
	EndIf
	If !BossFightSaid && FightingBoss()
		BossFightSaid = True
		TrySay(BossStartTopic, True, True)
	EndIf
	RegisterForSingleUpdate(2.0)
EndEvent

Bool Function FightingBoss()
	Actor[] fol = PO3_SKSEFunctions.GetPlayerFollowers()
	Int i = 0
	While i < fol.Length
		Actor target = fol[i].GetCombatTarget()
		If target && target.HasRefType(BossRefType)
			Return True
		EndIf
		i += 1
	EndWhile
	Return False
EndFunction

; ================================================================ weather, time, survival, quests
Event OnUpdateGameTime()
	If !CheckQuests()
		If !CheckSurvival()
			CheckSky()
		EndIf
	EndIf
	RegisterForSingleUpdateGameTime(0.5)
EndEvent

Bool Function CheckSky()
	If PlayerRef.IsInInterior() || PlayerRef.IsInCombat()
		Return False
	EndIf
	Weather w = Weather.GetCurrentWeather()
	Int c = -1
	If w
		c = w.GetClassification()    ; 0 pleasant, 1 cloudy, 2 rainy, 3 snow
	EndIf
	If c != LastWeather
		Int prev = LastWeather
		LastWeather = c
		Int t = -1
		If prev == -2
			t = -1                   ; first check after loading: just remember the weather
		ElseIf c == 2
			t = RainTopic
		ElseIf c == 3
			t = SnowTopic
		ElseIf c == 0 && (prev == 2 || prev == 3)
			t = ClearTopic
		EndIf
		If t >= 0 && TrySay(t, False, False)
			Return True
		EndIf
	EndIf
	Float now = Utility.GetCurrentGameTime()
	Float hour = (now - Math.Floor(now)) * 24.0
	If hour >= 21.0 || hour < 3.0
		Return TrySay(NightTopic, False, False)
	ElseIf hour >= 5.0 && hour < 7.0
		Return TrySay(DawnTopic, False, False)
	EndIf
	Return False
EndFunction

Bool Function CheckSurvival()
	If Game.GetModByName(SurvivalFile) == 255
		Return False
	EndIf
	GlobalVariable enabled = Game.GetFormFromFile(0x826, SurvivalFile) as GlobalVariable
	If !enabled || enabled.GetValue() < 1.0
		Return False
	EndIf
	Bool cold = HasSurv(0x86D, 0x870, 0x871)                 ; ColdStage3-5
	Bool chilly = cold || HasSurv(0x891, 0, 0)               ; ColdStage2
	If cold && TrySay(ColdTopic, False, False)
		WasCold = True
		Return True
	EndIf
	If chilly
		WasCold = True
	ElseIf WasCold
		WasCold = False
		If TrySay(WarmTopic, False, False)
			Return True
		EndIf
	EndIf
	If HasSurv(0x881, 0x886, 0x885) && TrySay(HungryTopic, False, False)    ; HungerStage3-5
		Return True
	EndIf
	If (HasSurv(0x87A, 0x87B, 0x87D) || HasSurv(0x90F, 0x90C, 0x90D)) && TrySay(TiredTopic, False, False)    ; ExhaustionStage3-5
		Return True
	EndIf
	Return False
EndFunction

Bool Function HasSurv(Int a, Int b, Int c)
	Int[] ids = new Int[3]
	ids[0] = a
	ids[1] = b
	ids[2] = c
	Int i = 0
	While i < 3
		If ids[i]
			Spell s = Game.GetFormFromFile(ids[i], SurvivalFile) as Spell
			If s && PlayerRef.HasSpell(s)
				Return True
			EndIf
		EndIf
		i += 1
	EndWhile
	Return False
EndFunction

Quest Function GetQuest(Int i)
	Int x = QuestExtra[i]
	If x == 5 || x == 6
		Return Game.GetFormFromFile(0x7C25, "Dawnguard.esm") as Quest      ; DLC1VQ08 Kindred Judgment
	ElseIf x == 7
		Return Game.GetFormFromFile(0x179D7, "Dragonborn.esm") as Quest    ; DLC2MQ06 At the Summit of Apocrypha
	EndIf
	Return Quests[i]
EndFunction

Bool Function ExtraOK(Int x)
	If x == 1
		Return ErandurRef && !ErandurRef.IsDead()
	ElseIf x == 2
		Return ErandurRef && ErandurRef.IsDead()
	ElseIf x == 3
		Return PlayerRef.IsInFaction(CWImperialFaction)
	ElseIf x == 4
		Return PlayerRef.IsInFaction(CWSonsFaction)
	ElseIf x == 5 || x == 6
		Faction dg = Game.GetFormFromFile(0x14217, "Dawnguard.esm") as Faction    ; DLC1DawnguardFaction
		Bool inDg = dg && PlayerRef.IsInFaction(dg)
		Return (x == 5) == inDg
	EndIf
	Return True
EndFunction

Function MarkDoneQuests()
	Int i = 0
	While i < QuestStage.Length
		Quest q = GetQuest(i)
		If q && q.IsStageDone(QuestStage[i])
			QuestSeen[i] = True
		EndIf
		i += 1
	EndWhile
EndFunction

Bool Function CheckQuests()
	Bool said = False
	Int i = 0
	While i < QuestStage.Length
		If !QuestSeen[i]
			Quest q = GetQuest(i)
			If q && q.IsStageDone(QuestStage[i])
				If ExtraOK(QuestExtra[i])
					MarkQuestGroup(q)          ; one comment per quest, whichever ending it had
					If !said
						said = TrySay(QuestTopic[i], False, True)
					EndIf
				Else
					QuestSeen[i] = True
				EndIf
			EndIf
		EndIf
		i += 1
	EndWhile
	Return said
EndFunction

Function MarkQuestGroup(Quest akQuest)
	Int i = 0
	While i < QuestStage.Length
		If GetQuest(i) == akQuest
			QuestSeen[i] = True
		EndIf
		i += 1
	EndWhile
EndFunction

; ================================================================ speaking
Bool Function IsReady(Int t)
	If t < 0
		Return False
	EndIf
	Float now = Utility.GetCurrentGameTime()
	Return LastSaid[t] == 0.0 || now - LastSaid[t] >= CooldownDays
EndFunction

Bool Function TrySay(Int t, Bool abCombatOK, Bool abUrgent)
	If t < 0 || t >= Topics.Length
		Return False
	EndIf
	Float now = Utility.GetCurrentGameTime()
	If !abUrgent
		If !IsReady(t) || (LastAny > 0.0 && now - LastAny < MinGapDays)
			Return False
		EndIf
	EndIf
	If UI.IsMenuOpen("Dialogue Menu") || (!abCombatOK && PlayerRef.IsInCombat())
		Return False
	EndIf
	Actor speaker = PickSpeaker(abCombatOK)
	If !speaker
		Return False
	EndIf
	speaker.Say(Topics[t])
	LastSaid[t] = now
	LastAny = now
	Return True
EndFunction

Actor Function PickSpeaker(Bool abCombatOK)
	Actor[] fol = PO3_SKSEFunctions.GetPlayerFollowers()
	Actor[] ok = new Actor[16]
	Int n = 0
	Int i = 0
	While i < fol.Length && n < 16
		Actor a = fol[i]
		If a && !a.IsDead() && a.Is3DLoaded() && !a.IsInDialogueWithPlayer() && a.GetDistance(PlayerRef) <= MaxDistance
			If (abCombatOK || !a.IsInCombat()) && Voices.Find(a.GetLeveledActorBase().GetVoiceType()) >= 0
				ok[n] = a
				n += 1
			EndIf
		EndIf
		i += 1
	EndWhile
	If n == 0
		Return None
	EndIf
	Return ok[Utility.RandomInt(0, n - 1)]
EndFunction
