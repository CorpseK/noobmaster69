// ShopDisplays - SKSE plugin (no ESP): buy the items a merchant has on display
// (swords on the wall, mead on the inn counter...) instead of stealing them.
//
// How: hook Activate / GetActivateText (vtable 0x37 / 0x4C) of the item base
// types. When the player activates an item whose pickup would be a crime and
// whose owner is a merchant (an NPC in a vendor faction, or the vendor faction
// itself) who is present, alive and not hostile:
//   - the crosshair shows "Buy" and the price,
//   - activating asks for confirmation, then moves the gold to the merchant's
//     chest (or the merchant), makes the player the owner of the item and runs
//     the normal pickup. No crime, no bounty.
// Nothing is added to the merchant's barter list, so it works for every
// displayed item, whatever the merchant has in stock.
//
// Config: Data/SKSE/Plugins/ShopDisplays.ini

#include "RE/Skyrim.h"
#include "SKSE/SKSE.h"

#include <spdlog/sinks/basic_file_sink.h>

#include <format>
#include <unordered_map>

// Windows API headers must come after CommonLib.
#include <Windows.h>

using namespace std::literals;

namespace
{
	void SetupLog()
	{
		auto logDir = SKSE::log::log_directory();
		if (!logDir) {
			return;
		}
		auto path = *logDir / "ShopDisplays.log";
		auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(path.string(), true);
		auto logger = std::make_shared<spdlog::logger>("global", std::move(sink));
		logger->set_level(spdlog::level::info);
		logger->flush_on(spdlog::level::info);
		spdlog::set_default_logger(std::move(logger));
		spdlog::set_pattern("[%H:%M:%S] [%l] %v");
	}

	constexpr RE::FormID kGold = 0x00000F;  // Skyrim.esm Gold001

	struct Config
	{
		float priceMult = 1.0f;
		bool useSpeech = true;
		bool confirm = true;
		bool requireMerchantPresent = true;
		bool verbose = false;

		void Load()
		{
			const auto path =
				(std::filesystem::current_path() / "Data" / "SKSE" / "Plugins" / "ShopDisplays.ini").string();
			char buf[64]{};
			GetPrivateProfileStringA("General", "fPriceMult", "", buf, sizeof(buf), path.c_str());
			if (buf[0] != '\0') {
				try {
					priceMult = std::max(0.0f, std::stof(buf));
				} catch (...) {
				}
			}
			auto readBool = [&](const char* a_key, bool a_default) {
				return GetPrivateProfileIntA("General", a_key, a_default ? 1 : 0, path.c_str()) != 0;
			};
			useSpeech = readBool("bUseSpeech", useSpeech);
			confirm = readBool("bConfirm", confirm);
			requireMerchantPresent = readBool("bRequireMerchantPresent", requireMerchantPresent);
			verbose = readBool("bVerboseLog", verbose);
		}
	};

	Config g_config;
	RE::TESObjectMISC* g_gold = nullptr;

	// --- Who sells this item? --------------------------------------------------
	struct Sale
	{
		RE::Actor* merchant = nullptr;       // the NPC we pay (may be null if not required)
		RE::TESFaction* vendor = nullptr;    // vendor faction (its chest gets the gold)
		std::int32_t count = 1;
		std::int32_t price = 0;
	};

	RE::TESFaction* VendorFactionOf(RE::TESNPC* a_npc)
	{
		if (!a_npc) {
			return nullptr;
		}
		for (auto& entry : a_npc->factions) {
			if (entry.faction && entry.rank >= 0 && entry.faction->IsVendor()) {
				return entry.faction;
			}
		}
		return nullptr;
	}

	// Living, non-hostile actor in the player's cell who owns the item (NPC owner) or
	// belongs to the owning faction.
	RE::Actor* FindMerchant(RE::TESForm* a_owner, RE::TESObjectCELL* a_cell)
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		auto* lists = RE::ProcessLists::GetSingleton();
		if (!lists || !player) {
			return nullptr;
		}
		auto* ownerNPC = a_owner->As<RE::TESNPC>();
		auto* ownerFaction = a_owner->As<RE::TESFaction>();

		RE::Actor* found = nullptr;
		lists->ForEachHighActor([&](RE::Actor* a_actor) {
			if (!a_actor || a_actor == player || a_actor->IsDead() || a_actor->GetParentCell() != a_cell ||
				a_actor->IsHostileToActor(player)) {
				return RE::BSContainer::ForEachResult::kContinue;
			}
			const bool owns = (ownerNPC && a_actor->GetActorBase() == ownerNPC) ||
			                  (ownerFaction && a_actor->IsInFaction(ownerFaction));
			if (owns) {
				found = a_actor;
				return RE::BSContainer::ForEachResult::kStop;
			}
			return RE::BSContainer::ForEachResult::kContinue;
		});
		return found;
	}

	std::int32_t ComputePrice(RE::TESBoundObject* a_item, std::int32_t a_count)
	{
		float mult = 1.0f;
		if (g_config.useSpeech) {
			// Vanilla barter formula: fBarterMax at Speech 0, fBarterMin at Speech 100.
			float barterMax = 3.3f;
			float barterMin = 2.0f;
			if (auto* gmsts = RE::GameSettingCollection::GetSingleton()) {
				if (auto* s = gmsts->GetSetting("fBarterMax")) {
					barterMax = s->GetFloat();
				}
				if (auto* s = gmsts->GetSetting("fBarterMin")) {
					barterMin = s->GetFloat();
				}
			}
			const float speech =
				RE::PlayerCharacter::GetSingleton()->AsActorValueOwner()->GetActorValue(RE::ActorValue::kSpeech);
			mult = barterMax - (barterMax - barterMin) * std::clamp(speech, 0.0f, 100.0f) / 100.0f;
		}
		const float value = static_cast<float>(std::max(1, a_item->GetGoldValue()));
		return std::max(1, static_cast<std::int32_t>(std::lround(value * mult * g_config.priceMult * a_count)));
	}

	// Returns true and fills a_sale if a_ref is a displayed item the player may buy.
	bool GetSale(RE::TESObjectREFR* a_ref, Sale& a_sale)
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!a_ref || !player || !g_gold) {
			return false;
		}
		auto* base = a_ref->GetBaseObject();
		if (!base || base == g_gold || a_ref->IsDisabled()) {
			return false;
		}
		// Only items the player would be stealing.
		if (!a_ref->IsCrimeToActivate()) {
			return false;
		}
		if (a_ref->extraList.HasQuestObjectAlias()) {
			return false;  // quest item: leave vanilla behavior
		}
		auto* owner = a_ref->GetOwner();
		if (!owner) {
			return false;
		}

		RE::TESFaction* vendor = nullptr;
		if (auto* faction = owner->As<RE::TESFaction>()) {
			vendor = faction->IsVendor() ? faction : nullptr;
		} else if (auto* npc = owner->As<RE::TESNPC>()) {
			vendor = VendorFactionOf(npc);
		}
		if (!vendor) {
			return false;  // owner is not a merchant (e.g. a private house)
		}

		RE::Actor* merchant = FindMerchant(owner, a_ref->GetParentCell());
		if (!merchant && g_config.requireMerchantPresent) {
			return false;
		}

		a_sale.merchant = merchant;
		a_sale.vendor = vendor;
		a_sale.count = std::max(1, a_ref->extraList.GetCount());
		a_sale.price = ComputePrice(base, a_sale.count);
		return true;
	}

	std::string ItemName(RE::TESObjectREFR* a_ref, std::int32_t a_count)
	{
		std::string name = a_ref->GetDisplayFullName();
		if (name.empty()) {
			name = a_ref->GetBaseObject()->GetName();
		}
		if (a_count > 1) {
			name += std::format(" ({})", a_count);
		}
		return name;
	}

	// --- Buying ----------------------------------------------------------------
	using ActivateFn = bool (*)(RE::TESBoundObject*, RE::TESObjectREFR*, RE::TESObjectREFR*, std::uint8_t,
		RE::TESBoundObject*, std::int32_t);
	// Original Activate per base form type.
	std::unordered_map<RE::FormType, ActivateFn> g_originalActivate;

	void CompletePurchase(RE::ObjectRefHandle a_handle)
	{
		auto ref = a_handle.get();
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!ref || !player) {
			return;
		}
		Sale sale;
		if (!GetSale(ref.get(), sale)) {
			SKSE::log::info("Purchase cancelled: item no longer for sale");
			return;
		}
		if (player->GetGoldAmount() < sale.price) {
			RE::SendHUDMessage::ShowHUDMessage("You don't have enough gold.");
			return;
		}

		// Pay: merchant chest of the vendor faction if it has one, else the merchant.
		RE::TESObjectREFR* payee = sale.vendor->vendorData.merchantContainer;
		if (!payee) {
			payee = sale.merchant;
		}
		player->RemoveItem(g_gold, sale.price, RE::ITEM_REMOVE_REASON::kRemove, nullptr, payee);

		// The item is the player's now: picking it up is no longer a crime.
		auto* base = ref->GetBaseObject();
		const auto name = ItemName(ref.get(), sale.count);
		ref->SetOwner(player->GetActorBase());

		const auto it = g_originalActivate.find(base->GetFormType());
		if (it != g_originalActivate.end()) {
			it->second(base, ref.get(), player, 0, base, sale.count);
		} else {
			player->PickUpObject(ref.get(), sale.count);
		}

		SKSE::log::info("Bought {:08X} '{}' x{} for {} gold (owner {:08X}, paid to {:08X})", ref->GetFormID(), name,
			sale.count, sale.price, sale.merchant ? sale.merchant->GetFormID() : 0, payee ? payee->GetFormID() : 0);
		RE::SendHUDMessage::ShowHUDMessage(std::format("Bought {} for {} gold.", name, sale.price).c_str());
	}

	class ConfirmCallback : public RE::IMessageBoxCallback
	{
	public:
		explicit ConfirmCallback(RE::ObjectRefHandle a_handle) :
			_handle(a_handle) {}

		void Run(std::uint8_t a_button) override
		{
			if (a_button != 0) {
				return;
			}
			const auto handle = _handle;
			SKSE::GetTaskInterface()->AddTask([handle]() { CompletePurchase(handle); });
		}

	private:
		RE::ObjectRefHandle _handle;
	};

	bool ShowConfirm(RE::TESObjectREFR* a_ref, const Sale& a_sale)
	{
		auto* factory = RE::MessageDataFactoryManager::GetSingleton();
		auto* strings = RE::InterfaceStrings::GetSingleton();
		auto* creator = factory && strings ? factory->GetCreator<RE::MessageBoxData>(strings->messageBoxData) : nullptr;
		auto* box = creator ? creator->Create() : nullptr;
		if (!box) {
			return false;
		}
		const auto gold = RE::PlayerCharacter::GetSingleton()->GetGoldAmount();
		box->bodyText = std::format("Buy {} for {} gold?\n(You have {} gold.)", ItemName(a_ref, a_sale.count),
			a_sale.price, gold).c_str();
		box->buttonText.push_back(RE::BSString("Buy"));
		box->buttonText.push_back(RE::BSString("Cancel"));
		box->cancelButtonIndex = 1;
		box->isCancellable = true;
		box->callback = RE::BSTSmartPointer<RE::IMessageBoxCallback>{ new ConfirmCallback(a_ref->GetHandle()) };
		RE::MessageBoxMenu::QueueMessage(box);
		return true;
	}

	// --- Hooks -------------------------------------------------------------------
	RE::TESObjectREFR* CrosshairRef()
	{
		if (auto* pick = RE::CrosshairPickData::GetSingleton()) {
			if (auto ref = pick->GetActiveTarget().get()) {
				return ref.get();
			}
		}
		return nullptr;
	}

	template <class T>
	struct ItemHooks
	{
		static bool Activate(RE::TESBoundObject* a_this, RE::TESObjectREFR* a_targetRef,
			RE::TESObjectREFR* a_activatorRef, std::uint8_t a_arg3, RE::TESBoundObject* a_object,
			std::int32_t a_targetCount)
		{
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (a_activatorRef && a_activatorRef == player && a_targetRef) {
				Sale sale;
				if (GetSale(a_targetRef, sale)) {
					if (g_config.verbose) {
						SKSE::log::info("Activate displayed {:08X} '{}' price {}", a_targetRef->GetFormID(),
							ItemName(a_targetRef, sale.count), sale.price);
					}
					if (player->GetGoldAmount() < sale.price) {
						RE::SendHUDMessage::ShowHUDMessage(
							std::format("You need {} gold to buy this.", sale.price).c_str());
						return true;
					}
					if (!g_config.confirm || !ShowConfirm(a_targetRef, sale)) {
						const auto handle = a_targetRef->GetHandle();
						SKSE::GetTaskInterface()->AddTask([handle]() { CompletePurchase(handle); });
					}
					return true;  // handled: no pickup, no theft
				}
			}
			return original(a_this, a_targetRef, a_activatorRef, a_arg3, a_object, a_targetCount);
		}

		static bool GetActivateText(RE::TESBoundObject* a_this, RE::TESObjectREFR* a_activator, RE::BSString& a_dst)
		{
			const bool result = text(a_this, a_activator, a_dst);
			auto* ref = CrosshairRef();
			Sale sale;
			if (ref && ref->GetBaseObject() == a_this && GetSale(ref, sale)) {
				a_dst = std::format("Buy ({} gold)\n{}", sale.price, ItemName(ref, sale.count)).c_str();
				return true;
			}
			return result;
		}

		static inline REL::Relocation<decltype(Activate)> original;
		static inline REL::Relocation<decltype(GetActivateText)> text;

		static void Install(std::string_view a_name)
		{
			REL::Relocation<std::uintptr_t> vt{ T::VTABLE[0] };
			original = vt.write_vfunc(0x37, Activate);
			text = vt.write_vfunc(0x4C, GetActivateText);
			g_originalActivate[T::FORMTYPE] = reinterpret_cast<ActivateFn>(original.address());
			SKSE::log::info("Hooked {}::Activate / GetActivateText", a_name);
		}
	};

	void InstallHooks()
	{
		ItemHooks<RE::TESObjectWEAP>::Install("TESObjectWEAP");
		ItemHooks<RE::TESObjectARMO>::Install("TESObjectARMO");
		ItemHooks<RE::TESAmmo>::Install("TESAmmo");
		ItemHooks<RE::TESObjectMISC>::Install("TESObjectMISC");
		ItemHooks<RE::TESSoulGem>::Install("TESSoulGem");
		ItemHooks<RE::TESKey>::Install("TESKey");
		ItemHooks<RE::AlchemyItem>::Install("AlchemyItem");
		ItemHooks<RE::IngredientItem>::Install("IngredientItem");
		ItemHooks<RE::TESObjectBOOK>::Install("TESObjectBOOK");
		ItemHooks<RE::ScrollItem>::Install("ScrollItem");
	}

	void OnMessage(SKSE::MessagingInterface::Message* a_msg)
	{
		if (a_msg->type != SKSE::MessagingInterface::kDataLoaded) {
			return;
		}
		g_gold = RE::TESForm::LookupByID<RE::TESObjectMISC>(kGold);
		g_config.Load();
		SKSE::log::info("Config: priceMult={} useSpeech={} confirm={} requireMerchantPresent={}", g_config.priceMult,
			g_config.useSpeech, g_config.confirm, g_config.requireMerchantPresent);
		if (!g_gold) {
			SKSE::log::error("Gold (Skyrim.esm 0000000F) not found - mod disabled");
			return;
		}
		InstallHooks();
	}
}

SKSEPluginInfo(
	.Version = REL::Version{ 0, 1, 0, 0 },
	.Name = "ShopDisplays"sv,
	.Author = "CorpseK"sv,
	.RuntimeCompatibility = SKSE::VersionIndependence::AddressLibrary)

SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
	SKSE::Init(a_skse);
	SetupLog();
	SKSE::log::info("ShopDisplays v0.1.0 loading (game {})", a_skse->RuntimeVersion().string());

	SKSE::GetMessagingInterface()->RegisterListener(OnMessage);
	return true;
}
