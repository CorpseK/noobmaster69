// FollowerOutfitUnlock
//
// Makes a follower's default-outfit items behave like normal inventory items:
//   1. "Release": strip the ExtraOutfitItem marker from a teammate's items, so they show up in
//      the trade menu and can be taken / swapped, and clear the NPC's default/sleep outfit in
//      memory so the engine has nothing to re-add.
//   2. When you give a teammate an armor/weapon with the same base form as one they are wearing,
//      equip the exact copy you gave (enchanted / tempered) instead of ignoring it.
//   3. Remember the armor a released follower wears and put it back on after dismissal.
//
// Released actors and remembered sets are kept in the SKSE co-save.
// No hard-coded Address Library IDs: only CommonLib APIs and the PlayerCharacter vtable
// (Update, slot 0xAD), so runtime support comes from CommonLib (SE, AE 1.6 and 1.7).

#include "RE/Skyrim.h"
#include "SKSE/SKSE.h"

// Windows headers define GetObject -> GetObjectA, which breaks InventoryEntryData::GetObject().
#undef GetObject

#include <algorithm>
#include <cctype>
#include <chrono>
#include <format>
#include <functional>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

using namespace std::literals;

namespace
{
	namespace logger = SKSE::log;

	constexpr std::uint32_t kSerializationID = 'FOUL';
	constexpr std::uint32_t kRecordReleased = 'RLSD';
	constexpr std::uint32_t kRecordWorn = 'WORN';
	constexpr std::uint32_t kRecordParked = 'PRK2';  // actor -> outfit it was parked with
	constexpr std::uint32_t kRecordVersion = 1;
	constexpr RE::FormID    kPlayerID = 0x14;

	// actor FormID -> outfit FormID that was released for that actor
	std::unordered_map<RE::FormID, RE::FormID> g_released;
	// actor FormID -> armor base FormIDs the actor wore while following the player.
	// Non-teammate NPCs only wear outfit items, so once a released follower is dismissed the
	// engine strips them; we put this set back on.
	std::unordered_map<RE::FormID, std::vector<RE::FormID>> g_worn;
	std::recursive_mutex                                     g_lock;

	bool IsReleased(RE::FormID a_actorID)
	{
		std::scoped_lock lock(g_lock);
		return g_released.contains(a_actorID);
	}

	// ---- Main-thread work queue -------------------------------------------------------------
	// SKSE's AddTask can run on worker threads (seen in the log), and equip events arrive from
	// AI job threads. Everything that touches inventories goes through this queue instead, which
	// is drained from PlayerCharacter::Update on the game's main thread.

	std::mutex                         g_queueLock;
	std::vector<std::function<void()>> g_queue;

	void QueueMain(std::function<void()> a_fn)
	{
		std::scoped_lock lock(g_queueLock);
		g_queue.push_back(std::move(a_fn));
	}

	// Teammate equip changes are snapshotted only after they have been quiet for a moment, so a
	// mod that equips and immediately unequips something does not flip the remembered set.
	std::unordered_map<RE::FormID, std::chrono::steady_clock::time_point> g_pendingSnapshots;  // main thread only
	constexpr auto                                                        kSnapshotSettle = std::chrono::milliseconds(1500);

	void MarkSnapshotPending(RE::FormID a_actorID)
	{
		g_pendingSnapshots[a_actorID] = std::chrono::steady_clock::now();
	}

	// Dismissed followers: the engine often strips several pieces in one go (each one fires an
	// unequip event) right around a 3D load. Collect those triggers per actor and re-dress once,
	// after they have been quiet for a moment.
	struct PendingRedress
	{
		std::chrono::steady_clock::time_point last;
		bool                                  loaded{ false };
		std::vector<RE::FormID>               unequipped;
	};
	std::unordered_map<RE::FormID, PendingRedress> g_pendingRedress;  // main thread only
	constexpr auto                                 kRedressSettle = std::chrono::milliseconds(250);
	// Crowded cells: dress a few actors per frame instead of everyone in one frame.
	constexpr std::size_t kRedressPerFrame = 2;

	// After a re-dress, check a moment later that it actually took (the game can drop a queued
	// equip, or keep the item flagged as worn without showing it).
	struct PendingVerify
	{
		std::chrono::steady_clock::time_point due;
		int                                   attempt{ 0 };
	};
	std::unordered_map<RE::FormID, PendingVerify> g_pendingVerify;  // main thread only
	constexpr auto                                kVerifyDelay = std::chrono::milliseconds(2000);
	constexpr int                                 kMaxVerifyRetries = 3;

	void ScheduleVerify(RE::FormID a_actorID, int a_attempt)
	{
		g_pendingVerify[a_actorID] = { std::chrono::steady_clock::now() + kVerifyDelay, a_attempt };
	}

	// Other outfit managers (SPID 7's outfit manager) can undress an NPC without any equip event.
	// A slow round-robin sweep checks one loaded released non-follower every half second.
	constexpr auto          kSweepInterval = std::chrono::milliseconds(500);
	std::vector<RE::FormID> g_sweepList;  // main thread only
	std::size_t             g_sweepIndex = 0;

	// a_unequipped: base form the game took off, or 0 for "3D loaded".
	void MarkRedressPending(RE::FormID a_actorID, RE::FormID a_unequipped)
	{
		auto& pending = g_pendingRedress[a_actorID];
		pending.last = std::chrono::steady_clock::now();
		if (a_unequipped == 0) {
			pending.loaded = true;
		} else if (std::ranges::find(pending.unequipped, a_unequipped) == pending.unequipped.end()) {
			pending.unequipped.push_back(a_unequipped);
		}
	}

	// Only pieces of the remembered set matter; weapons, rings etc. the game swaps are ignored.
	bool IsRemembered(RE::FormID a_actorID, RE::FormID a_baseID)
	{
		std::scoped_lock lock(g_lock);
		const auto       it = g_worn.find(a_actorID);
		return it != g_worn.end() && std::ranges::find(it->second, a_baseID) != it->second.end();
	}

	void SnapshotWorn(RE::Actor* a_actor);

	// ---- Log helpers ------------------------------------------------------------------------

	std::string Describe(const RE::TESForm* a_form)
	{
		if (!a_form) {
			return "<none>";
		}
		const char* name = a_form->GetName();
		return std::format("{} [{:08X}]", (name && *name) ? name : "?", a_form->GetFormID());
	}

	std::string Describe(RE::Actor* a_actor)
	{
		if (!a_actor) {
			return "<none>";
		}
		const char* name = a_actor->GetDisplayFullName();
		return std::format("{} [{:08X}]", (name && *name) ? name : "?", a_actor->GetFormID());
	}

	std::string DescribeList(const std::vector<RE::FormID>& a_ids)
	{
		std::string out;
		for (const auto id : a_ids) {
			if (!out.empty()) {
				out += ", ";
			}
			out += Describe(RE::TESForm::LookupByID(id));
		}
		return out.empty() ? "<nothing>" : out;
	}

	void NoteLeftParty(RE::FormID a_actorID);

	// Log when a released actor joins or leaves the player's party.
	std::unordered_map<RE::FormID, bool> g_wasTeammate;

	void NoteTeammateState(RE::Actor* a_actor, std::string_view a_context)
	{
		const bool teammate = a_actor->IsPlayerTeammate();
		bool       changed = false;
		bool       known = false;
		{
			std::scoped_lock lock(g_lock);
			const auto       it = g_wasTeammate.find(a_actor->GetFormID());
			known = it != g_wasTeammate.end();
			changed = known && it->second != teammate;
			g_wasTeammate[a_actor->GetFormID()] = teammate;
		}
		if (changed) {
			logger::info("{} {} the party (noticed on {})", Describe(a_actor), teammate ? "joined" : "left", a_context);
		}
		if (!teammate && (changed || !known)) {
			NoteLeftParty(a_actor->GetFormID());  // the engine strips non-outfit gear on dismissal
		}
	}

	// ---- 1. Release -------------------------------------------------------------------------

	// Original outfits of NPC bases we cleared at runtime (restored on revert / loading another save).
	// The engine re-adds outfit items whenever an actor is "missing" them, so stripping the marker
	// alone just makes it hand out a fresh set. Clearing the base's outfit (in memory only, never
	// written to the save) leaves it nothing to re-add.
	struct OriginalOutfits
	{
		RE::BGSOutfit* defaultOutfit;
		RE::BGSOutfit* sleepOutfit;
	};
	std::unordered_map<RE::TESNPC*, OriginalOutfits> g_originals;

	RE::BGSOutfit* GetOriginalDefaultOutfit(RE::TESNPC* a_npc)
	{
		std::scoped_lock lock(g_lock);
		const auto       it = g_originals.find(a_npc);
		return it != g_originals.end() ? it->second.defaultOutfit : a_npc->defaultOutfit;
	}

	void SuppressOutfit(RE::TESNPC* a_npc)
	{
		std::scoped_lock lock(g_lock);
		if (!g_originals.contains(a_npc)) {
			g_originals.emplace(a_npc, OriginalOutfits{ a_npc->defaultOutfit, a_npc->sleepOutfit });
		}
		a_npc->defaultOutfit = nullptr;
		a_npc->sleepOutfit = nullptr;
	}

	void RestoreOriginalOutfits()
	{
		std::scoped_lock lock(g_lock);
		for (const auto& [npc, original] : g_originals) {
			npc->defaultOutfit = original.defaultOutfit;
			npc->sleepOutfit = original.sleepOutfit;
		}
		g_originals.clear();
	}

	// Record the original outfits without clearing them (parked actors keep their default outfit).
	void RememberOriginalOutfits(RE::TESNPC* a_npc)
	{
		std::scoped_lock lock(g_lock);
		if (!g_originals.contains(a_npc)) {
			g_originals.emplace(a_npc, OriginalOutfits{ a_npc->defaultOutfit, a_npc->sleepOutfit });
		}
	}

	// ---- Parking ----------------------------------------------------------------------------
	// A dismissed released follower who still wears exactly their original outfit is "parked":
	// the outfit goes back on the NPC base (in memory) and the worn copies get the outfit marker
	// again. The engine then dresses them itself while the cell loads, like any other NPC,
	// instead of stripping them and us equipping everything again after the load screen (that
	// re-dress rebuilds each NPC's 3D, about 0.4s per NPC, and lagged crowded player homes).
	// Rejoining the party releases them again (markers off, outfit cleared).
	std::unordered_map<RE::FormID, RE::FormID> g_parked;  // actor -> outfit; under g_lock, in the co-save
	std::unordered_set<RE::FormID> g_parkFailed;  // main thread only; engine did not accept, do not retry this session

	bool IsParked(RE::FormID a_actorID)
	{
		std::scoped_lock lock(g_lock);
		return g_parked.contains(a_actorID);
	}

	void Unpark(RE::FormID a_actorID)
	{
		std::scoped_lock lock(g_lock);
		g_parked.erase(a_actorID);
	}

	// ---- Remember / restore what a released follower wears ---------------------------------

	bool IsWornList(const RE::ExtraDataList* a_xList)
	{
		return a_xList && (a_xList->HasType(RE::ExtraDataType::kWorn) || a_xList->HasType(RE::ExtraDataType::kWornLeft));
	}

	RE::InventoryEntryData* FindEntry(RE::Actor* a_actor, RE::TESBoundObject* a_object)
	{
		const auto changes = a_actor->GetInventoryChanges();
		if (!changes || !changes->entryList) {
			return nullptr;
		}
		for (const auto entry : *changes->entryList) {
			if (entry && entry->GetObject() == a_object) {
				return entry;
			}
		}
		return nullptr;
	}

	void SnapshotWorn(RE::Actor* a_actor)
	{
		std::vector<RE::FormID> bases;
		if (const auto changes = a_actor->GetInventoryChanges(); changes && changes->entryList) {
			for (const auto entry : *changes->entryList) {
				const auto object = entry ? entry->GetObject() : nullptr;
				if (!object || !object->IsArmor() || !entry->extraLists) {
					continue;
				}
				for (const auto xList : *entry->extraLists) {
					if (IsWornList(xList)) {
						bases.push_back(object->GetFormID());
						break;
					}
				}
			}
		}
		if (bases.empty()) {
			return;  // never replace a remembered set with "nothing" (e.g. mid-unequip)
		}
		std::ranges::sort(bases);
		bool changed = false;
		{
			std::scoped_lock lock(g_lock);
			auto&            slot = g_worn[a_actor->GetFormID()];
			changed = slot != bases;
			slot = bases;
		}
		if (changed) {
			logger::info("Remembered outfit for {}: {}", Describe(a_actor), DescribeList(bases));
		}
	}

	std::vector<RE::FormID> GetRemembered(RE::FormID a_actorID)
	{
		std::scoped_lock lock(g_lock);
		const auto       it = g_worn.find(a_actorID);
		return it != g_worn.end() ? it->second : std::vector<RE::FormID>{};
	}

	bool IsWornByInventory(RE::Actor* a_actor, RE::TESBoundObject* a_object)
	{
		const auto entry = FindEntry(a_actor, a_object);
		if (!entry || !entry->extraLists) {
			return false;
		}
		for (const auto xList : *entry->extraLists) {
			if (IsWornList(xList)) {
				return true;
			}
		}
		return false;
	}

	// ---- Mods that undress NPCs on purpose -------------------------------------------------
	// e.g. the Skystone Castle pool: a trigger casts LA_NakedSpell, whose effect LA_SS_NakedEffect
	// takes the clothes off and puts them back when the NPC leaves. While such an effect is active
	// we leave the NPC alone; when it ends we check they got dressed again.

	RE::FormID g_skystoneNakedEffect = 0;  // set on kDataLoaded, 0 if Skystone Castle is not loaded

	// Words that mark an undress / bathing effect. A name is split into words (letters and digits;
	// camelCase EditorIDs split at capitals too), and a word counts when it starts with one of
	// these, so "Bathing", "NakedEffect", "LA_SS_Nude" match but "Spark" or "Stripe" do not.
	constexpr std::string_view kUndressPrefixes[] = { "naked", "nude", "nudity", "undress", "strip", "bath",
		"swim", "sauna", "onsen", "hotspring", "unclothe", "disrobe" };
	constexpr std::string_view kUndressWords[] = { "spa", "nakd", "nekkid" };

	bool IsUndressWord(std::string_view a_word)
	{
		if (std::ranges::find(kUndressWords, a_word) != std::end(kUndressWords)) {
			return true;
		}
		return std::ranges::any_of(kUndressPrefixes, [&](std::string_view p) {
			return a_word.starts_with(p) && (p != "strip"sv || a_word == "strip"sv || a_word.starts_with("stripp"sv));
		});
	}

	bool HasUndressWord(const char* a_text)
	{
		if (!a_text || !*a_text) {
			return false;
		}
		std::string word;
		auto        flush = [&]() {
            const bool hit = !word.empty() && IsUndressWord(word);
            word.clear();
            return hit;
		};
		char prev = 0;
		for (const char* p = a_text; *p; ++p) {
			const auto c = static_cast<unsigned char>(*p);
			if (!std::isalnum(c)) {
				if (flush()) {
					return true;
				}
			} else {
				if (std::isupper(c) && prev && std::islower(static_cast<unsigned char>(prev)) && flush()) {
					return true;  // camelCase boundary: "LA_NakedSpell" -> la, naked, spell
				}
				word.push_back(static_cast<char>(std::tolower(c)));
			}
			prev = *p;
		}
		return flush();
	}

	// ---- Generic: something in this cell undresses the NPC on purpose -------------------------
	// Many player homes have a bath / pool whose trigger strips NPCs with a script (no effect, no
	// faction). Two signs tell us, without knowing the mod:
	//   a) the NPC gets undressed while standing in a cell they have been loaded in for a while
	//      (not right after a 3D load, a game load, leaving the party or our own re-dress), and the
	//      body piece or 2+ pieces come off at once;
	//   b) our re-dress keeps getting undone (the loop guard in EquipRemembered).
	// Then we leave the NPC alone until they are in another cell. This also stops the
	// undress / re-dress fight that rebuilt their 3D over and over (lag in crowded homes).
	using Clock = std::chrono::steady_clock;

	struct CellHold
	{
		RE::FormID  cell{ 0 };
		std::string why;
	};
	std::unordered_map<RE::FormID, CellHold> g_cellHold;  // main thread only

	std::unordered_map<RE::FormID, Clock::time_point> g_loadedAt;      // actor 3D loaded
	std::unordered_map<RE::FormID, Clock::time_point> g_leftPartyAt;   // dismissed / first seen
	std::unordered_map<RE::FormID, Clock::time_point> g_ownEquipAt;    // our last re-dress
	Clock::time_point                                 g_gameLoadedAt{};  // last save load

	constexpr auto kSettleAfterLoad = std::chrono::seconds(5);
	constexpr auto kOwnEquipGrace = std::chrono::milliseconds(1500);
	constexpr auto kStripWindow = std::chrono::seconds(2);

	struct StripBurst
	{
		Clock::time_point       last;
		bool                    body{ false };
		std::vector<RE::FormID> pieces;
	};
	std::unordered_map<RE::FormID, StripBurst> g_stripBurst;  // main thread only

	bool LongerAgo(const std::unordered_map<RE::FormID, Clock::time_point>& a_map, RE::FormID a_id,
		Clock::duration a_span, Clock::time_point a_now)
	{
		const auto it = a_map.find(a_id);
		return it == a_map.end() || a_now - it->second >= a_span;
	}

	std::string CellName(RE::TESObjectCELL* a_cell)
	{
		if (!a_cell) {
			return "<no cell>";
		}
		const char* name = a_cell->GetFullName();
		return std::format("{} [{:08X}]", (name && *name) ? name : "?", a_cell->GetFormID());
	}

	void HoldInCell(RE::Actor* a_actor, std::string a_why)
	{
		const auto cell = a_actor->GetParentCell();
		if (!cell) {
			return;
		}
		g_cellHold[a_actor->GetFormID()] = { cell->GetFormID(), a_why };
		logger::info("{}: {}; leaving them undressed until they are out of {}", Describe(a_actor), a_why, CellName(cell));
	}

	// Called for every remembered piece a released, non-following, loaded actor loses.
	void NoteLeftParty(RE::FormID a_actorID)
	{
		g_leftPartyAt[a_actorID] = Clock::now();
	}

	void NoteStrip(RE::Actor* a_actor, RE::FormID a_objectID)
	{
		const auto id = a_actor->GetFormID();
		const auto now = Clock::now();
		if (g_cellHold.contains(id) || !a_actor->Is3DLoaded() || now - g_gameLoadedAt < kSettleAfterLoad ||
			!LongerAgo(g_loadedAt, id, kSettleAfterLoad, now) || !LongerAgo(g_leftPartyAt, id, kSettleAfterLoad, now) ||
			!LongerAgo(g_ownEquipAt, id, kOwnEquipGrace, now)) {
			return;  // the engine's own undressing around loads / dismissal: the normal re-dress handles it
		}
		auto& burst = g_stripBurst[id];
		if (now - burst.last > kStripWindow) {
			burst = {};
		}
		burst.last = now;
		if (std::ranges::find(burst.pieces, a_objectID) == burst.pieces.end()) {
			burst.pieces.push_back(a_objectID);
		}
		const auto armor = RE::TESForm::LookupByID<RE::TESObjectARMO>(a_objectID);
		if (armor && armor->HasPartOf(RE::BGSBipedObjectForm::BipedObjectSlot::kBody)) {
			burst.body = true;
		}
		if (burst.body || burst.pieces.size() >= 2) {
			HoldInCell(a_actor, std::format("undressed by another mod while standing here ({})", DescribeList(burst.pieces)));
			g_stripBurst.erase(id);
		}
	}

	bool IsUndressEffect(const RE::EffectSetting* a_effect)
	{
		if (!a_effect) {
			return false;
		}
		if (g_skystoneNakedEffect != 0 && a_effect->GetFormID() == g_skystoneNakedEffect) {
			return true;
		}
		// Generic: other mods' undress / bathing effects usually say so in their name or EditorID
		// (EditorIDs are only there when a mod like powerofthree's Tweaks keeps them).
		return HasUndressWord(a_effect->GetName()) || HasUndressWord(a_effect->GetFormEditorID());
	}

	const RE::EffectSetting* FindUndressEffect(RE::Actor* a_actor)
	{
		const auto magicTarget = a_actor->AsMagicTarget();
		const auto effects = magicTarget ? magicTarget->GetActiveEffectList() : nullptr;
		if (!effects) {
			return nullptr;
		}
		for (const auto active : *effects) {
			if (!active || !active->effect ||
				active->flags.any(RE::ActiveEffect::Flag::kInactive, RE::ActiveEffect::Flag::kDispelled)) {
				continue;
			}
			if (IsUndressEffect(active->effect->baseEffect)) {
				return active->effect->baseEffect;
			}
		}
		return nullptr;
	}

	// SexLab strips actors for an animation and dresses them again afterwards; they are in
	// SexLabAnimatingFaction meanwhile. Diary of Mine manages its slaves' clothes itself.
	RE::TESFaction* g_sexlabAnimating = nullptr;  // SexLab.esm 00E50F
	RE::TESFaction* g_domSlave = nullptr;         // DiaryOfMine.esm 56C505

	void LookupUndressMods()
	{
		const auto dataHandler = RE::TESDataHandler::GetSingleton();
		if (!dataHandler) {
			return;
		}
		g_skystoneNakedEffect = dataHandler->LookupFormID(0x6EC94F, "SkystoneCastle.esp");  // LA_SS_NakedEffect
		g_sexlabAnimating = dataHandler->LookupForm<RE::TESFaction>(0x00E50F, "SexLab.esm");
		g_domSlave = dataHandler->LookupForm<RE::TESFaction>(0x56C505, "DiaryOfMine.esm");
		logger::info("Leaving NPCs alone while: Skystone pool effect {}, SexLab animation {}, Diary of Mine slave {}",
			g_skystoneNakedEffect ? "found" : "not loaded", g_sexlabAnimating ? "found" : "not loaded",
			g_domSlave ? "found" : "not loaded");
	}

	// Why another mod has this actor undressed on purpose, or empty if it does not.
	std::string UndressReason(RE::Actor* a_actor)
	{
		if (g_sexlabAnimating && a_actor->IsInFaction(g_sexlabAnimating)) {
			return "SexLab animation";
		}
		if (g_domSlave && a_actor->IsInFaction(g_domSlave)) {
			return "Diary of Mine slave (DOM handles their clothes)";
		}
		if (const auto effect = FindUndressEffect(a_actor)) {
			return std::format("undress effect \"{}\" [{:08X}]", effect->GetName(), effect->GetFormID());
		}
		if (const auto it = g_cellHold.find(a_actor->GetFormID()); it != g_cellHold.end()) {
			const auto cell = a_actor->GetParentCell();
			if (!a_actor->IsPlayerTeammate() && cell && cell->GetFormID() == it->second.cell) {
				return it->second.why;
			}
			g_cellHold.erase(it);  // moved on (or rejoined the party): the normal re-dress takes over
		}
		return {};
	}

	std::unordered_map<RE::FormID, std::string> g_undressedByMod;  // main thread only; actor -> reason

	// True while another mod is undressing this actor on purpose (logs on change).
	bool LeftUndressed(RE::Actor* a_actor)
	{
		const auto reason = UndressReason(a_actor);
		const auto id = a_actor->GetFormID();
		const auto it = g_undressedByMod.find(id);
		if (!reason.empty()) {
			if (it == g_undressedByMod.end() || it->second != reason) {
				logger::info("{}: {}, not re-dressing for now", Describe(a_actor), reason);
			}
			g_undressedByMod[id] = reason;
			return true;
		}
		if (it != g_undressedByMod.end()) {
			logger::info("{}: {} ended", Describe(a_actor), it->second);
			g_undressedByMod.erase(it);
		}
		return false;
	}

	// Re-equip the remembered armor set on a released actor that is no longer following.
	// Equips right away by default: we are on the main thread, and the game's equip queue
	// often dropped queued equips right after a 3D load (seen in the 1.0.3 test log).
	// Returns how many pieces were equipped.
	std::size_t EquipRemembered(RE::Actor* a_actor, std::string_view a_reason, bool a_immediate = true)
	{
		const auto bases = GetRemembered(a_actor->GetFormID());
		if (bases.empty() || LeftUndressed(a_actor)) {
			return 0;
		}

		// Loop guard: a re-dress plus the check's retries is at most 4 passes. More than that within
		// 10 seconds means something keeps undressing them: stop fighting it while they stay in this
		// cell (each pass rebuilds their 3D, which is what lagged crowded homes).
		static std::unordered_map<RE::FormID, std::pair<std::chrono::steady_clock::time_point, int>> guard;
		const auto now = std::chrono::steady_clock::now();
		auto&      [since, passes] = guard[a_actor->GetFormID()];
		if (now - since > std::chrono::seconds(10)) {
			since = now;
			passes = 0;
		}
		if (++passes > 4) {
			passes = 0;
			HoldInCell(a_actor, std::format("keeps getting undressed right after a re-dress ({})", a_reason));
			return 0;
		}

		auto                    inventory = a_actor->GetInventory();
		const auto              equipManager = RE::ActorEquipManager::GetSingleton();
		std::vector<RE::FormID> equipped;
		std::vector<RE::FormID> missing;
		for (const auto baseID : bases) {
			const auto object = RE::TESForm::LookupByID<RE::TESBoundObject>(baseID);
			if (!object) {
				continue;
			}
			const auto invIt = inventory.find(object);
			if (invIt == inventory.end() || invIt->second.first <= 0) {
				missing.push_back(baseID);  // the player took it away
				continue;
			}

			RE::ExtraDataList* best = nullptr;
			int                bestScore = -1;
			bool               alreadyWorn = false;
			if (const auto entry = FindEntry(a_actor, object); entry && entry->extraLists) {
				for (const auto xList : *entry->extraLists) {
					if (!xList) {
						continue;
					}
					if (IsWornList(xList)) {
						alreadyWorn = true;
						break;
					}
					const int score = (xList->HasType(RE::ExtraDataType::kEnchantment) ? 2 : 0) +
					                  (xList->HasType(RE::ExtraDataType::kHealth) ? 1 : 0);
					if (score > bestScore) {
						best = xList;
						bestScore = score;
					}
				}
			}
			if (alreadyWorn) {
				continue;
			}
			equipManager->EquipObject(a_actor, object, best, 1, nullptr, !a_immediate, false, false, false);
			equipped.push_back(baseID);
		}
		if (!equipped.empty()) {
			g_ownEquipAt[a_actor->GetFormID()] = std::chrono::steady_clock::now();
			logger::info("Re-dressed {} ({}): {}", Describe(a_actor), a_reason, DescribeList(equipped));
		}
		if (!missing.empty()) {
			logger::info("  {} no longer has: {}", Describe(a_actor), DescribeList(missing));
		}
		return equipped.size();
	}

	// Park a dismissed, fully dressed released actor (see "Parking" above). Only when every piece of
	// the original outfit is a plain armor that the actor wears right now and is in the remembered
	// set: then the engine's outfit is exactly what they wear and it never hands out new copies.
	// Extra remembered pieces (a shield, say) are not outfit items; the re-dress path keeps those.
	void TryPark(RE::Actor* a_actor)
	{
		const auto id = a_actor->GetFormID();
		if (a_actor->IsPlayerTeammate() || !IsReleased(id) || IsParked(id) || g_parkFailed.contains(id)) {
			return;
		}
		const auto npc = a_actor->GetActorBase();
		if (!npc) {
			return;
		}
		const auto remembered = GetRemembered(id);

		// Which outfit: the one the NPC base had when we cleared it, the one on the base right now
		// (SPID's outfit distribution sets its outfit after load), or the one recorded on release.
		std::vector<RE::BGSOutfit*> candidates;
		auto addCandidate = [&](RE::BGSOutfit* a_outfit) {
			if (a_outfit && !a_outfit->outfitItems.empty() && std::ranges::find(candidates, a_outfit) == candidates.end()) {
				candidates.push_back(a_outfit);
			}
		};
		addCandidate(npc->defaultOutfit);
		addCandidate(GetOriginalDefaultOutfit(npc));
		{
			std::scoped_lock lock(g_lock);
			if (const auto it = g_released.find(id); it != g_released.end()) {
				addCandidate(RE::TESForm::LookupByID<RE::BGSOutfit>(it->second));
			}
		}

		RE::BGSOutfit*                  outfit = nullptr;
		std::vector<RE::ExtraDataList*> worn;
		std::string                     why;
		for (const auto candidate : candidates) {
			std::vector<RE::ExtraDataList*> lists;
			std::string                     miss;
			for (const auto form : candidate->outfitItems) {
				const auto armor = form ? form->As<RE::TESObjectARMO>() : nullptr;
				if (!armor) {
					miss = std::format("has a non-armor entry {}", Describe(form));
					break;
				}
				if (std::ranges::find(remembered, armor->GetFormID()) == remembered.end()) {
					miss = std::format("{} is not in the remembered set", Describe(armor));
					break;
				}
				RE::ExtraDataList* wornList = nullptr;
				if (const auto entry = FindEntry(a_actor, armor); entry && entry->extraLists) {
					for (const auto xList : *entry->extraLists) {
						if (IsWornList(xList)) {
							wornList = xList;
							break;
						}
					}
				}
				if (!wornList) {
					miss = std::format("{} is not worn right now", Describe(armor));
					break;
				}
				lists.push_back(wornList);
			}
			if (miss.empty()) {
				outfit = candidate;
				worn = std::move(lists);
				break;
			}
			why += std::format("{}outfit [{:08X}]: {}", why.empty() ? "" : "; ", candidate->GetFormID(), miss);
		}
		if (!outfit) {
			static std::unordered_map<RE::FormID, std::string> logged;  // main thread only; log each reason once
			if (candidates.empty()) {
				why = "no outfit found";
			}
			if (auto& last = logged[id]; last != why) {
				last = why;
				logger::info("Not parking {} (keeps the re-dress): {}", Describe(a_actor), why);
			}
			return;
		}

		std::vector<RE::ExtraDataList*> marked;
		for (const auto xList : worn) {
			if (const auto existing = xList->GetByType<RE::ExtraOutfitItem>()) {
				existing->id = outfit->GetFormID();
				continue;
			}
			const auto xOutfit = RE::BSExtraData::Create<RE::ExtraOutfitItem>();
			xOutfit->id = outfit->GetFormID();
			xOutfit->pad14 = 0;
			xList->Add(xOutfit);
			marked.push_back(xList);
		}
		npc->defaultOutfit = outfit;  // sleep outfit stays cleared, as for every released actor

		// Ask the engine whether it now counts them as wearing the outfit. If not, it would hand
		// out a fresh set on the next load: undo and keep the old re-dress for this actor.
		if (!a_actor->HasOutfitItems(outfit)) {
			for (const auto xList : marked) {
				xList->RemoveByType(RE::ExtraDataType::kOutfitItem);
			}
			npc->defaultOutfit = nullptr;
			g_parkFailed.insert(id);
			logger::warn("Could not park {}: the engine does not see the outfit [{:08X}] items, keeping the re-dress",
				Describe(a_actor), outfit->GetFormID());
			return;
		}
		{
			std::scoped_lock lock(g_lock);
			g_parked[id] = outfit->GetFormID();
		}
		logger::info("Parked {}: wears outfit [{:08X}] again, the game dresses them on cell load", Describe(a_actor),
			outfit->GetFormID());
	}

	// Did the last re-dress stick? Fix it if not, then check again (a few times at most).
	void VerifyDressed(RE::Actor* a_actor, int a_attempt)
	{
		if (LeftUndressed(a_actor)) {
			return;
		}
		std::vector<RE::FormID> notWorn;
		std::size_t             worn = 0;
		std::size_t             shown = 0;
		RE::BipedAnim*          biped = a_actor->Is3DLoaded() ? a_actor->GetBiped(false).get() : nullptr;
		for (const auto baseID : GetRemembered(a_actor->GetFormID())) {
			const auto object = RE::TESForm::LookupByID<RE::TESBoundObject>(baseID);
			if (!object) {
				continue;
			}
			if (!IsWornByInventory(a_actor, object)) {
				notWorn.push_back(baseID);
				continue;
			}
			++worn;
			if (biped) {
				for (const auto& slot : biped->objects) {
					if (slot.item == object) {
						++shown;
						break;
					}
				}
			}
		}

		if (!notWorn.empty()) {
			// Only pieces the actor still owns count (the player may have taken some). Built lazily:
			// the inventory map is the expensive part and most checks never get here.
			auto inventory = a_actor->GetInventory();
			std::erase_if(notWorn, [&](RE::FormID a_id) {
				const auto object = RE::TESForm::LookupByID<RE::TESBoundObject>(a_id);
				const auto invIt = object ? inventory.find(object) : inventory.end();
				return invIt == inventory.end() || invIt->second.first <= 0;
			});
		}

		const bool retry = a_attempt < kMaxVerifyRetries;
		if (!notWorn.empty()) {
			logger::info("Check: {} is not wearing {} (attempt {}/{})", Describe(a_actor), DescribeList(notWorn),
				a_attempt + 1, kMaxVerifyRetries);
			if (retry && EquipRemembered(a_actor, "check failed, equipping right away", true) > 0) {
				ScheduleVerify(a_actor->GetFormID(), a_attempt + 1);
			}
		} else if (biped && worn > 0 && shown == 0) {
			// Flagged as worn but nothing on the body: rebuild the 3D.
			logger::info("Check: {} wears {} piece(s) but none are shown, refreshing 3D (attempt {}/{})",
				Describe(a_actor), worn, a_attempt + 1, kMaxVerifyRetries);
			if (retry) {
				a_actor->Update3DModel();
				ScheduleVerify(a_actor->GetFormID(), a_attempt + 1);
			}
		} else {
			if (a_attempt > 0) {
				logger::info("Check: {} is dressed now", Describe(a_actor));
			}
			TryPark(a_actor);
		}
	}

	void ReleaseActor(RE::Actor* a_actor)
	{
		if (!a_actor || a_actor->IsPlayerRef()) {
			return;
		}
		const auto npc = a_actor->GetActorBase();
		if (!npc) {
			return;
		}
		// The outfit to release from. The recorded original can be empty: SPID gives its outfit
		// after we cleared the base, so for SPID-dressed NPCs it is the one on the base now, or the
		// one they were parked with.
		RE::BGSOutfit* outfit = GetOriginalDefaultOutfit(npc);
		RE::FormID     parkedWith = 0;
		{
			std::scoped_lock lock(g_lock);
			if (const auto it = g_parked.find(a_actor->GetFormID()); it != g_parked.end()) {
				parkedWith = it->second;
			}
		}
		if (!outfit && parkedWith != 0) {
			outfit = RE::TESForm::LookupByID<RE::BGSOutfit>(parkedWith);
		}
		if (!outfit) {
			outfit = npc->defaultOutfit;
		}
		if (!outfit) {
			return;
		}
		if (parkedWith != 0) {
			Unpark(a_actor->GetFormID());
			logger::info("{} follows again: unparked", Describe(a_actor));
		}
		SuppressOutfit(npc);
		npc->defaultOutfit = nullptr;  // also when the recorded original was already empty

		std::vector<RE::FormID> stripped;
		if (const auto changes = a_actor->GetInventoryChanges(); changes && changes->entryList) {
			for (const auto entry : *changes->entryList) {
				if (!entry || !entry->extraLists) {
					continue;
				}
				for (const auto xList : *entry->extraLists) {
					if (xList && xList->HasType(RE::ExtraDataType::kOutfitItem)) {
						xList->RemoveByType(RE::ExtraDataType::kOutfitItem);
						if (const auto object = entry->GetObject()) {
							stripped.push_back(object->GetFormID());
						}
					}
				}
			}
		}

		bool isNew = false;
		{
			std::scoped_lock lock(g_lock);
			auto& slot = g_released[a_actor->GetFormID()];
			isNew = slot != outfit->GetFormID();
			slot = outfit->GetFormID();
		}

		if (isNew || !stripped.empty()) {
			logger::info("Released {} from outfit [{:08X}]: unlocked {}", Describe(a_actor), outfit->GetFormID(),
				stripped.empty() ? "nothing (already unlocked)" : DescribeList(stripped));
		}
		NoteTeammateState(a_actor, "release");
		SnapshotWorn(a_actor);
	}

	// Dress every loaded released actor that is not currently following (spread over frames).
	void RedressLoadedNonTeammates()
	{
		if (const auto processLists = RE::ProcessLists::GetSingleton()) {
			processLists->ForEachHighActor([](RE::Actor* a_actor) {
				if (a_actor && !a_actor->IsPlayerTeammate() && IsReleased(a_actor->GetFormID())) {
					if (IsParked(a_actor->GetFormID())) {
						ScheduleVerify(a_actor->GetFormID(), 0);
					} else {
						MarkRedressPending(a_actor->GetFormID(), 0);
					}
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
		}
	}

	// After loading a save: clear the outfits of every actor released in that save.
	void SuppressReleasedActors()
	{
		std::vector<RE::FormID> ids;
		{
			std::scoped_lock lock(g_lock);
			for (const auto& [actorID, outfitID] : g_released) {
				ids.push_back(actorID);
			}
		}
		for (const auto id : ids) {
			const auto actor = RE::TESForm::LookupByID<RE::Actor>(id);
			const auto npc = actor ? actor->GetActorBase() : nullptr;
			if (!npc) {
				continue;
			}
			RE::FormID parkedWith = 0;
			{
				std::scoped_lock lock(g_lock);
				if (const auto it = g_parked.find(id); it != g_parked.end()) {
					parkedWith = it->second;
				}
			}
			if (parkedWith != 0) {
				RememberOriginalOutfits(npc);  // sleep outfit stays off; default = the outfit their items are marked with
				npc->sleepOutfit = nullptr;
				if (const auto outfit = RE::TESForm::LookupByID<RE::BGSOutfit>(parkedWith)) {
					npc->defaultOutfit = outfit;
				}
			} else {
				SuppressOutfit(npc);
			}
		}
	}

	void ReleaseTeammate(RE::Actor* a_actor)
	{
		if (a_actor && a_actor->IsPlayerTeammate()) {
			ReleaseActor(a_actor);
		}
	}

	void ReleaseAllLoadedTeammates()
	{
		if (const auto processLists = RE::ProcessLists::GetSingleton()) {
			processLists->ForEachHighActor([](RE::Actor* a_actor) {
				ReleaseTeammate(a_actor);
				return RE::BSContainer::ForEachResult::kContinue;
			});
		}
	}

	// ---- 2. Equip the exact copy the player gave ------------------------------------------

	void EquipGivenCopy(RE::Actor* a_actor, RE::TESBoundObject* a_object)
	{
		const auto changes = a_actor->GetInventoryChanges();
		if (!changes || !changes->entryList) {
			return;
		}
		for (const auto entry : *changes->entryList) {
			if (!entry || entry->GetObject() != a_object || !entry->extraLists) {
				continue;
			}
			bool                wearingSameBase = false;
			RE::ExtraDataList*  best = nullptr;
			int                 bestScore = 0;
			for (const auto xList : *entry->extraLists) {
				if (!xList) {
					continue;
				}
				if (xList->HasType(RE::ExtraDataType::kWorn) || xList->HasType(RE::ExtraDataType::kWornLeft)) {
					wearingSameBase = true;
					continue;
				}
				const int score = (xList->HasType(RE::ExtraDataType::kEnchantment) ? 2 : 0) +
				                  (xList->HasType(RE::ExtraDataType::kHealth) ? 1 : 0);
				if (score > bestScore) {
					best = xList;
					bestScore = score;
				}
			}
			if (wearingSameBase && best) {
				logger::info("Equipping the copy of {} the player gave {} ({})", Describe(a_object), Describe(a_actor),
					bestScore >= 3 ? "enchanted + tempered" : bestScore == 2 ? "enchanted" : "tempered");
				RE::ActorEquipManager::GetSingleton()->EquipObject(a_actor, a_object, best, 1, nullptr, true, false, false, false);
			}
			return;
		}
	}

	// ---- Event sinks ------------------------------------------------------------------------

	class ContainerSink : public RE::BSTEventSink<RE::TESContainerChangedEvent>
	{
	public:
		static ContainerSink* GetSingleton()
		{
			static ContainerSink singleton;
			return &singleton;
		}

		RE::BSEventNotifyControl ProcessEvent(const RE::TESContainerChangedEvent* a_event, RE::BSTEventSource<RE::TESContainerChangedEvent>*) override
		{
			if (!a_event || a_event->oldContainer != kPlayerID || a_event->newContainer == 0 || a_event->itemCount <= 0) {
				return RE::BSEventNotifyControl::kContinue;
			}
			const auto actorID = a_event->newContainer;
			const auto objectID = a_event->baseObj;
			QueueMain([actorID, objectID]() {
				const auto actor = RE::TESForm::LookupByID<RE::Actor>(actorID);
				const auto object = RE::TESForm::LookupByID<RE::TESBoundObject>(objectID);
				if (!actor || !object || !actor->IsPlayerTeammate()) {
					return;
				}
				if (object->IsArmor() || object->IsWeapon()) {
					logger::info("Player gave {} to {}", Describe(object), Describe(actor));
				}
				ReleaseActor(actor);
				if (object->IsArmor() || object->IsWeapon()) {
					EquipGivenCopy(actor, object);
				}
			});
			return RE::BSEventNotifyControl::kContinue;
		}
	};

	class MenuSink : public RE::BSTEventSink<RE::MenuOpenCloseEvent>
	{
	public:
		static MenuSink* GetSingleton()
		{
			static MenuSink singleton;
			return &singleton;
		}

		RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* a_event, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
		{
			if (a_event && a_event->opening && std::string_view(a_event->menuName.c_str()) == RE::DialogueMenu::MENU_NAME) {
				QueueMain([]() {
					const auto topics = RE::MenuTopicManager::GetSingleton();
					if (!topics) {
						return;
					}
					const auto speaker = topics->speaker.get();
					if (speaker) {
						ReleaseTeammate(speaker->As<RE::Actor>());
					}
				});
			}
			return RE::BSEventNotifyControl::kContinue;
		}
	};

	// Teammate equips/unequips -> update the remembered set.
	// Non-teammate loses a remembered piece (engine undressing a dismissed follower) -> put it back.
	class EquipSink : public RE::BSTEventSink<RE::TESEquipEvent>
	{
	public:
		static EquipSink* GetSingleton()
		{
			static EquipSink singleton;
			return &singleton;
		}

		RE::BSEventNotifyControl ProcessEvent(const RE::TESEquipEvent* a_event, RE::BSTEventSource<RE::TESEquipEvent>*) override
		{
			if (!a_event || !a_event->actor) {
				return RE::BSEventNotifyControl::kContinue;
			}
			const auto actorID = a_event->actor->GetFormID();
			if (actorID == kPlayerID || !IsReleased(actorID)) {
				return RE::BSEventNotifyControl::kContinue;
			}
			const bool equipped = a_event->equipped;
			const auto objectID = a_event->baseObject;
			QueueMain([actorID, objectID, equipped]() {
				const auto actor = RE::TESForm::LookupByID<RE::Actor>(actorID);
				if (!actor) {
					return;
				}
				NoteTeammateState(actor, equipped ? "equip" : "unequip");
				if (actor->IsPlayerTeammate()) {
					if (IsParked(actorID)) {
						ReleaseActor(actor);  // rejoined: tradeable again
					}
					MarkSnapshotPending(actorID);  // wait for equip changes to settle
				} else if (!equipped && IsRemembered(actorID, objectID)) {
					NoteStrip(actor, objectID);             // another mod undressing them on purpose?
					MarkRedressPending(actorID, objectID);  // re-dress once after the burst
				}
			});
			return RE::BSEventNotifyControl::kContinue;
		}
	};

	// A released actor's 3D loads while not following -> make sure it is dressed.
	class LoadedSink : public RE::BSTEventSink<RE::TESObjectLoadedEvent>
	{
	public:
		static LoadedSink* GetSingleton()
		{
			static LoadedSink singleton;
			return &singleton;
		}

		RE::BSEventNotifyControl ProcessEvent(const RE::TESObjectLoadedEvent* a_event, RE::BSTEventSource<RE::TESObjectLoadedEvent>*) override
		{
			if (!a_event || !a_event->loaded || !IsReleased(a_event->formID)) {
				return RE::BSEventNotifyControl::kContinue;
			}
			const auto actorID = a_event->formID;
			QueueMain([actorID]() {
				const auto actor = RE::TESForm::LookupByID<RE::Actor>(actorID);
				if (!actor) {
					return;
				}
				g_loadedAt[actorID] = std::chrono::steady_clock::now();
				NoteTeammateState(actor, "3D load");
				if (actor->IsPlayerTeammate()) {
					if (IsParked(actorID)) {
						ReleaseActor(actor);
					}
				} else if (IsParked(actorID)) {
					ScheduleVerify(actorID, 0);  // the game dressed them; only fill in extra pieces if needed
				} else {
					MarkRedressPending(actorID, 0);
				}
			});
			return RE::BSEventNotifyControl::kContinue;
		}
	};

	// ---- Main-thread drain ------------------------------------------------------------------

	void DrainMainQueue()
	{
		static bool announced = false;
		if (!announced) {
			announced = true;
			logger::info("Main-thread queue running (this line's thread id is the game's main thread)");
		}

		std::vector<std::function<void()>> work;
		{
			std::scoped_lock lock(g_queueLock);
			work.swap(g_queue);
		}
		for (auto& fn : work) {
			fn();
		}

		if (!g_pendingSnapshots.empty()) {
			const auto now = std::chrono::steady_clock::now();
			for (auto it = g_pendingSnapshots.begin(); it != g_pendingSnapshots.end();) {
				if (now - it->second < kSnapshotSettle) {
					++it;
					continue;
				}
				const auto actor = RE::TESForm::LookupByID<RE::Actor>(it->first);
				// Not while stripped for a scene / the pool: that would remember a half-empty set.
				// Dressing again afterwards fires equip events, which snapshot then.
				if (actor && actor->IsPlayerTeammate() && !LeftUndressed(actor)) {
					SnapshotWorn(actor);
				}
				it = g_pendingSnapshots.erase(it);
			}
		}

		if (!g_pendingRedress.empty()) {
			const auto  now = std::chrono::steady_clock::now();
			std::size_t done = 0;
			for (auto it = g_pendingRedress.begin(); it != g_pendingRedress.end() && done < kRedressPerFrame;) {
				if (now - it->second.last < kRedressSettle) {
					++it;
					continue;
				}
				++done;
				const auto actor = RE::TESForm::LookupByID<RE::Actor>(it->first);
				if (actor && !actor->IsPlayerTeammate() && !actor->IsDead()) {
					std::string reason;
					if (it->second.loaded) {
						reason = "3D loaded";
					}
					if (!it->second.unequipped.empty()) {
						reason += reason.empty() ? "" : " + ";
						reason += "game unequipped " + DescribeList(it->second.unequipped);
					}
					if (EquipRemembered(actor, reason + " while not following") > 0) {
						ScheduleVerify(it->first, 0);
					}
				}
				it = g_pendingRedress.erase(it);
			}
		}

		if (!g_pendingVerify.empty()) {
			const auto  now = std::chrono::steady_clock::now();
			std::size_t done = 0;
			for (auto it = g_pendingVerify.begin(); it != g_pendingVerify.end() && done < kRedressPerFrame;) {
				if (now < it->second.due || g_pendingRedress.contains(it->first)) {
					++it;  // not yet, or a new re-dress is coming anyway
					continue;
				}
				++done;
				const auto id = it->first;
				const auto attempt = it->second.attempt;
				it = g_pendingVerify.erase(it);
				const auto actor = RE::TESForm::LookupByID<RE::Actor>(id);
				if (actor && !actor->IsPlayerTeammate() && !actor->IsDead()) {
					VerifyDressed(actor, attempt);  // may re-add itself to g_pendingVerify
					break;                          // iterator may be invalid after a re-add
				}
			}
		}

		// Actors another mod had undressed (pool, SexLab, ...): once a second, see whether that
		// is over; then give the other mod 2s to dress them and fill in whatever is missing.
		static auto nextWatch = std::chrono::steady_clock::now();
		if (const auto now = std::chrono::steady_clock::now(); now >= nextWatch && !g_undressedByMod.empty()) {
			nextWatch = now + std::chrono::seconds(1);
			std::vector<RE::FormID> ids;
			for (const auto& [id, reason] : g_undressedByMod) {
				ids.push_back(id);
			}
			for (const auto id : ids) {
				const auto actor = RE::TESForm::LookupByID<RE::Actor>(id);
				if (!actor || !actor->Is3DLoaded() || actor->IsDead()) {
					g_undressedByMod.erase(id);  // out of sight: the 3D-load path takes over
					continue;
				}
				// Followers stay watched too (else every snapshot attempt logs them again); for them
				// the dressing-again equip events update the remembered set, no check needed.
				if (!LeftUndressed(actor) && !actor->IsPlayerTeammate()) {
					ScheduleVerify(id, 0);
				}
			}
		}

		static auto nextSweep = std::chrono::steady_clock::now();
		if (const auto now = std::chrono::steady_clock::now(); now >= nextSweep) {
			nextSweep = now + kSweepInterval;
			if (g_sweepIndex >= g_sweepList.size()) {
				g_sweepIndex = 0;
				g_sweepList.clear();
				std::scoped_lock lock(g_lock);
				for (const auto& [actorID, bases] : g_worn) {
					g_sweepList.push_back(actorID);
				}
			}
			// Skip unloaded / following / busy actors without spending the turn on them.
			while (g_sweepIndex < g_sweepList.size()) {
				const auto id = g_sweepList[g_sweepIndex++];
				if (!IsReleased(id) || g_pendingRedress.contains(id) || g_pendingVerify.contains(id)) {
					continue;
				}
				const auto actor = RE::TESForm::LookupByID<RE::Actor>(id);
				if (!actor || !actor->Is3DLoaded() || actor->IsDead() || actor->IsDisabled()) {
					continue;
				}
				if (actor->IsPlayerTeammate()) {
					if (IsParked(id)) {
						ReleaseActor(actor);  // recruited without an equip event or dialogue
						break;
					}
					continue;
				}
				VerifyDressed(actor, 0);
				break;
			}
		}
	}

	struct PlayerUpdateHook
	{
		static void thunk(RE::PlayerCharacter* a_this, float a_delta)
		{
			func(a_this, a_delta);
			DrainMainQueue();
		}
		static inline REL::Relocation<decltype(thunk)> func;
	};

	void InstallMainThreadHook()
	{
		REL::Relocation<std::uintptr_t> vtbl{ RE::VTABLE_PlayerCharacter[0] };
		PlayerUpdateHook::func = vtbl.write_vfunc(0xAD, PlayerUpdateHook::thunk);
		logger::info("Hooked PlayerCharacter::Update for main-thread work");
	}

	// ---- Co-save ----------------------------------------------------------------------------

	void OnSave(SKSE::SerializationInterface* a_intfc)
	{
		std::scoped_lock lock(g_lock);
		if (!a_intfc->OpenRecord(kRecordReleased, kRecordVersion)) {
			logger::error("Failed to open co-save record");
			return;
		}
		a_intfc->WriteRecordData(static_cast<std::uint32_t>(g_released.size()));
		for (const auto& [actorID, outfitID] : g_released) {
			a_intfc->WriteRecordData(actorID);
			a_intfc->WriteRecordData(outfitID);
		}

		if (!a_intfc->OpenRecord(kRecordWorn, kRecordVersion)) {
			logger::error("Failed to open co-save record");
			return;
		}
		a_intfc->WriteRecordData(static_cast<std::uint32_t>(g_worn.size()));
		for (const auto& [actorID, bases] : g_worn) {
			a_intfc->WriteRecordData(actorID);
			a_intfc->WriteRecordData(static_cast<std::uint32_t>(bases.size()));
			for (const auto baseID : bases) {
				a_intfc->WriteRecordData(baseID);
			}
		}

		if (!a_intfc->OpenRecord(kRecordParked, kRecordVersion)) {
			logger::error("Failed to open co-save record");
			return;
		}
		a_intfc->WriteRecordData(static_cast<std::uint32_t>(g_parked.size()));
		for (const auto& [actorID, outfitID] : g_parked) {
			a_intfc->WriteRecordData(actorID);
			a_intfc->WriteRecordData(outfitID);
		}
	}

	void OnLoad(SKSE::SerializationInterface* a_intfc)
	{
		std::scoped_lock lock(g_lock);
		g_released.clear();
		g_worn.clear();
		std::uint32_t type, version, length;
		while (a_intfc->GetNextRecordInfo(type, version, length)) {
			if (version != kRecordVersion) {
				continue;
			}
			if (type == kRecordReleased) {
				std::uint32_t count = 0;
				a_intfc->ReadRecordData(count);
				for (std::uint32_t i = 0; i < count; ++i) {
					RE::FormID actorID = 0, outfitID = 0;
					a_intfc->ReadRecordData(actorID);
					a_intfc->ReadRecordData(outfitID);
					RE::FormID newActor = 0, newOutfit = 0;
					if (a_intfc->ResolveFormID(actorID, newActor) && a_intfc->ResolveFormID(outfitID, newOutfit)) {
						g_released[newActor] = newOutfit;
					}
				}
			} else if (type == kRecordWorn) {
				std::uint32_t count = 0;
				a_intfc->ReadRecordData(count);
				for (std::uint32_t i = 0; i < count; ++i) {
					RE::FormID    actorID = 0;
					std::uint32_t n = 0;
					a_intfc->ReadRecordData(actorID);
					a_intfc->ReadRecordData(n);
					std::vector<RE::FormID> bases;
					for (std::uint32_t k = 0; k < n; ++k) {
						RE::FormID baseID = 0, newBase = 0;
						a_intfc->ReadRecordData(baseID);
						if (a_intfc->ResolveFormID(baseID, newBase)) {
							bases.push_back(newBase);
						}
					}
					RE::FormID newActor = 0;
					if (a_intfc->ResolveFormID(actorID, newActor) && !bases.empty()) {
						g_worn[newActor] = std::move(bases);
					}
				}
			} else if (type == kRecordParked) {
				std::uint32_t count = 0;
				a_intfc->ReadRecordData(count);
				for (std::uint32_t i = 0; i < count; ++i) {
					RE::FormID actorID = 0, outfitID = 0, newActor = 0, newOutfit = 0;
					a_intfc->ReadRecordData(actorID);
					a_intfc->ReadRecordData(outfitID);
					if (a_intfc->ResolveFormID(actorID, newActor) && a_intfc->ResolveFormID(outfitID, newOutfit)) {
						g_parked[newActor] = newOutfit;
					}
				}
			}
		}
		std::erase_if(g_parked, [](const auto& a_entry) { return !g_released.contains(a_entry.first); });
		logger::info("Loaded {} released actor(s) ({} parked), {} remembered outfit(s) from co-save", g_released.size(),
			g_parked.size(), g_worn.size());
	}

	void OnRevert(SKSE::SerializationInterface*)
	{
		RestoreOriginalOutfits();
		std::scoped_lock lock(g_lock);
		g_released.clear();
		g_worn.clear();
		g_parked.clear();
		g_parkFailed.clear();
		g_wasTeammate.clear();
		g_undressedByMod.clear();
		g_cellHold.clear();
		g_stripBurst.clear();
		g_loadedAt.clear();
		g_leftPartyAt.clear();
		g_ownEquipAt.clear();
	}

	void OnMessage(SKSE::MessagingInterface::Message* a_msg)
	{
		switch (a_msg->type) {
		case SKSE::MessagingInterface::kDataLoaded:
			RE::ScriptEventSourceHolder::GetSingleton()->AddEventSink<RE::TESContainerChangedEvent>(ContainerSink::GetSingleton());
			RE::ScriptEventSourceHolder::GetSingleton()->AddEventSink<RE::TESEquipEvent>(EquipSink::GetSingleton());
			RE::ScriptEventSourceHolder::GetSingleton()->AddEventSink<RE::TESObjectLoadedEvent>(LoadedSink::GetSingleton());
			LookupUndressMods();
			RE::UI::GetSingleton()->AddEventSink<RE::MenuOpenCloseEvent>(MenuSink::GetSingleton());
			logger::info("Event sinks registered");
			break;
		case SKSE::MessagingInterface::kPostLoadGame:
			g_gameLoadedAt = std::chrono::steady_clock::now();
			SuppressReleasedActors();
			ReleaseAllLoadedTeammates();
			RedressLoadedNonTeammates();
			break;
		default:
			break;
		}
	}
}

SKSEPluginInfo(
	.Version = REL::Version{ 1, 1, 0, 0 },
	.Name = "FollowerOutfitUnlock"sv,
	.Author = "CorpseK"sv,
	.RuntimeCompatibility = SKSE::VersionIndependence::AddressLibrary)

SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
	SKSE::Init(a_skse);
	logger::info("FollowerOutfitUnlock loaded (game {})", REL::Module::get().version().string());

	InstallMainThreadHook();

	const auto serialization = SKSE::GetSerializationInterface();
	serialization->SetUniqueID(kSerializationID);
	serialization->SetSaveCallback(OnSave);
	serialization->SetLoadCallback(OnLoad);
	serialization->SetRevertCallback(OnRevert);

	SKSE::GetMessagingInterface()->RegisterListener(OnMessage);
	return true;
}
