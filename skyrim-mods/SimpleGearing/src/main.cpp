// SimpleGearing
//
// Trade menu with a real follower: the game's own item-menu controls act on the follower.
//   - Equip keys (LeftEquip / RightEquip: mouse right/left click, LT/RT on a gamepad, whatever the
//     player bound to Left/Right Attack) equip the selected item on the follower, in that hand.
//       * follower's item: equip it, or take it off if it is already worn
//       * player's item:   give it to the follower and equip it at once
//   - Take / give stays on Activate (E), unchanged.
//   - Favorite key (YButton, F by default) on the follower's item: add / remove it from that
//     follower's favorites list (kept in the SKSE co-save).
//   - Charge key (ChargeItem, T by default) on the follower's enchanted weapon: recharge it with
//     one of the player's filled soul gems.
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

#include <spdlog/sinks/basic_file_sink.h>

#include <algorithm>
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
	constexpr std::uint32_t kRecordVersion = 1;

	// ---- Settings ---------------------------------------------------------------------------

	struct Settings
	{
		bool verbose = false;
		bool equipKeys = true;
		bool favorites = true;
		bool recharge = true;
		bool notify = true;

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
			logger::info("Settings: equipKeys={} favorites={} recharge={} notify={} verbose={}", equipKeys, favorites, recharge, notify, verbose);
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
			}
		});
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
				equipMgr->UnequipObject(follower, object, xList, 1, wornSlot, false, false, true, false);
			} else {
				const auto count = object->IsAmmo() ? std::max(1, a_sel.count) : 1;
				Verbose("Equip {} on {} (hand {})", Describe(object), Describe(follower), a_hand);
				equipMgr->EquipObject(follower, object, xList, count, slot, false, false, true, false);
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
		equipMgr->EquipObject(follower, object, given, count, slot, false, false, true, false);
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

	// Main thread: recharge the follower's enchanted weapon with one of the player's soul gems.
	void DoRecharge(const Selection& a_sel)
	{
		const auto followerRef = a_sel.follower.get();
		const auto weapon = a_sel.object ? a_sel.object->As<RE::TESObjectWEAP>() : nullptr;
		if (!followerRef || a_sel.owner.get().get() != followerRef.get() || !weapon) {
			return;
		}
		const auto entry = FindEntry(followerRef.get(), weapon);
		const auto xList = ResolveList(entry, a_sel.xList);
		if (!xList) {
			return;  // no extra data at all = not player-enchanted and never used: full charge
		}
		float maxCharge = 0.0f;
		if (const auto xEnch = xList->GetByType<RE::ExtraEnchantment>(); xEnch && xEnch->enchantment) {
			maxCharge = xEnch->charge;
		} else if (weapon->formEnchanting) {
			maxCharge = weapon->amountofEnchantment;
		}
		const auto xCharge = xList->GetByType<RE::ExtraCharge>();
		if (maxCharge <= 0.0f) {
			return;
		}
		if (!xCharge || xCharge->charge >= maxCharge - 0.5f) {
			Notify(std::format("{} is already fully charged", weapon->GetName()));
			return;
		}
		const float need = maxCharge - xCharge->charge;

		// Pick the smallest gem that fills it, else the biggest one. Reusable gems (Azura's Star) are skipped.
		const auto player = RE::PlayerCharacter::GetSingleton();
		const auto changes = player->GetInventoryChanges();
		RE::TESSoulGem*    bestGem = nullptr;
		RE::ExtraDataList* bestList = nullptr;
		float              bestPoints = 0.0f;
		auto               consider = [&](RE::TESSoulGem* a_gem, RE::ExtraDataList* a_list, float a_points) {
			if (a_points <= 0.0f) {
				return;
			}
			const bool fills = a_points >= need;
			const bool bestFills = bestPoints >= need;
			if (!bestGem || (fills && (!bestFills || a_points < bestPoints)) || (!fills && !bestFills && a_points > bestPoints)) {
				bestGem = a_gem;
				bestList = a_list;
				bestPoints = a_points;
			}
		};
		if (changes && changes->entryList) {
			for (const auto e : *changes->entryList) {
				const auto gem = e && e->GetObject() ? e->GetObject()->As<RE::TESSoulGem>() : nullptr;
				if (!gem || gem->HasKeywordString("ReusableSoulGem"sv)) {
					continue;
				}
				std::int32_t withExtra = 0;
				if (e->extraLists) {
					for (const auto l : *e->extraLists) {
						if (l) {
							withExtra += l->GetCount();
							consider(gem, l, SoulPoints(l->GetSoulLevel()));
						}
					}
				}
				if (gem->GetContainedSoul() > RE::SOUL_LEVEL::kNone && e->countDelta > withExtra) {
					consider(gem, nullptr, SoulPoints(gem->GetContainedSoul()));
				}
			}
		}
		if (!bestGem) {
			Notify("You have no filled soul gem");
			return;
		}
		xCharge->charge = std::min(maxCharge, xCharge->charge + bestPoints);
		player->RemoveItem(bestGem, 1, RE::ITEM_REMOVE_REASON::kRemove, bestList, nullptr);
		Verbose("Recharged {} of {} with {} ({} points), now {}/{}", Describe(weapon), Describe(followerRef.get()),
			Describe(bestGem), bestPoints, xCharge->charge, maxCharge);
		Notify(std::format("{} recharged", weapon->GetName()));
		RefreshMenu(followerRef.get());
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
						SKSE::GetTaskInterface()->AddTask([s = *sel]() { DoRecharge(s); });
					}
				});
			}
			return RE::BSEventNotifyControl::kContinue;
		}
	};

	// ---- Co-save ----------------------------------------------------------------------------

	void OnSave(SKSE::SerializationInterface* a_intfc)
	{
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
		std::scoped_lock lock(g_lock);
		g_favorites.clear();
		std::uint32_t type, version, length;
		while (a_intfc->GetNextRecordInfo(type, version, length)) {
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
		logger::info("Loaded favorites for {} follower(s)", g_favorites.size());
	}

	void OnRevert(SKSE::SerializationInterface*)
	{
		std::scoped_lock lock(g_lock);
		g_favorites.clear();
		g_follower = {};
	}

	void OnMessage(SKSE::MessagingInterface::Message* a_msg)
	{
		if (a_msg->type == SKSE::MessagingInterface::kDataLoaded) {
			LookupOtherMods();
			RE::UI::GetSingleton()->AddEventSink<RE::MenuOpenCloseEvent>(MenuSink::GetSingleton());
			RE::BSInputDeviceManager::GetSingleton()->AddEventSink<RE::InputEvent*>(InputSink::GetSingleton());
			logger::info("Event sinks registered");
		}
	}
}

SKSEPluginInfo(
	.Version = REL::Version{ 0, 1, 0, 0 },
	.Name = "SimpleGearing"sv,
	.Author = "CorpseK"sv,
	.RuntimeCompatibility = SKSE::VersionIndependence::AddressLibrary)

SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
	SKSE::Init(a_skse);
	SetupLog();
	logger::info("SimpleGearing 0.1.0 loading (game {}{})", a_skse->RuntimeVersion().string(), REL::Module::IsVR() ? ", VR" : "");
	g_settings.Load();

	const auto serialization = SKSE::GetSerializationInterface();
	serialization->SetUniqueID(kSerializationID);
	serialization->SetSaveCallback(OnSave);
	serialization->SetLoadCallback(OnLoad);
	serialization->SetRevertCallback(OnRevert);

	SKSE::GetMessagingInterface()->RegisterListener(OnMessage);
	return true;
}
