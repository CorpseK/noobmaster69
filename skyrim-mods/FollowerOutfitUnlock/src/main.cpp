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
#include <chrono>
#include <format>
#include <functional>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

using namespace std::literals;

namespace
{
	namespace logger = SKSE::log;

	constexpr std::uint32_t kSerializationID = 'FOUL';
	constexpr std::uint32_t kRecordReleased = 'RLSD';
	constexpr std::uint32_t kRecordWorn = 'WORN';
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

	// Re-equip the remembered armor set on a released actor that is no longer following.
	void EquipRemembered(RE::Actor* a_actor, std::string_view a_reason)
	{
		std::vector<RE::FormID> bases;
		{
			std::scoped_lock lock(g_lock);
			const auto       it = g_worn.find(a_actor->GetFormID());
			if (it == g_worn.end()) {
				return;
			}
			bases = it->second;
		}

		// Simple loop guard: at most 6 re-equip passes per actor per 10 seconds.
		static std::unordered_map<RE::FormID, std::pair<std::chrono::steady_clock::time_point, int>> guard;
		const auto now = std::chrono::steady_clock::now();
		auto&      [since, passes] = guard[a_actor->GetFormID()];
		if (now - since > std::chrono::seconds(10)) {
			since = now;
			passes = 0;
		}
		if (++passes > 6) {
			if (passes == 7) {
				logger::warn("Re-dress limit reached for {} ({}): the game keeps undressing them, giving up for 10s",
					Describe(a_actor), a_reason);
			}
			return;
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
			equipManager->EquipObject(a_actor, object, best, 1, nullptr, true, false, false, false);
			equipped.push_back(baseID);
		}
		if (!equipped.empty()) {
			logger::info("Re-dressed {} ({}): {}", Describe(a_actor), a_reason, DescribeList(equipped));
		}
		if (!missing.empty()) {
			logger::info("  {} no longer has: {}", Describe(a_actor), DescribeList(missing));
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
		const auto outfit = GetOriginalDefaultOutfit(npc);
		if (!outfit) {
			return;
		}
		SuppressOutfit(npc);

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

	// Dress every loaded released actor that is not currently following.
	void RedressLoadedNonTeammates()
	{
		if (const auto processLists = RE::ProcessLists::GetSingleton()) {
			processLists->ForEachHighActor([](RE::Actor* a_actor) {
				if (a_actor && !a_actor->IsPlayerTeammate() && IsReleased(a_actor->GetFormID())) {
					EquipRemembered(a_actor, "save loaded");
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
			if (npc) {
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
					MarkSnapshotPending(actorID);  // wait for equip changes to settle
				} else if (!equipped && IsRemembered(actorID, objectID)) {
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
				NoteTeammateState(actor, "3D load");
				if (!actor->IsPlayerTeammate()) {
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
				if (actor && actor->IsPlayerTeammate()) {
					SnapshotWorn(actor);
				}
				it = g_pendingSnapshots.erase(it);
			}
		}

		if (!g_pendingRedress.empty()) {
			const auto now = std::chrono::steady_clock::now();
			for (auto it = g_pendingRedress.begin(); it != g_pendingRedress.end();) {
				if (now - it->second.last < kRedressSettle) {
					++it;
					continue;
				}
				const auto actor = RE::TESForm::LookupByID<RE::Actor>(it->first);
				if (actor && !actor->IsPlayerTeammate()) {
					std::string reason;
					if (it->second.loaded) {
						reason = "3D loaded";
					}
					if (!it->second.unequipped.empty()) {
						reason += reason.empty() ? "" : " + ";
						reason += "game unequipped " + DescribeList(it->second.unequipped);
					}
					EquipRemembered(actor, reason + " while not following");
				}
				it = g_pendingRedress.erase(it);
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
			}
		}
		logger::info("Loaded {} released actor(s), {} remembered outfit(s) from co-save", g_released.size(), g_worn.size());
	}

	void OnRevert(SKSE::SerializationInterface*)
	{
		RestoreOriginalOutfits();
		std::scoped_lock lock(g_lock);
		g_released.clear();
		g_worn.clear();
		g_wasTeammate.clear();
	}

	void OnMessage(SKSE::MessagingInterface::Message* a_msg)
	{
		switch (a_msg->type) {
		case SKSE::MessagingInterface::kDataLoaded:
			RE::ScriptEventSourceHolder::GetSingleton()->AddEventSink<RE::TESContainerChangedEvent>(ContainerSink::GetSingleton());
			RE::ScriptEventSourceHolder::GetSingleton()->AddEventSink<RE::TESEquipEvent>(EquipSink::GetSingleton());
			RE::ScriptEventSourceHolder::GetSingleton()->AddEventSink<RE::TESObjectLoadedEvent>(LoadedSink::GetSingleton());
			RE::UI::GetSingleton()->AddEventSink<RE::MenuOpenCloseEvent>(MenuSink::GetSingleton());
			logger::info("Event sinks registered");
			break;
		case SKSE::MessagingInterface::kPostLoadGame:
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
	.Version = REL::Version{ 1, 0, 2, 0 },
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
