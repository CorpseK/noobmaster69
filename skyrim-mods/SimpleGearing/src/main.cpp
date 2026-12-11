// SimpleGearing
//
// Trade menu with a real follower: the game's own item-menu controls act on the follower.
//   - Equip keys (LeftEquip / RightEquip: mouse right/left click, LT/RT on a gamepad, whatever the
//     player bound to Left/Right Attack) equip the selected item on the follower, in that hand.
//       * follower's item: equip it, or take it off if it is already worn
//       * player's item:   give it to the follower and equip it at once
//   - Take / give stays on Activate (E), unchanged.
//   - Gear equipped this way is locked: the follower keeps it (no AI swap to "better" gear) after
//     the menu closes, after cell changes and after dismissal, until you take it off or away.
//   - Favorite key (YButton, F by default) on the follower's item: add / remove it from that
//     follower's favorites list (heart icon in the list, kept in the SKSE co-save).
//   - Charge key (ChargeItem, T by default) on the follower's enchanted weapon: the item card shows
//     the player's filled soul gems like the vanilla charge list; pick one to recharge.
//
// Only in the container menu in NPC mode (the follower trade menu) with a player teammate.
// Never in gift menus (gifts, CC planters, quest "give an item"), barter menus (vendors),
// SexLab scenes, Diary of Mine slaves, or followers whose outfit Nether's Follower Framework manages.
//
// How the clicks are caught: SkyUI's ContainerMenu.swf gets the engine's equip keys through
// GameDelegate callback "AttemptEquip", looked up by name on Menu_mc at call time. While the
// follower trade menu is open we put a C++ function in Menu_mc.AttemptEquip; for anything we do
// not handle it calls SkyUI's original. No Address Library IDs of our own, so SE, AE and VR are
// supported through CommonLib.

#include "RE/Skyrim.h"
#include "SKSE/SKSE.h"
#include "RE/C/CombatInventoryItem.h"

#include <spdlog/sinks/basic_file_sink.h>

#include <algorithm>
#include <chrono>
#include <functional>
#include <cmath>
#include <filesystem>
#include <format>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

// Windows API headers must come after CommonLib.
#include <Windows.h>
#undef GetObject

using namespace std::literals;

namespace
{
	namespace logger = SKSE::log;

	constexpr std::uint32_t kSerializationID = 'SGEA';
	constexpr std::uint32_t kRecordFavorites = 'FAVS';
	constexpr std::uint32_t kRecordLocks = 'LOCK';
	constexpr std::uint32_t kRecordVersion = 1;

	// ---- Settings ---------------------------------------------------------------------------

	struct Settings
	{
		bool verbose = false;
		bool equipKeys = true;
		bool favorites = true;
		bool recharge = true;
		bool notify = true;
		bool lockWeaponsInCombat = false;
		bool combatPreference = true;
		bool noBowWithoutPreference = true;

		void Load()
		{
			const auto path = (std::filesystem::current_path() / "Data" / "SKSE" / "Plugins" / "SimpleGearing.ini").string();
			auto       get = [&](const char* a_key, bool a_def) {
				return GetPrivateProfileIntA("General", a_key, a_def ? 1 : 0, path.c_str()) != 0;
			};
			verbose = get("bVerboseLog", verbose);
			equipKeys = get("bEquipKeys", equipKeys);
			favorites = get("bFavorites", favorites);
			recharge = get("bRecharge", recharge);
			notify = get("bNotify", notify);
			lockWeaponsInCombat = get("bLockWeaponsInCombat", lockWeaponsInCombat);
			combatPreference = get("bCombatPreference", combatPreference);
			noBowWithoutPreference = get("bNoBowWithoutPreference", noBowWithoutPreference);
			logger::info("Settings: equipKeys={} favorites={} recharge={} notify={} lockWeaponsInCombat={} combatPreference={} noBowWithoutPreference={} verbose={}", equipKeys, favorites, recharge, notify, lockWeaponsInCombat, combatPreference, noBowWithoutPreference, verbose);
		}
	} g_settings;

	void SetupLog()
	{
		auto logDir = SKSE::log::log_directory();
		if (!logDir) {
			return;
		}
		auto path = *logDir / "SimpleGearing.log";
		auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(path.string(), true);
		auto log = std::make_shared<spdlog::logger>("global", std::move(sink));
		log->set_level(spdlog::level::info);
		log->flush_on(spdlog::level::info);
		spdlog::set_default_logger(std::move(log));
		spdlog::set_pattern("[%H:%M:%S] [%l] %v");
	}

	template <class... Args>
	void Verbose(std::format_string<Args...> a_fmt, Args&&... a_args)
	{
		if (g_settings.verbose) {
			logger::info("{}", std::format(a_fmt, std::forward<Args>(a_args)...));
		}
	}

	void Notify(const std::string& a_text)
	{
		if (g_settings.notify) {
			RE::SendHUDMessage::ShowHUDMessage(a_text.c_str());
		}
	}

	std::string Describe(const RE::TESForm* a_form)
	{
		if (!a_form) {
			return "<none>";
		}
		const char* name = a_form->GetName();
		return std::format("{} [{:08X}]", name && *name ? name : "?", a_form->GetFormID());
	}

	// ---- Other mods -------------------------------------------------------------------------

	RE::TESFaction* g_sexlabAnimating = nullptr;  // SexLab.esm 00E50F SexLabAnimatingFaction
	RE::TESFaction* g_domSlave = nullptr;         // DiaryOfMine.esm 56C505 (same as FollowerOutfitUnlock)
	RE::TESFaction* g_nffOutfit = nullptr;        // nwsFollowerFramework.esp 49BA78 nwsFF_OutfitFac

	void LookupOtherMods()
	{
		const auto dh = RE::TESDataHandler::GetSingleton();
		g_sexlabAnimating = dh->LookupForm<RE::TESFaction>(0x00E50F, "SexLab.esm");
		g_domSlave = dh->LookupForm<RE::TESFaction>(0x56C505, "DiaryOfMine.esm");
		g_nffOutfit = dh->LookupForm<RE::TESFaction>(0x49BA78, "nwsFollowerFramework.esp");
		logger::info("SexLab: {}, Diary of Mine: {}, NFF outfit faction: {}", g_sexlabAnimating != nullptr,
			g_domSlave != nullptr, g_nffOutfit != nullptr);
		if (GetModuleHandleA("FollowerOutfitUnlock.dll")) {
			logger::info("FollowerOutfitUnlock is loaded: it keeps the gear on after cell changes / dismissal; "
						 "items given with E are still auto-equipped by it");
		}
	}

	// Why this actor is not handled, or empty when it is.
	std::string SkipReason(RE::Actor* a_actor)
	{
		if (!a_actor) {
			return "no actor";
		}
		if (a_actor->IsDead()) {
			return "dead";
		}
		if (!a_actor->IsPlayerTeammate()) {
			return "not a follower";
		}
		if (g_sexlabAnimating && a_actor->IsInFaction(g_sexlabAnimating)) {
			return "in a SexLab scene";
		}
		if (g_domSlave && a_actor->IsInFaction(g_domSlave)) {
			return "Diary of Mine slave";
		}
		if (g_nffOutfit && a_actor->IsInFaction(g_nffOutfit)) {
			return "outfit managed by NFF";
		}
		return {};
	}

	// ---- Inventory helpers ------------------------------------------------------------------

	bool IsWornList(const RE::ExtraDataList* a_xList)
	{
		return a_xList && (a_xList->HasType(RE::ExtraDataType::kWorn) || a_xList->HasType(RE::ExtraDataType::kWornLeft));
	}

	bool IsTorch(const RE::TESForm* a_form)
	{
		const auto light = a_form ? a_form->As<RE::TESObjectLIGH>() : nullptr;
		return light && light->CanBeCarried();
	}

	bool IsEquippable(const RE::TESForm* a_form)
	{
		return a_form && (a_form->IsArmor() || a_form->IsWeapon() || a_form->IsAmmo() || IsTorch(a_form));
	}

	RE::InventoryEntryData* FindEntry(RE::TESObjectREFR* a_ref, const RE::TESBoundObject* a_object)
	{
		const auto changes = a_ref ? a_ref->GetInventoryChanges() : nullptr;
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

	// The menu row's extra list pointer, if it is still in the real inventory entry.
	RE::ExtraDataList* ResolveList(RE::InventoryEntryData* a_entry, const RE::ExtraDataList* a_wanted)
	{
		if (!a_entry || !a_entry->extraLists || !a_wanted) {
			return nullptr;
		}
		for (const auto xList : *a_entry->extraLists) {
			if (xList == a_wanted) {
				return xList;
			}
		}
		return nullptr;
	}

	struct Signature
	{
		RE::EnchantmentItem* enchantment = nullptr;
		float                health = 1.0f;
	};

	Signature GetSignature(const RE::ExtraDataList* a_xList)
	{
		Signature sig;
		if (a_xList) {
			if (const auto xEnch = a_xList->GetByType<RE::ExtraEnchantment>()) {
				sig.enchantment = xEnch->enchantment;
			}
			if (const auto xHealth = a_xList->GetByType<RE::ExtraHealth>()) {
				sig.health = xHealth->health;
			}
		}
		return sig;
	}

	// After a transfer: the follower's copy that matches what the player gave (enchantment + temper).
	RE::ExtraDataList* FindGivenCopy(RE::Actor* a_actor, RE::TESBoundObject* a_object, const Signature& a_sig)
	{
		const auto entry = FindEntry(a_actor, a_object);
		if (!entry || !entry->extraLists) {
			return nullptr;
		}
		for (const auto xList : *entry->extraLists) {
			if (!xList || IsWornList(xList)) {
				continue;
			}
			const auto sig = GetSignature(xList);
			if (sig.enchantment == a_sig.enchantment && std::abs(sig.health - a_sig.health) < 0.001f) {
				return xList;
			}
		}
		return nullptr;
	}

	// 0 = right hand, 1 = left hand (SkyUI's RIGHT_HAND / LEFT_HAND), anything else = no hand.
	const RE::BGSEquipSlot* HandSlot(const RE::TESBoundObject* a_object, int a_hand)
	{
		const auto dom = RE::BGSDefaultObjectManager::GetSingleton();
		const auto left = dom->GetObject<RE::BGSEquipSlot>(RE::DEFAULT_OBJECT::kLeftHandEquip);
		const auto right = dom->GetObject<RE::BGSEquipSlot>(RE::DEFAULT_OBJECT::kRightHandEquip);
		if (IsTorch(a_object)) {
			return left;
		}
		const auto weapon = a_object ? a_object->As<RE::TESObjectWEAP>() : nullptr;
		if (!weapon || weapon->IsTwoHandedSword() || weapon->IsTwoHandedAxe() || weapon->IsBow() || weapon->IsCrossbow()) {
			return nullptr;  // armor, ammo, two-handed: the item decides
		}
		return a_hand == 1 ? left : right;
	}

	void RefreshMenu(RE::TESObjectREFR* a_shownOwner)
	{
		const auto handle = a_shownOwner ? a_shownOwner->GetHandle() : RE::ObjectRefHandle{};
		SKSE::GetTaskInterface()->AddUITask([handle]() {
			const auto owner = handle.get();
			const auto menu = RE::UI::GetSingleton()->GetMenu<RE::ContainerMenu>();
			const auto list = menu ? menu->GetRuntimeData().itemList : nullptr;
			if (owner && list) {
				list->Update(owner.get());
				// Make sure SkyUI redraws (and our favorite hearts are applied) even if Update did not ask for it.
				RE::GFxValue lists;
				if (menu->uiMovie && menu->uiMovie->GetVariable(&lists, "_root.Menu_mc.inventoryLists") && lists.IsObject()) {
					lists.Invoke("InvalidateListData");
				}
			}
		});
	}

	// ---- Main-thread work ---------------------------------------------------------------------

	using Clock = std::chrono::steady_clock;

	std::mutex                         g_queueLock;
	std::vector<std::function<void()>> g_queue;

	void QueueMain(std::function<void()> a_fn)
	{
		std::scoped_lock lock(g_queueLock);
		g_queue.push_back(std::move(a_fn));
	}

	// ---- Locked gear ------------------------------------------------------------------------
	// What the player equipped on a follower with Simple Gearing. Equipped with "prevent removal"
	// (Papyrus EquipItem abPreventRemoval), and put back if the AI or the engine swaps it anyway.

	struct Lock
	{
		RE::FormID base = 0;
		int        hand = -1;  // 0 right, 1 left, -1 the item decides
	};

	std::mutex                                                 g_lockLock;
	std::unordered_map<RE::FormID, std::vector<Lock>>          g_locks;     // actor -> locked items
	std::unordered_map<RE::FormID, Clock::time_point>          g_checkAt;   // actor -> when to verify
	std::unordered_map<RE::FormID, Clock::time_point>          g_ownUntil;  // actor -> ignore equip events until

	bool IsTwoHanded(const RE::TESForm* a_form)
	{
		const auto weapon = a_form ? a_form->As<RE::TESObjectWEAP>() : nullptr;
		return weapon && (weapon->IsTwoHandedSword() || weapon->IsTwoHandedAxe() || weapon->IsBow() || weapon->IsCrossbow());
	}

	// Hands an item takes: bit 0 right, bit 1 left.
	int HandsOf(const RE::TESForm* a_form, int a_hand)
	{
		if (!a_form) {
			return 0;
		}
		if (IsTorch(a_form)) {
			return 2;
		}
		if (const auto armor = a_form->As<RE::TESObjectARMO>()) {
			return armor->IsShield() ? 2 : 0;
		}
		if (a_form->IsWeapon()) {
			return IsTwoHanded(a_form) ? 3 : (a_hand == 1 ? 2 : 1);
		}
		return 0;
	}

	bool Conflicts(const RE::TESForm* a_a, int a_handA, const RE::TESForm* a_b, int a_handB)
	{
		if (!a_a || !a_b) {
			return false;
		}
		if (a_a == a_b) {
			return true;
		}
		if (HandsOf(a_a, a_handA) & HandsOf(a_b, a_handB)) {
			return true;
		}
		if (a_a->IsAmmo() && a_b->IsAmmo()) {
			return true;
		}
		const auto armorA = a_a->As<RE::TESObjectARMO>();
		const auto armorB = a_b->As<RE::TESObjectARMO>();
		return armorA && armorB && (armorA->GetSlotMask().underlying() & armorB->GetSlotMask().underlying()) != 0;
	}

	void AddLock(RE::Actor* a_actor, RE::TESBoundObject* a_object, int a_hand)
	{
		int hand = -1;
		if (IsTorch(a_object)) {
			hand = 1;
		} else if (a_object->IsWeapon() && !IsTwoHanded(a_object)) {
			hand = a_hand == 1 ? 1 : 0;
		}
		std::scoped_lock lock(g_lockLock);
		auto&            list = g_locks[a_actor->GetFormID()];
		std::erase_if(list, [&](const Lock& l) {
			return Conflicts(a_object, hand, RE::TESForm::LookupByID(l.base), l.hand);
		});
		list.push_back({ a_object->GetFormID(), hand });
	}

	void RemoveLock(RE::Actor* a_actor, RE::TESBoundObject* a_object)
	{
		std::scoped_lock lock(g_lockLock);
		const auto       it = g_locks.find(a_actor->GetFormID());
		if (it != g_locks.end()) {
			std::erase_if(it->second, [&](const Lock& l) { return l.base == a_object->GetFormID(); });
			if (it->second.empty()) {
				g_locks.erase(it);
			}
		}
	}

	bool HasLocks(RE::FormID a_actor)
	{
		std::scoped_lock lock(g_lockLock);
		return g_locks.contains(a_actor);
	}

	void MarkOwn(RE::FormID a_actor)
	{
		std::scoped_lock lock(g_lockLock);
		g_ownUntil[a_actor] = Clock::now() + 750ms;
	}

	void ScheduleCheck(RE::FormID a_actor, std::chrono::milliseconds a_delay)
	{
		std::scoped_lock lock(g_lockLock);
		if (!g_locks.contains(a_actor)) {
			return;
		}
		const auto when = Clock::now() + a_delay;
		auto [it, added] = g_checkAt.try_emplace(a_actor, when);
		if (!added && it->second > when) {
			it->second = when;
		}
	}

	bool IsWornBy(RE::Actor* a_actor, RE::TESBoundObject* a_object, int a_hand)
	{
		if (a_object->IsWeapon() || IsTorch(a_object)) {
			if (IsTwoHanded(a_object)) {
				return a_actor->GetEquippedObject(false) == a_object;
			}
			return a_actor->GetEquippedObject(a_hand == 1) == a_object;
		}
		const auto entry = FindEntry(a_actor, a_object);
		return entry && entry->IsWorn();
	}

	// Weapons, ammo and torches: the combat AI picks between melee and bow, so these locks wait for combat to end.
	bool IsHandGear(const RE::TESForm* a_form)
	{
		return a_form && (a_form->IsWeapon() || a_form->IsAmmo() || IsTorch(a_form));
	}

	bool WaitsForCombat(RE::Actor* a_actor, const RE::TESForm* a_form)
	{
		return !g_settings.lockWeaponsInCombat && IsHandGear(a_form) && a_actor->IsInCombat();
	}

	// Main thread: put locked gear back on.
	void EnforceLocks(RE::Actor* a_actor)
	{
		if (!a_actor || !a_actor->Is3DLoaded()) {
			return;
		}
		if (const auto why = SkipReason(a_actor); !why.empty() && why != "not a follower") {
			Verbose("Locks of {}: skipped ({})", Describe(a_actor), why);
			return;
		}
		std::vector<Lock> locks;
		{
			std::scoped_lock lock(g_lockLock);
			const auto       it = g_locks.find(a_actor->GetFormID());
			if (it == g_locks.end()) {
				return;
			}
			locks = it->second;
		}
		const auto equipMgr = RE::ActorEquipManager::GetSingleton();
		for (const auto& l : locks) {
			const auto object = RE::TESForm::LookupByID<RE::TESBoundObject>(l.base);
			const auto entry = object ? FindEntry(a_actor, object) : nullptr;
			if (!entry || entry->countDelta <= 0) {
				Verbose("Lock dropped: {} no longer has {}", Describe(a_actor), Describe(object));
				if (object) {
					RemoveLock(a_actor, object);
				}
				continue;
			}
			if (IsWornBy(a_actor, object, l.hand)) {
				continue;
			}
			if (WaitsForCombat(a_actor, object)) {
				Verbose("{} is fighting: {} stays as the AI chose until combat ends", Describe(a_actor), Describe(object));
				continue;
			}
			RE::ExtraDataList* xList = nullptr;
			if (entry->extraLists) {
				for (const auto x : *entry->extraLists) {
					if (x && !IsWornList(x)) {
						xList = x;
						break;
					}
				}
			}
			const auto count = object->IsAmmo() ? entry->countDelta : 1;
			logger::info("Putting locked {} back on {}", Describe(object), Describe(a_actor));
			MarkOwn(a_actor->GetFormID());
			equipMgr->EquipObject(a_actor, object, xList, count, HandSlot(object, l.hand), false, !IsHandGear(object) || g_settings.lockWeaponsInCombat, false, false);
		}
	}

	void DrainMain()
	{
		std::vector<std::function<void()>> work;
		{
			std::scoped_lock lock(g_queueLock);
			work.swap(g_queue);
		}
		for (auto& fn : work) {
			fn();
		}

		std::vector<RE::FormID> due;
		{
			std::scoped_lock lock(g_lockLock);
			const auto       now = Clock::now();
			for (auto it = g_checkAt.begin(); it != g_checkAt.end() && due.size() < 2;) {
				if (it->second <= now) {
					due.push_back(it->first);
					it = g_checkAt.erase(it);
				} else {
					++it;
				}
			}
		}
		for (const auto id : due) {
			EnforceLocks(RE::TESForm::LookupByID<RE::Actor>(id));
		}
	}

	struct PlayerUpdateHook
	{
		static void thunk(RE::PlayerCharacter* a_this, float a_delta)
		{
			func(a_this, a_delta);
			DrainMain();
		}
		static inline REL::Relocation<decltype(thunk)> func;
	};

	void InstallMainThreadHook()
	{
		// VR adds two virtuals before Update, so it moves from 0xAD to 0xAF there (same as FollowerOutfitUnlock).
		const std::size_t               index = REL::Module::IsVR() ? 0xAF : 0xAD;
		REL::Relocation<std::uintptr_t> vtbl{ RE::VTABLE_PlayerCharacter[0] };
		PlayerUpdateHook::func = vtbl.write_vfunc(index, PlayerUpdateHook::thunk);
		logger::info("Hooked PlayerCharacter::Update (vtable slot {:#X})", index);
	}

	// ---- Favorites ----------------------------------------------------------------------------

	std::mutex                                                     g_lock;
	std::unordered_map<RE::FormID, std::unordered_set<RE::FormID>> g_favorites;  // follower ref -> item bases

	bool ToggleFavorite(RE::FormID a_actor, RE::FormID a_item)
	{
		std::scoped_lock lock(g_lock);
		auto&            set = g_favorites[a_actor];
		if (set.erase(a_item)) {
			if (set.empty()) {
				g_favorites.erase(a_actor);
			}
			return false;
		}
		set.insert(a_item);
		return true;
	}

	// ---- Combat weapon choice -------------------------------------------------------------------
	// The combat AI scores every weapon it carries (CombatInventoryItem::CalculateScore) and uses the best
	// one for melee and for range. Locked and favorite items of a follower win their category; with
	// bNoBowWithoutPreference a follower given a melee weapon but no bow keeps fighting in melee.

	enum class Kind
	{
		kMelee,
		kRanged,
		kOther  // shield, torch, one-handed block
	};

	Kind KindOf(const RE::TESForm* a_form)
	{
		const auto weapon = a_form ? a_form->As<RE::TESObjectWEAP>() : nullptr;
		if (!weapon || weapon->IsStaff()) {
			return Kind::kOther;
		}
		return weapon->IsBow() || weapon->IsCrossbow() ? Kind::kRanged : Kind::kMelee;
	}

	struct Preference
	{
		std::unordered_set<RE::FormID> locked;     // equipped with a mouse click: first choice
		std::unordered_set<RE::FormID> favorites;  // F list: "allowed gear", second choice
		bool                           melee = false;
		bool                           ranged = false;
	};

	std::optional<Preference> GetPreference(RE::FormID a_actor)
	{
		Preference pref;
		{
			std::scoped_lock lock(g_lockLock);
			if (const auto it = g_locks.find(a_actor); it != g_locks.end()) {
				for (const auto& l : it->second) {
					pref.locked.insert(l.base);
				}
			}
		}
		{
			std::scoped_lock lock(g_lock);
			if (const auto it = g_favorites.find(a_actor); it != g_favorites.end()) {
				pref.favorites.insert(it->second.begin(), it->second.end());
			}
		}
		if (pref.locked.empty() && pref.favorites.empty()) {
			return std::nullopt;
		}
		for (const auto* set : { &pref.locked, &pref.favorites }) {
			for (const auto id : *set) {
				const auto kind = KindOf(RE::TESForm::LookupByID(id));
				pref.melee |= kind == Kind::kMelee;
				pref.ranged |= kind == Kind::kRanged;
			}
		}
		return pref;
	}

	// Priority: locked (mouse-equipped) > favorites > anything else in the bag, within one kind (melee / ranged).
	// Chosen items keep their own score, so spells (scored separately) still compete normally: with no chosen
	// bow and the target out of reach, a ranged spell wins; a demoted bag bow is only used when no spell fits
	// or magicka runs out. No item is ever boosted above its own score (a big boost made the AI ignore spells
	// and put the one sword in both hands).
	float AdjustScore(RE::CombatInventoryItem* a_item, RE::CombatController* a_controller, float a_score)
	{
		if (!g_settings.combatPreference || !a_item || !a_item->item || !a_controller || a_score <= 0.0f) {
			return a_score;
		}
		const auto actor = a_controller->attackerHandle.get();
		if (!actor || actor.get() == RE::PlayerCharacter::GetSingleton() || !actor->IsPlayerTeammate()) {
			return a_score;
		}
		const auto pref = GetPreference(actor->GetFormID());
		if (!pref) {
			return a_score;
		}
		const auto id = a_item->item->GetFormID();
		const auto kind = KindOf(a_item->item);
		if (kind == Kind::kOther || pref->locked.contains(id)) {
			return a_score;
		}
		bool lockedOfKind = false;
		for (const auto l : pref->locked) {
			lockedOfKind |= KindOf(RE::TESForm::LookupByID(l)) == kind;
		}
		if (pref->favorites.contains(id)) {
			return lockedOfKind ? a_score * 0.1f : a_score;
		}
		const bool chosenOfKind = kind == Kind::kMelee ? pref->melee : pref->ranged;
		if (chosenOfKind || (kind == Kind::kRanged && g_settings.noBowWithoutPreference && pref->melee)) {
			return a_score * 0.01f;
		}
		return a_score;
	}

	template <std::size_t N>
	struct ScoreHook
	{
		static float thunk(RE::CombatInventoryItem* a_this, RE::CombatController* a_controller)
		{
			return AdjustScore(a_this, a_controller, func(a_this, a_controller));
		}
		static inline REL::Relocation<decltype(thunk)> func;
	};

	template <std::size_t N>
	void HookScore(const std::array<REL::VariantID, 1>& a_vtable, const char* a_name)
	{
		REL::Relocation<std::uintptr_t> vtbl{ a_vtable[0] };
		ScoreHook<N>::func = vtbl.write_vfunc(0x0C, ScoreHook<N>::thunk);
		logger::info("Hooked {}::CalculateScore", a_name);
	}

	void InstallScoreHooks()
	{
		HookScore<0>(RE::VTABLE_CombatInventoryItemMelee, "CombatInventoryItemMelee");
		HookScore<1>(RE::VTABLE_CombatInventoryItemRanged, "CombatInventoryItemRanged");
		HookScore<2>(RE::VTABLE_CombatInventoryItemShield, "CombatInventoryItemShield");
		HookScore<3>(RE::VTABLE_CombatInventoryItemOneHandedBlock, "CombatInventoryItemOneHandedBlock");
		HookScore<4>(RE::VTABLE_CombatInventoryItemTorch, "CombatInventoryItemTorch");
	}

	// ---- The follower trade menu ------------------------------------------------------------

	struct Selection
	{
		RE::ObjectRefHandle      follower;
		RE::ObjectRefHandle      owner;  // whose list the row is in (follower or player)
		RE::TESBoundObject*      object = nullptr;
		const RE::ExtraDataList* xList = nullptr;  // only compared, never dereferenced later
		std::int32_t             count = 0;
		bool                     quest = false;
	};

	RE::ObjectRefHandle g_follower;  // follower of the open trade menu, set while it is open

	RE::Actor* CurrentFollower()
	{
		const auto ref = g_follower.get();
		const auto actor = ref ? ref->As<RE::Actor>() : nullptr;
		return actor && SkipReason(actor).empty() ? actor : nullptr;
	}

	// UI thread: the highlighted row of the open container menu.
	std::optional<Selection> GetSelection()
	{
		const auto actor = CurrentFollower();
		const auto menu = RE::UI::GetSingleton()->GetMenu<RE::ContainerMenu>();
		const auto list = menu ? menu->GetRuntimeData().itemList : nullptr;
		const auto item = list ? list->GetSelectedItem() : nullptr;
		const auto entry = item ? item->data.objDesc : nullptr;
		if (!actor || !entry || !entry->GetObject()) {
			return std::nullopt;
		}
		Selection sel;
		sel.follower = static_cast<RE::TESObjectREFR*>(actor)->GetHandle();
		if (const auto owner = RE::TESObjectREFR::LookupByHandle(item->data.owner)) {
			sel.owner = owner->GetHandle();
		}
		sel.object = entry->GetObject();
		sel.count = entry->countDelta;
		sel.quest = entry->IsQuestObject();
		if (entry->extraLists) {
			for (const auto xList : *entry->extraLists) {
				if (xList) {
					sel.xList = xList;
					break;
				}
			}
		}
		return sel;
	}

	// Main thread: what an equip key does on the selected row.
	void DoEquip(const Selection& a_sel, int a_hand)
	{
		const auto followerRef = a_sel.follower.get();
		const auto follower = followerRef ? followerRef->As<RE::Actor>() : nullptr;
		const auto player = RE::PlayerCharacter::GetSingleton();
		const auto ownerRef = a_sel.owner.get();
		if (!follower || !ownerRef || !a_sel.object) {
			return;
		}
		const auto object = a_sel.object;
		const auto equipMgr = RE::ActorEquipManager::GetSingleton();
		const auto slot = HandSlot(object, a_hand);

		if (ownerRef.get() == follower) {
			const auto entry = FindEntry(follower, object);
			const auto xList = ResolveList(entry, a_sel.xList);
			const bool worn = xList ? IsWornList(xList) : (entry && entry->IsWorn());
			if (worn) {
				const bool left = xList ? xList->HasType(RE::ExtraDataType::kWornLeft) : (entry && entry->IsWorn(true));
				const auto wornSlot = HandSlot(object, left ? 1 : 0);
				Verbose("Unequip {} from {}", Describe(object), Describe(follower));
				RemoveLock(follower, object);
				MarkOwn(follower->GetFormID());
				equipMgr->UnequipObject(follower, object, xList, 1, wornSlot, false, false, true, false);
			} else {
				const auto count = object->IsAmmo() ? std::max(1, a_sel.count) : 1;
				Verbose("Equip {} on {} (hand {})", Describe(object), Describe(follower), a_hand);
				AddLock(follower, object, a_hand);
				MarkOwn(follower->GetFormID());
				equipMgr->EquipObject(follower, object, xList, count, slot, false, !IsHandGear(object) || g_settings.lockWeaponsInCombat, true, false);
			}
			RefreshMenu(follower);
			return;
		}

		if (ownerRef.get() != player) {
			return;
		}
		if (a_sel.quest) {
			Notify("Quest items can't be given this way.");
			return;
		}
		const auto pEntry = FindEntry(player, object);
		const auto pList = ResolveList(pEntry, a_sel.xList);
		const auto sig = GetSignature(pList);
		const auto count = object->IsAmmo() ? std::max(1, a_sel.count) : 1;
		Verbose("Give {} x{} to {} and equip (hand {})", Describe(object), count, Describe(follower), a_hand);
		player->RemoveItem(object, count, RE::ITEM_REMOVE_REASON::kStoreInContainer, pList, follower);
		const auto given = FindGivenCopy(follower, object, sig);
		AddLock(follower, object, a_hand);
		MarkOwn(follower->GetFormID());
		equipMgr->EquipObject(follower, object, given, count, slot, false, !IsHandGear(object) || g_settings.lockWeaponsInCombat, true, false);
		RefreshMenu(player);
	}

	// Main thread: add / remove the follower's item in their favorites.
	void DoFavorite(const Selection& a_sel)
	{
		const auto followerRef = a_sel.follower.get();
		if (!followerRef || a_sel.owner.get().get() != followerRef.get() || !a_sel.object) {
			return;
		}
		const bool added = ToggleFavorite(followerRef->GetFormID(), a_sel.object->GetFormID());
		Verbose("{} {} favorites: {}", Describe(followerRef.get()), added ? "added to" : "removed from", Describe(a_sel.object));
		Notify(std::format("{} {} {}'s favorites", a_sel.object->GetName(), added ? "added to" : "removed from", followerRef->GetName()));
		RefreshMenu(followerRef.get());
	}

	// Soul points a filled gem gives (vanilla values).
	float SoulPoints(RE::SOUL_LEVEL a_level)
	{
		switch (a_level) {
		case RE::SOUL_LEVEL::kPetty:
			return 250.0f;
		case RE::SOUL_LEVEL::kLesser:
			return 500.0f;
		case RE::SOUL_LEVEL::kCommon:
			return 1000.0f;
		case RE::SOUL_LEVEL::kGreater:
			return 2000.0f;
		case RE::SOUL_LEVEL::kGrand:
			return 3000.0f;
		default:
			return 0.0f;
		}
	}

	struct GemChoice
	{
		RE::FormID     gem = 0;
		RE::SOUL_LEVEL soul = RE::SOUL_LEVEL::kNone;
		bool           extra = false;  // soul stored on the inventory item (player-filled gem)
		std::int32_t   count = 0;
		float          points = 0.0f;
	};

	struct PendingCharge
	{
		Selection              sel;
		float                  current = 0.0f;
		float                  max = 0.0f;
		std::vector<GemChoice> gems;
	};

	std::mutex                   g_chargeLock;
	std::optional<PendingCharge> g_pendingCharge;

	const char* SoulName(RE::SOUL_LEVEL a_level)
	{
		switch (a_level) {
		case RE::SOUL_LEVEL::kPetty:
			return "Petty";
		case RE::SOUL_LEVEL::kLesser:
			return "Lesser";
		case RE::SOUL_LEVEL::kCommon:
			return "Common";
		case RE::SOUL_LEVEL::kGreater:
			return "Greater";
		case RE::SOUL_LEVEL::kGrand:
			return "Grand";
		default:
			return "";
		}
	}

	// The follower's weapon extra list with its charge, or nullptr when there is nothing to recharge.
	RE::ExtraDataList* ChargeInfo(RE::Actor* a_actor, const Selection& a_sel, float& a_current, float& a_max)
	{
		const auto weapon = a_sel.object ? a_sel.object->As<RE::TESObjectWEAP>() : nullptr;
		const auto entry = weapon ? FindEntry(a_actor, weapon) : nullptr;
		const auto xList = ResolveList(entry, a_sel.xList);
		if (!xList) {
			return nullptr;  // no extra data = base enchantment never used: full
		}
		a_max = 0.0f;
		if (const auto xEnch = xList->GetByType<RE::ExtraEnchantment>(); xEnch && xEnch->enchantment) {
			a_max = xEnch->charge;
		} else if (weapon->formEnchanting) {
			a_max = weapon->amountofEnchantment;
		}
		const auto xCharge = xList->GetByType<RE::ExtraCharge>();
		if (a_max <= 0.0f || !xCharge) {
			return nullptr;
		}
		a_current = xCharge->charge;
		return xList;
	}

	std::vector<GemChoice> ListSoulGems()
	{
		std::vector<GemChoice> gems;
		auto                   add = [&](RE::TESSoulGem* a_gem, RE::SOUL_LEVEL a_soul, bool a_extra, std::int32_t a_count) {
			if (a_count <= 0 || SoulPoints(a_soul) <= 0.0f) {
				return;
			}
			for (auto& g : gems) {
				if (g.gem == a_gem->GetFormID() && g.soul == a_soul && g.extra == a_extra) {
					g.count += a_count;
					return;
				}
			}
			gems.push_back({ a_gem->GetFormID(), a_soul, a_extra, a_count, SoulPoints(a_soul) });
		};
		const auto changes = RE::PlayerCharacter::GetSingleton()->GetInventoryChanges();
		if (!changes || !changes->entryList) {
			return gems;
		}
		for (const auto e : *changes->entryList) {
			const auto gem = e && e->GetObject() ? e->GetObject()->As<RE::TESSoulGem>() : nullptr;
			if (!gem || gem->HasKeywordString("ReusableSoulGem"sv)) {
				continue;  // Azura's Star and the like: vanilla charging empties them, not handled here
			}
			std::int32_t withExtra = 0;
			if (e->extraLists) {
				for (const auto l : *e->extraLists) {
					if (l) {
						withExtra += l->GetCount();
						if (l->GetSoulLevel() > RE::SOUL_LEVEL::kNone) {
							add(gem, l->GetSoulLevel(), true, l->GetCount());
						} else if (gem->GetContainedSoul() > RE::SOUL_LEVEL::kNone) {
							add(gem, gem->GetContainedSoul(), false, l->GetCount());
						}
					}
				}
			}
			if (gem->GetContainedSoul() > RE::SOUL_LEVEL::kNone) {
				add(gem, gem->GetContainedSoul(), false, e->countDelta - withExtra);
			}
		}
		std::ranges::sort(gems, {}, &GemChoice::points);
		return gems;
	}

	void ShowGemList();

	// Main thread: the charge key on the follower's weapon -> show the player's soul gems on the item card.
	void PrepareRecharge(const Selection& a_sel)
	{
		const auto followerRef = a_sel.follower.get();
		const auto follower = followerRef ? followerRef->As<RE::Actor>() : nullptr;
		if (!follower || a_sel.owner.get().get() != followerRef.get() || !a_sel.object || !a_sel.object->IsWeapon()) {
			return;
		}
		PendingCharge pending{ a_sel };
		if (!ChargeInfo(follower, a_sel, pending.current, pending.max)) {
			return;  // not enchanted, or full (no charge data)
		}
		if (pending.current >= pending.max - 0.5f) {
			Notify(std::format("{} is already fully charged", a_sel.object->GetName()));
			return;
		}
		pending.gems = ListSoulGems();
		if (pending.gems.empty()) {
			Notify("You have no filled soul gem");
			return;
		}
		{
			std::scoped_lock lock(g_chargeLock);
			g_pendingCharge = std::move(pending);
		}
		SKSE::GetTaskInterface()->AddUITask([]() { ShowGemList(); });
	}

	// Main thread: the player picked a soul gem in the list.
	void ApplyRecharge(const PendingCharge& a_pending, const GemChoice& a_choice)
	{
		const auto followerRef = a_pending.sel.follower.get();
		const auto follower = followerRef ? followerRef->As<RE::Actor>() : nullptr;
		const auto gem = RE::TESForm::LookupByID<RE::TESSoulGem>(a_choice.gem);
		if (!follower || !gem) {
			return;
		}
		float current = 0.0f, max = 0.0f;
		const auto xList = ChargeInfo(follower, a_pending.sel, current, max);
		const auto xCharge = xList ? xList->GetByType<RE::ExtraCharge>() : nullptr;
		if (!xCharge) {
			return;
		}
		// Find one gem of that kind in the player's inventory.
		const auto         player = RE::PlayerCharacter::GetSingleton();
		const auto         entry = FindEntry(player, gem);
		RE::ExtraDataList* gemList = nullptr;
		bool               found = !a_choice.extra && entry;
		if (entry && entry->extraLists) {
			for (const auto l : *entry->extraLists) {
				if (!l) {
					continue;
				}
				const bool extraSoul = l->GetSoulLevel() > RE::SOUL_LEVEL::kNone;
				if (extraSoul == a_choice.extra && (!extraSoul || l->GetSoulLevel() == a_choice.soul)) {
					gemList = l;
					found = true;
					break;
				}
			}
		}
		if (!found) {
			return;
		}
		xCharge->charge = std::min(max, xCharge->charge + a_choice.points);
		player->RemoveItem(gem, 1, RE::ITEM_REMOVE_REASON::kRemove, gemList, nullptr);
		logger::info("Recharged {} of {} with {} ({}), now {}/{}", Describe(a_pending.sel.object), Describe(follower),
			Describe(gem), SoulName(a_choice.soul), xCharge->charge, max);
		RefreshMenu(follower);
	}

	// Card list press -> recharge with that gem.
	class GemPressHandler : public RE::GFxFunctionHandler
	{
	public:
		void Call(Params& a_params) override
		{
			int index = -1;
			if (a_params.argCount > 0 && a_params.args[0].IsObject()) {
				RE::GFxValue v;
				if (a_params.args[0].GetMember("index", &v) && v.IsNumber()) {
					index = static_cast<int>(v.GetNumber());
				}
			}
			std::optional<PendingCharge> pending;
			{
				std::scoped_lock lock(g_chargeLock);
				pending.swap(g_pendingCharge);
			}
			if (!pending || index < 0 || static_cast<std::size_t>(index) >= pending->gems.size()) {
				return;
			}
			const auto choice = pending->gems[index];
			QueueMain([p = std::move(*pending), choice]() { ApplyRecharge(p, choice); });
		}
	};

	GemPressHandler* g_gemHandler = nullptr;

	// UI thread: put the gem list on SkyUI's item card (same list the vanilla charge key shows).
	void ShowGemList()
	{
		std::optional<PendingCharge> pending;
		{
			std::scoped_lock lock(g_chargeLock);
			pending = g_pendingCharge;
		}
		const auto menu = RE::UI::GetSingleton()->GetMenu<RE::ContainerMenu>();
		const auto movie = menu ? menu->uiMovie : nullptr;
		RE::GFxValue card;
		if (!pending || !movie || !movie->GetVariable(&card, "_root.Menu_mc.itemCard") || !card.IsObject()) {
			return;
		}
		if (!card.HasMember("SG_gemListener")) {
			if (!g_gemHandler) {
				g_gemHandler = new GemPressHandler();
			}
			RE::GFxValue listener, fn;
			movie->CreateObject(&listener);
			movie->CreateFunction(&fn, g_gemHandler);
			listener.SetMember("onPress", fn);
			RE::GFxValue args[3];
			movie->CreateString(&args[0], "itemPress");
			args[1] = listener;
			movie->CreateString(&args[2], "onPress");
			card.Invoke("addEventListener", nullptr, args, 3);
			card.SetMember("SG_gemListener", listener);
		}
		RE::GFxValue items;
		movie->CreateArray(&items);
		for (const auto& g : pending->gems) {
			const auto   gem = RE::TESForm::LookupByID(g.gem);
			const auto   text = std::format("{} ({}) ({})", gem ? gem->GetName() : "?", SoulName(g.soul), g.count);
			RE::GFxValue entry, str;
			movie->CreateObject(&entry);
			movie->CreateString(&str, text.c_str());
			entry.SetMember("text", str);
			entry.SetMember("count", static_cast<double>(g.count));
			entry.SetMember("chargeAdded", static_cast<double>(std::min(100.0f, g.points / pending->max * 100.0f)));
			items.PushBack(entry);
		}
		RE::GFxValue info;
		movie->CreateObject(&info);
		info.SetMember("type", 14.0);  // Inventory.ICT_LIST
		info.SetMember("listItems", items);
		info.SetMember("currentCharge", static_cast<double>(pending->current / pending->max * 100.0f));
		if (!card.Invoke("__set__itemInfo", nullptr, &info, 1)) {
			card.SetMember("itemInfo", info);
		}
		Verbose("Soul gem list shown ({} kinds)", pending->gems.size());
	}

	// Replaces Menu_mc.AttemptEquip in SkyUI's ContainerMenu.swf while the follower trade menu is open.
	class AttemptEquipHandler : public RE::GFxFunctionHandler
	{
	public:
		void Call(Params& a_params) override
		{
			RE::GFxValue mc;
			if (a_params.movie) {
				a_params.movie->GetVariable(&mc, "_root.Menu_mc");
			}
			const bool ours = g_settings.equipKeys && CurrentFollower() && mc.IsObject();
			if (!ours) {
				CallOriginal(mc, a_params);
				return;
			}
			const int  hand = a_params.argCount > 0 && a_params.args[0].IsNumber() ? static_cast<int>(a_params.args[0].GetNumber()) : 0;
			const bool checkOverList = a_params.argCount > 1 && a_params.args[1].IsBool() ? a_params.args[1].GetBool() : true;

			// Same checks SkyUI makes: list visible, mouse over the list and over the selected row.
			RE::GFxValue arg(checkOverList);
			RE::GFxValue ok;
			if (mc.Invoke("shouldProcessItemsListInput", &ok, &arg, 1) && ok.IsBool() && !ok.GetBool()) {
				return;
			}
			if (mc.Invoke("confirmSelectedEntry", &ok) && ok.IsBool() && !ok.GetBool()) {
				return;
			}
			const auto sel = GetSelection();
			if (!sel) {
				return;
			}
			if (!IsEquippable(sel->object)) {
				Verbose("Equip key on {}: not equippable, nothing to do", Describe(sel->object));
				return;
			}
			Verbose("Equip key: hand {} on {}", hand, Describe(sel->object));
			SKSE::GetTaskInterface()->AddTask([s = *sel, hand]() { DoEquip(s, hand); });
		}

	private:
		static void CallOriginal(RE::GFxValue& a_mc, Params& a_params)
		{
			if (!a_mc.IsObject()) {
				return;
			}
			std::vector<RE::GFxValue> args(a_params.args, a_params.args + a_params.argCount);
			a_mc.Invoke("SG_AttemptEquip", nullptr, args.data(), args.size());
		}
	};

	AttemptEquipHandler* g_handler = nullptr;

	// Wraps Menu_mc.inventoryLists.InvalidateListData (the engine calls it after every list update):
	// rows of the follower's favorites get SkyUI's heart icon, then SkyUI's original runs.
	class InvalidateHandler : public RE::GFxFunctionHandler
	{
	public:
		void Call(Params& a_params) override
		{
			MarkFavorites();
			if (a_params.thisPtr && a_params.thisPtr->IsObject()) {
				std::vector<RE::GFxValue> args(a_params.args, a_params.args + a_params.argCount);
				a_params.thisPtr->Invoke("SG_InvalidateListData", a_params.retVal, args.data(), args.size());
			}
		}

	private:
		static void MarkFavorites()
		{
			const auto actor = CurrentFollower();
			const auto menu = RE::UI::GetSingleton()->GetMenu<RE::ContainerMenu>();
			const auto list = menu ? menu->GetRuntimeData().itemList : nullptr;
			if (!actor || !list || !g_settings.favorites) {
				return;
			}
			std::unordered_set<RE::FormID> favs;
			{
				std::scoped_lock lock(g_lock);
				const auto       it = g_favorites.find(actor->GetFormID());
				if (it == g_favorites.end()) {
					return;
				}
				favs = it->second;
			}
			const auto handle = static_cast<RE::TESObjectREFR*>(actor)->GetHandle().native_handle();
			for (const auto item : list->items) {
				const auto entry = item ? item->data.objDesc : nullptr;
				if (entry && entry->GetObject() && item->data.owner == handle && favs.contains(entry->GetObject()->GetFormID())) {
					item->obj.SetMember("favorite", true);
				}
			}
		}
	};

	InvalidateHandler* g_invalidateHandler = nullptr;


	// UI thread, right after the container menu opened.
	void PatchContainerMenu()
	{
		g_follower = {};
		if (RE::ContainerMenu::GetContainerMode() != RE::ContainerMenu::ContainerMode::kNPCMode) {
			return;
		}
		const auto target = RE::TESObjectREFR::LookupByHandle(RE::ContainerMenu::GetTargetRefHandle());
		const auto actor = target ? target->As<RE::Actor>() : nullptr;
		if (!actor) {
			return;
		}
		if (const auto why = SkipReason(actor); !why.empty()) {
			Verbose("Trade menu with {}: not handled ({})", Describe(actor), why);
			return;
		}
		const auto menu = RE::UI::GetSingleton()->GetMenu<RE::ContainerMenu>();
		const auto movie = menu ? menu->uiMovie : nullptr;
		RE::GFxValue mc;
		if (!movie || !movie->GetVariable(&mc, "_root.Menu_mc") || !mc.IsObject()) {
			logger::warn("Trade menu with {}: Menu_mc not found", Describe(actor));
			return;
		}
		g_follower = static_cast<RE::TESObjectREFR*>(actor)->GetHandle();
		if (!mc.HasMember("SG_AttemptEquip")) {
			RE::GFxValue original;
			if (!mc.GetMember("AttemptEquip", &original) || original.IsUndefined()) {
				logger::warn("Menu_mc.AttemptEquip not found (is SkyUI's ContainerMenu.swf in use?)");
				return;
			}
			mc.SetMember("SG_AttemptEquip", original);
			if (!g_handler) {
				g_handler = new AttemptEquipHandler();
			}
			RE::GFxValue fn;
			movie->CreateFunction(&fn, g_handler);
			mc.SetMember("AttemptEquip", fn);
		}
		RE::GFxValue lists;
		if (mc.GetMember("inventoryLists", &lists) && lists.IsObject() && !lists.HasMember("SG_InvalidateListData")) {
			RE::GFxValue original;
			if (lists.GetMember("InvalidateListData", &original) && !original.IsUndefined()) {
				lists.SetMember("SG_InvalidateListData", original);
				if (!g_invalidateHandler) {
					g_invalidateHandler = new InvalidateHandler();
				}
				RE::GFxValue fn;
				movie->CreateFunction(&fn, g_invalidateHandler);
				lists.SetMember("InvalidateListData", fn);
				lists.Invoke("InvalidateListData");  // hearts for the list already shown
			}
		}
		Verbose("Trade menu with {}: equip keys act on the follower", Describe(actor));
	}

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
			if (a_event && std::string_view(a_event->menuName.c_str()) == RE::ContainerMenu::MENU_NAME) {
				if (a_event->opening) {
					SKSE::GetTaskInterface()->AddUITask([]() { PatchContainerMenu(); });
				} else {
					if (const auto ref = g_follower.get()) {
						const auto id = ref->GetFormID();
						QueueMain([id]() { ScheduleCheck(id, 500ms); });
					}
					g_follower = {};
				}
			}
			return RE::BSEventNotifyControl::kContinue;
		}
	};

	// Favorite and charge keys. The container menu does nothing with them on the follower's side.
	class InputSink : public RE::BSTEventSink<RE::InputEvent*>
	{
	public:
		static InputSink* GetSingleton()
		{
			static InputSink singleton;
			return &singleton;
		}

		RE::BSEventNotifyControl ProcessEvent(RE::InputEvent* const* a_event, RE::BSTEventSource<RE::InputEvent*>*) override
		{
			if (!a_event || !g_follower || (!g_settings.favorites && !g_settings.recharge)) {
				return RE::BSEventNotifyControl::kContinue;
			}
			const auto events = RE::UserEvents::GetSingleton();
			const auto controls = RE::ControlMap::GetSingleton();
			for (auto e = *a_event; e; e = e->next) {
				const auto button = e->AsButtonEvent();
				if (!button || !button->IsDown()) {
					continue;
				}
				const auto& userEvent = button->QUserEvent();
				bool        favorite = g_settings.favorites && userEvent == events->yButton;
				bool        charge = false;
				if (g_settings.recharge) {
					// ChargeItem is bound in the Inventory context, not the item-menu one: compare the key itself.
					charge = userEvent == events->chargeItem ||
					         (controls && button->GetIDCode() == controls->GetMappedKey("ChargeItem"sv, button->GetDevice(), RE::UserEvents::INPUT_CONTEXT_ID::kInventory));
				}
				if (!favorite && !charge) {
					continue;
				}
				SKSE::GetTaskInterface()->AddUITask([favorite, charge]() {
					const auto sel = GetSelection();
					if (!sel || sel->owner.get().get() != sel->follower.get().get()) {
						return;  // the player's side keeps the vanilla favorite key
					}
					if (favorite) {
						SKSE::GetTaskInterface()->AddTask([s = *sel]() { DoFavorite(s); });
					}
					if (charge) {
						SKSE::GetTaskInterface()->AddTask([s = *sel]() { PrepareRecharge(s); });
					}
				});
			}
			return RE::BSEventNotifyControl::kContinue;
		}
	};

	// The AI or the engine changed a locked follower's gear -> verify shortly after.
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
			if (!a_event || !a_event->actor || a_event->actor.get() == RE::PlayerCharacter::GetSingleton()) {
				return RE::BSEventNotifyControl::kContinue;
			}
			const auto id = a_event->actor->GetFormID();
			QueueMain([id]() {
				{
					std::scoped_lock lock(g_lockLock);
					const auto       it = g_ownUntil.find(id);
					if (it != g_ownUntil.end() && Clock::now() < it->second) {
						return;  // our own equip
					}
				}
				if (HasLocks(id) && !RE::UI::GetSingleton()->IsMenuOpen(RE::ContainerMenu::MENU_NAME)) {
					ScheduleCheck(id, 1000ms);
				}
			});
			return RE::BSEventNotifyControl::kContinue;
		}
	};

	// Combat over -> the locked weapon goes back in hand.
	class CombatSink : public RE::BSTEventSink<RE::TESCombatEvent>
	{
	public:
		static CombatSink* GetSingleton()
		{
			static CombatSink singleton;
			return &singleton;
		}

		RE::BSEventNotifyControl ProcessEvent(const RE::TESCombatEvent* a_event, RE::BSTEventSource<RE::TESCombatEvent>*) override
		{
			if (a_event && a_event->actor && a_event->newState.get() == RE::ACTOR_COMBAT_STATE::kNone) {
				const auto id = a_event->actor->GetFormID();
				QueueMain([id]() { ScheduleCheck(id, 2000ms); });
			}
			return RE::BSEventNotifyControl::kContinue;
		}
	};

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
			if (a_event && a_event->loaded) {
				const auto id = a_event->formID;
				QueueMain([id]() { ScheduleCheck(id, 1500ms); });
			}
			return RE::BSEventNotifyControl::kContinue;
		}
	};

	// ---- Co-save ----------------------------------------------------------------------------

	void SaveLocks(SKSE::SerializationInterface* a_intfc)
	{
		std::scoped_lock lock(g_lockLock);
		if (!a_intfc->OpenRecord(kRecordLocks, kRecordVersion)) {
			return;
		}
		a_intfc->WriteRecordData(static_cast<std::uint32_t>(g_locks.size()));
		for (const auto& [actor, locks] : g_locks) {
			a_intfc->WriteRecordData(actor);
			a_intfc->WriteRecordData(static_cast<std::uint32_t>(locks.size()));
			for (const auto& l : locks) {
				a_intfc->WriteRecordData(l.base);
				a_intfc->WriteRecordData(static_cast<std::int32_t>(l.hand));
			}
		}
	}

	void LoadLocks(SKSE::SerializationInterface* a_intfc)
	{
		std::scoped_lock lock(g_lockLock);
		std::uint32_t    actors = 0;
		a_intfc->ReadRecordData(actors);
		for (std::uint32_t i = 0; i < actors; ++i) {
			RE::FormID    actor = 0, newActor = 0;
			std::uint32_t n = 0;
			a_intfc->ReadRecordData(actor);
			a_intfc->ReadRecordData(n);
			const bool keep = a_intfc->ResolveFormID(actor, newActor);
			for (std::uint32_t j = 0; j < n; ++j) {
				RE::FormID   base = 0, newBase = 0;
				std::int32_t hand = -1;
				a_intfc->ReadRecordData(base);
				a_intfc->ReadRecordData(hand);
				if (keep && a_intfc->ResolveFormID(base, newBase)) {
					g_locks[newActor].push_back({ newBase, hand });
				}
			}
		}
	}

	void OnSave(SKSE::SerializationInterface* a_intfc)
	{
		SaveLocks(a_intfc);
		std::scoped_lock lock(g_lock);
		if (!a_intfc->OpenRecord(kRecordFavorites, kRecordVersion)) {
			return;
		}
		const auto actors = static_cast<std::uint32_t>(g_favorites.size());
		a_intfc->WriteRecordData(actors);
		for (const auto& [actor, items] : g_favorites) {
			a_intfc->WriteRecordData(actor);
			const auto n = static_cast<std::uint32_t>(items.size());
			a_intfc->WriteRecordData(n);
			for (const auto item : items) {
				a_intfc->WriteRecordData(item);
			}
		}
	}

	void OnLoad(SKSE::SerializationInterface* a_intfc)
	{
		{
			std::scoped_lock lock(g_lockLock);
			g_locks.clear();
			g_checkAt.clear();
			g_ownUntil.clear();
		}
		std::scoped_lock lock(g_lock);
		g_favorites.clear();
		std::uint32_t type, version, length;
		while (a_intfc->GetNextRecordInfo(type, version, length)) {
			if (type == kRecordLocks && version == kRecordVersion) {
				LoadLocks(a_intfc);
				continue;
			}
			if (type != kRecordFavorites || version != kRecordVersion) {
				continue;
			}
			std::uint32_t actors = 0;
			a_intfc->ReadRecordData(actors);
			for (std::uint32_t i = 0; i < actors; ++i) {
				RE::FormID    actor = 0;
				std::uint32_t n = 0;
				a_intfc->ReadRecordData(actor);
				a_intfc->ReadRecordData(n);
				RE::FormID newActor = 0;
				const bool keep = a_intfc->ResolveFormID(actor, newActor);
				for (std::uint32_t j = 0; j < n; ++j) {
					RE::FormID item = 0, newItem = 0;
					a_intfc->ReadRecordData(item);
					if (keep && a_intfc->ResolveFormID(item, newItem)) {
						g_favorites[newActor].insert(newItem);
					}
				}
			}
		}
		logger::info("Loaded favorites for {} follower(s), locked gear for {}", g_favorites.size(), g_locks.size());
	}

	void OnRevert(SKSE::SerializationInterface*)
	{
		{
			std::scoped_lock lock(g_lockLock);
			g_locks.clear();
			g_checkAt.clear();
			g_ownUntil.clear();
		}
		std::scoped_lock lock(g_lock);
		g_favorites.clear();
		g_follower = {};
	}

	void OnMessage(SKSE::MessagingInterface::Message* a_msg)
	{
		if (a_msg->type == SKSE::MessagingInterface::kPostLoadGame) {
			std::vector<RE::FormID> ids;
			{
				std::scoped_lock lock(g_lockLock);
				for (const auto& [id, locks] : g_locks) {
					ids.push_back(id);
				}
			}
			for (const auto id : ids) {
				ScheduleCheck(id, 2000ms);
			}
		}
		if (a_msg->type == SKSE::MessagingInterface::kDataLoaded) {
			LookupOtherMods();
			RE::ScriptEventSourceHolder::GetSingleton()->AddEventSink<RE::TESEquipEvent>(EquipSink::GetSingleton());
			RE::ScriptEventSourceHolder::GetSingleton()->AddEventSink<RE::TESObjectLoadedEvent>(LoadedSink::GetSingleton());
			RE::ScriptEventSourceHolder::GetSingleton()->AddEventSink<RE::TESCombatEvent>(CombatSink::GetSingleton());
			RE::UI::GetSingleton()->AddEventSink<RE::MenuOpenCloseEvent>(MenuSink::GetSingleton());
			RE::BSInputDeviceManager::GetSingleton()->AddEventSink<RE::InputEvent*>(InputSink::GetSingleton());
			logger::info("Event sinks registered");
		}
	}
}

SKSEPluginInfo(
	.Version = REL::Version{ 0, 3, 1, 0 },
	.Name = "SimpleGearing"sv,
	.Author = "CorpseK"sv,
	.RuntimeCompatibility = SKSE::VersionIndependence::AddressLibrary)

SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
	SKSE::Init(a_skse);
	SetupLog();
	logger::info("SimpleGearing 0.3.1 loading (game {}{})", a_skse->RuntimeVersion().string(), REL::Module::IsVR() ? ", VR" : "");
	g_settings.Load();
	InstallMainThreadHook();
	InstallScoreHooks();

	const auto serialization = SKSE::GetSerializationInterface();
	serialization->SetUniqueID(kSerializationID);
	serialization->SetSaveCallback(OnSave);
	serialization->SetLoadCallback(OnLoad);
	serialization->SetRevertCallback(OnRevert);

	SKSE::GetMessagingInterface()->RegisterListener(OnMessage);
	return true;
}
