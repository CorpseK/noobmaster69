Scriptname LAQ_Recruit extends TopicInfo
{Lives After Quests: someone agrees to travel with the player. Runs when the answer ends.
Properties are filled by build_esl.py.}

Quest Property pDialogueFollower Auto
Faction Property CompanionFaction Auto  ; opens our follower commands, for voices without vanilla ones

Function Fragment_0(ObjectReference akSpeakerRef)
	Actor who = akSpeakerRef as Actor
	who.AddToFaction(CompanionFaction)
	; Townspeople flee from fights and help nobody, which makes for a useless follower.
	If who.GetBaseActorValue("Confidence") < 3.0
		who.SetActorValue("Confidence", 3.0)
	EndIf
	If who.GetBaseActorValue("Assistance") < 2.0
		who.SetActorValue("Assistance", 2.0)
	EndIf
	(pDialogueFollower as DialogueFollowerScript).SetFollower(who)
EndFunction
