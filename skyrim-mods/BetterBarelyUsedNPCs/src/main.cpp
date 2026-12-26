// BetterBarelyUsedNPCs
//
// Lets the people of BetterBarelyUsedNPCs.esp level with the player. Their NPC records are only changed in
// memory, after all plugins are loaded, so the ESP needs no NPC record and any replacer keeps working.
//
// Some of them (Eisa, Selveni, Anska) take their stats from a leveled bandit or warlock. The game then
// gives the actor a merged copy of the NPC record, made when it was spawned, so that copy is updated too
// whenever the actor loads.
//
// Once one of them follows the player, whoever's dialogue line did it, they also get the courage to fight and
// to help: some are townspeople who flee from everything. That is a normal actor value change, kept in the save.
//
// No hooks and no hard-coded Address Library IDs: only CommonLib APIs.
//
// Config: Data/SKSE/Plugins/BetterBarelyUsedNPCs.ini

#include "RE/Skyrim.h"
#include "SKSE/SKSE.h"

#include <spdlog/sinks/basic_file_sink.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <filesystem>
#include <string>
#include <thread>

// Windows API headers must come after CommonLib.
#include <Windows.h>

using namespace std::literals;

namespace
{
	namespace logger = SKSE::log;

	using Flag = RE::ACTOR_BASE_DATA::Flag;
	using TemplateFlag = RE::ACTOR_BASE_DATA::TEMPLATE_USE_FLAG;

	void SetupLog()
	{
		auto logDir = logger::log_directory();
		if (!logDir) {
			return;
		}
		auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>((*logDir / "BetterBarelyUsedNPCs.log").string(), true);
		auto log = std::make_shared<spdlog::logger>("global", std::move(sink));
		log->set_level(spdlog::level::info);
		log->flush_on(spdlog::level::info);
		spdlog::set_default_logger(std::move(log));
		spdlog::set_pattern("[%H:%M:%S] [%l] %v");
	}

	struct Config
	{
		bool          scaleLevel = true;
		std::uint16_t maxLevel = 45;
		bool          makeProtected = true;
		bool          verbose = false;

		void Load()
		{
			const auto path = (std::filesystem::current_path() / "Data" / "SKSE" / "Plugins" / "BetterBarelyUsedNPCs.ini").string();
			const auto read = [&](const char* a_key, int a_default) {
				return static_cast<int>(GetPrivateProfileIntA("General", a_key, a_default, path.c_str()));
			};
			scaleLevel = read("bScaleLevel", 1) != 0;
			maxLevel = static_cast<std::uint16_t>(std::clamp(read("iMaxLevel", 45), 1, 1000));
			makeProtected = read("bProtected", 1) != 0;
			verbose = read("bVerboseLog", 0) != 0;
		}
	};

	Config g_config;
	bool   g_ready = false;

	constexpr auto          kSkyrim = "Skyrim.esm"sv;
	constexpr std::uint16_t kPlayerLevel = 1000;  // level field of a PC Level Mult NPC: 1000 = 1.0 x the player's level

	struct Person
	{
		const char*      name;
		RE::FormID       npc;
		std::uint16_t    minLevel;
		RE::FormID       templateClass;  // class their stats template would have given, 0 = has own stats
		std::string_view plugin = kSkyrim;
	};

	constexpr std::array kPeople{
		Person{ "Eisa Blackthorn", 0x0D001A, 6, 0x01CE17 },  // EncClassBanditMelee
		Person{ "Salma", 0x06CD5A, 3, 0 },
		Person{ "Selveni Nethri", 0x03A745, 6, 0x01CE14 },  // CombatMageConjurer
		Person{ "Anska", 0x0443F3, 6, 0x039D30 },           // EncClassBanditWizard
		Person{ "Erdi", 0x013271, 6, 0 },
		Person{ "Aduri Sarethi", 0x019BFF, 6, 0 },
		Person{ "Gemma Uriel", 0x014040, 4, 0 },
		Person{ "Endarie", 0x01326F, 6, 0 },
		Person{ "Angi", 0x0CAB2F, 10, 0 },
		Person{ "Lynly Star-Sung", 0x0136BC, 6, 0 },
		Person{ "Wujeeta", 0x013382, 6, 0 },
		Person{ "Narri", 0x013654, 4, 0 },
		Person{ "Niyya", 0x027E42, 4, 0, "Dragonborn.esm"sv },
	};

	// The NPC records of kPeople, in the same order. Filled once all plugins are loaded.
	std::array<const RE::TESForm*, kPeople.size()> g_records{};

	const Person* FindPerson(const RE::TESForm* a_npc)
	{
		if (!a_npc) {
			return nullptr;
		}
		const auto it = std::ranges::find(g_records, a_npc);
		return it != g_records.end() ? &kPeople[it - g_records.begin()] : nullptr;
	}

	// Safe to run again on a record that was already changed.
	void ScaleRecord(const Person& a_person, RE::TESNPC* a_npc)
	{
		auto& data = a_npc->actorData;
		if (g_config.makeProtected) {
			data.actorBaseFlags.set(Flag::kProtected);
		}
		if (!g_config.scaleLevel) {
			return;
		}

		if (a_person.templateClass != 0 && data.templateUseFlags.any(TemplateFlag::kStats)) {
			data.templateUseFlags.reset(TemplateFlag::kStats);
			if (const auto npcClass = RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESClass>(a_person.templateClass, kSkyrim)) {
				a_npc->npcClass = npcClass;
			}
		}

		if (data.actorBaseFlags.any(Flag::kPCLevelMult)) {
			// Already follows the player (vanilla Salma, or another mod): only ever raise the limit. 0 = no limit.
			if (data.calcLevelMax != 0) {
				data.calcLevelMax = (std::max)(data.calcLevelMax, g_config.maxLevel);
			}
		} else {
			data.level = kPlayerLevel;
			data.calcLevelMin = (std::min)(a_person.minLevel, g_config.maxLevel);
			data.calcLevelMax = g_config.maxLevel;
		}
		data.actorBaseFlags.set(Flag::kPCLevelMult, Flag::kAutoCalcStats);
	}

	void ScaleAllRecords(bool a_log)
	{
		const auto handler = RE::TESDataHandler::GetSingleton();
		for (std::size_t i = 0; i < kPeople.size(); ++i) {
			const auto& person = kPeople[i];
			const auto  npc = handler->LookupForm<RE::TESNPC>(person.npc, person.plugin);
			g_records[i] = npc;
			if (!npc) {
				logger::warn("{}: NPC record {:06X} not found", person.name, person.npc);
				continue;
			}
			ScaleRecord(person, npc);
			if (a_log) {
				const auto& data = npc->actorData;
				logger::info("{}: follows the player's level: {}, level field {}, from {} to {}, protected: {}", person.name,
					npc->HasPCLevelMult(), data.level, data.calcLevelMin, data.calcLevelMax, npc->IsProtected());
			}
		}
	}

	// Actors with a leveled template use a merged copy of their record; bring it in line with the original.
	void UpdateMergedCopy(RE::Actor* a_actor)
	{
		const auto extra = a_actor->extraList.GetByType<RE::ExtraLeveledCreature>();
		if (!extra || !extra->originalBase) {
			return;
		}
		const auto person = FindPerson(extra->originalBase);
		const auto original = person ? extra->originalBase->As<RE::TESNPC>() : nullptr;
		const auto copy = a_actor->GetActorBase();
		if (!original || !copy || copy == original) {
			return;
		}

		const auto& from = original->actorData;
		auto&       to = copy->actorData;
		if (g_config.makeProtected) {
			to.actorBaseFlags.set(Flag::kProtected);
		}
		if (g_config.scaleLevel) {
			to.actorBaseFlags.set(Flag::kPCLevelMult, Flag::kAutoCalcStats);
			to.templateUseFlags.reset(TemplateFlag::kStats);
			to.level = from.level;
			to.calcLevelMin = from.calcLevelMin;
			to.calcLevelMax = from.calcLevelMax;
			copy->npcClass = original->npcClass;
		}
		if (g_config.verbose) {
			logger::info("{} [{:08X}]: merged record {:08X} updated, level is now {}", person->name, a_actor->GetFormID(),
				copy->GetFormID(), a_actor->GetLevel());
		}
	}

	const Person* FindPerson(const RE::Actor& a_actor)
	{
		const auto extra = a_actor.extraList.GetByType<RE::ExtraLeveledCreature>();
		if (extra && extra->originalBase) {
			return FindPerson(extra->originalBase);
		}
		return FindPerson(a_actor.GetActorBase());
	}

	void MakeFollowerBrave(RE::Actor& a_actor)
	{
		if (!a_actor.IsPlayerTeammate()) {
			return;
		}
		const auto person = FindPerson(a_actor);
		if (!person) {
			return;
		}
		const auto values = a_actor.AsActorValueOwner();
		const auto raise = [&](RE::ActorValue a_value, float a_least, const char* a_name) {
			if (const auto now = values->GetBaseActorValue(a_value); now < a_least) {
				values->SetActorValue(a_value, a_least);
				logger::info("{} follows the player: {} raised from {} to {}", person->name, a_name, now, a_least);
			}
		};
		raise(RE::ActorValue::kConfidence, 3.0f, "confidence");  // brave
		raise(RE::ActorValue::kAssistance, 2.0f, "assistance");  // helps friends and allies
	}

	void CheckNearbyFollowers()
	{
		if (const auto lists = RE::ProcessLists::GetSingleton()) {
			for (const auto& handle : lists->highActorHandles) {
				if (const auto actor = handle.get()) {
					MakeFollowerBrave(*actor);
				}
			}
		}
	}

	// Someone may just have been recruited. The scripts that make them a follower finish shortly after the talk.
	class DialogueSink : public RE::BSTEventSink<RE::MenuOpenCloseEvent>
	{
	public:
		static DialogueSink* GetSingleton()
		{
			static DialogueSink singleton;
			return &singleton;
		}

		RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* a_event, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
		{
			if (a_event && !a_event->opening && a_event->menuName == RE::DialogueMenu::MENU_NAME) {
				std::thread([] {
					std::this_thread::sleep_for(2s);
					SKSE::GetTaskInterface()->AddTask(CheckNearbyFollowers);
				}).detach();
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
				if (const auto actor = RE::TESForm::LookupByID<RE::Actor>(a_event->formID)) {
					UpdateMergedCopy(actor);
					MakeFollowerBrave(*actor);
				}
			}
			return RE::BSEventNotifyControl::kContinue;
		}
	};

	void OnMessage(SKSE::MessagingInterface::Message* a_msg)
	{
		switch (a_msg->type) {
		case SKSE::MessagingInterface::kDataLoaded:
			if (!RE::TESDataHandler::GetSingleton()->LookupModByName("BetterBarelyUsedNPCs.esp"sv)) {
				logger::warn("BetterBarelyUsedNPCs.esp is not active, doing nothing");
				return;
			}
			g_config.Load();
			logger::info("bScaleLevel={} iMaxLevel={} bProtected={}", g_config.scaleLevel, g_config.maxLevel, g_config.makeProtected);
			ScaleAllRecords(true);
			RE::ScriptEventSourceHolder::GetSingleton()->AddEventSink<RE::TESObjectLoadedEvent>(LoadedSink::GetSingleton());
			RE::UI::GetSingleton()->AddEventSink<RE::MenuOpenCloseEvent>(DialogueSink::GetSingleton());
			g_ready = true;
			break;
		case SKSE::MessagingInterface::kPostLoadGame:
			// A save can bring back the old flags of an NPC record that a script once changed.
			if (g_ready) {
				ScaleAllRecords(false);
			}
			break;
		default:
			break;
		}
	}
}

SKSEPluginInfo(
	.Version = REL::Version{ 0, 6, 0, 0 },
	.Name = "BetterBarelyUsedNPCs"sv,
	.Author = "CorpseK"sv,
	.RuntimeCompatibility = SKSE::VersionIndependence::AddressLibrary)

SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
	SKSE::Init(a_skse);
	SetupLog();
	logger::info("BetterBarelyUsedNPCs loaded (game {})", REL::Module::get().version().string());
	SKSE::GetMessagingInterface()->RegisterListener(OnMessage);
	return true;
}
