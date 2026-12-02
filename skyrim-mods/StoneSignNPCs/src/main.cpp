// StoneSignNPCs - SKSE plugin (no ESP): NPCs get one passive standing stone
// ability from "Andromeda - Unique Standing Stones of Skyrim", matching their
// class (warrior / mage / thief), like SPID would do.
//
// How (at kDataLoaded, in memory only, nothing is written to the save):
//  1. Collect the Andromeda abilities that are pure passive stat effects (every
//     effect is a Value Modifier / Peak Value Modifier / Dual Value Modifier).
//     Scripted, summon or other special effects are skipped. The plugin file is
//     also read from Data/ to find magic effects that carry Papyrus scripts
//     (VMAD): abilities using any of them are skipped too, so NPCs never run
//     the mod's scripts. Each ability is
//     put in a group from the actor values it changes: warrior, mage, thief, or
//     general.
//  2. For every humanoid NPC base record that passes the filters (level, not
//     unique / essential / follower / child, not a template-driven spell list),
//     a deterministic roll (same result every launch) of iChancePercent gives
//     it one ability of its class group (or a general one), added to the base
//     NPC's spell list.
//
// Config: Data/SKSE/Plugins/StoneSignNPCs.ini

#include "RE/Skyrim.h"
#include "SKSE/SKSE.h"

#include <spdlog/sinks/basic_file_sink.h>

#include <array>
#include <format>
#include <map>
#include <unordered_map>
#include <unordered_set>
#include <fstream>
#include <vector>

#include <zlib.h>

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
		auto path = *logDir / "StoneSignNPCs.log";
		auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(path.string(), true);
		auto logger = std::make_shared<spdlog::logger>("global", std::move(sink));
		logger->set_level(spdlog::level::info);
		logger->flush_on(spdlog::level::info);
		spdlog::set_default_logger(std::move(logger));
		spdlog::set_pattern("[%H:%M:%S] [%l] %v");
	}

	enum Group : int
	{
		kWarrior = 0,
		kMage,
		kThief,
		kGeneral,
		kGroupCount
	};
	constexpr std::array<const char*, kGroupCount> kGroupNames{ "warrior", "mage", "thief", "general" };

	std::string Trim(std::string_view a_str)
	{
		const auto first = a_str.find_first_not_of(" \t\r\n");
		if (first == std::string_view::npos) {
			return {};
		}
		const auto last = a_str.find_last_not_of(" \t\r\n");
		return std::string(a_str.substr(first, last - first + 1));
	}

	std::string Lower(std::string a_str)
	{
		for (auto& c : a_str) {
			c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
		}
		return a_str;
	}

	struct Config
	{
		std::string plugin = "Andromeda - Unique Standing Stones of Skyrim.esp";
		int minLevel = 15;
		int chancePercent = 25;
		bool skipUnique = true;
		bool skipEssential = true;
		bool skipFollowers = true;
		bool requireScriptCheck = true;
		bool verbose = false;
		std::unordered_set<RE::FormID> excludeLocal;              // local IDs inside the plugin
		std::unordered_map<RE::FormID, Group> groupOverrideLocal;  // local ID -> group

		static std::string Path()
		{
			return (std::filesystem::current_path() / "Data" / "SKSE" / "Plugins" / "StoneSignNPCs.ini").string();
		}

		static std::vector<std::pair<std::string, std::string>> ReadSection(const char* a_section)
		{
			std::vector<std::pair<std::string, std::string>> result;
			std::vector<char> buf(32 * 1024);
			const auto len = GetPrivateProfileSectionA(a_section, buf.data(), static_cast<DWORD>(buf.size()), Path().c_str());
			for (std::size_t pos = 0; pos < len;) {
				std::string_view line(buf.data() + pos);
				pos += line.size() + 1;
				if (line.empty() || line.front() == ';' || line.front() == '#') {
					continue;
				}
				const auto eq = line.find('=');
				if (eq == std::string_view::npos) {
					result.emplace_back(Trim(line), "");
				} else {
					result.emplace_back(Trim(line.substr(0, eq)), Trim(line.substr(eq + 1)));
				}
			}
			return result;
		}

		static std::optional<RE::FormID> ParseID(const std::string& a_text)
		{
			try {
				return static_cast<RE::FormID>(std::stoul(a_text, nullptr, 16) & 0x00FFFFFF);
			} catch (...) {
				return std::nullopt;
			}
		}

		void Load()
		{
			const auto path = Path();
			char buf[256]{};
			GetPrivateProfileStringA("General", "sPlugin", plugin.c_str(), buf, sizeof(buf), path.c_str());
			plugin = Trim(buf);
			minLevel = static_cast<int>(GetPrivateProfileIntA("General", "iMinLevel", minLevel, path.c_str()));
			chancePercent = std::clamp(static_cast<int>(GetPrivateProfileIntA("General", "iChancePercent", chancePercent, path.c_str())), 0, 100);
			auto readBool = [&](const char* a_key, bool a_default) {
				return GetPrivateProfileIntA("General", a_key, a_default ? 1 : 0, path.c_str()) != 0;
			};
			skipUnique = readBool("bSkipUnique", skipUnique);
			skipEssential = readBool("bSkipEssential", skipEssential);
			skipFollowers = readBool("bSkipFollowers", skipFollowers);
			requireScriptCheck = readBool("bRequireScriptCheck", requireScriptCheck);
			verbose = readBool("bVerboseLog", verbose);

			// [ExcludeAbility]  AnyName=0x00ABCD   (form ID inside the Andromeda plugin)
			for (const auto& [key, value] : ReadSection("ExcludeAbility")) {
				if (auto id = ParseID(value.empty() ? key : value)) {
					excludeLocal.insert(*id);
				}
			}
			// [AbilityGroup]  0x00ABCD=warrior|mage|thief|general
			for (const auto& [key, value] : ReadSection("AbilityGroup")) {
				auto id = ParseID(key);
				const auto name = Lower(value);
				for (int g = 0; g < kGroupCount; ++g) {
					if (id && name == kGroupNames[g]) {
						groupOverrideLocal[*id] = static_cast<Group>(g);
					}
				}
			}
		}
	};

	Config g_config;

	// --- Deterministic roll ----------------------------------------------------
	std::uint64_t Mix(std::uint64_t a_x)
	{
		a_x += 0x9E3779B97F4A7C15ull;
		a_x = (a_x ^ (a_x >> 30)) * 0xBF58476D1CE4E5B9ull;
		a_x = (a_x ^ (a_x >> 27)) * 0x94D049BB133111EBull;
		return a_x ^ (a_x >> 31);
	}

	// --- Skill -> group --------------------------------------------------------
	// Skill index 0..17 in vanilla order (OneHanded ... Enchanting).
	Group SkillGroup(int a_skill)
	{
		switch (a_skill) {
		case 0:   // one-handed
		case 1:   // two-handed
		case 3:   // block
		case 4:   // smithing
		case 5:   // heavy armor
			return kWarrior;
		case 2:   // archery
		case 6:   // light armor
		case 7:   // pickpocket
		case 8:   // lockpicking
		case 9:   // sneak
		case 10:  // alchemy
		case 11:  // speech
			return kThief;
		default:  // 12..17 magic schools + enchanting
			return kMage;
		}
	}

	std::optional<Group> ActorValueGroup(RE::ActorValue a_av)
	{
		const auto v = static_cast<int>(a_av);
		if (v >= static_cast<int>(RE::ActorValue::kOneHanded) && v <= static_cast<int>(RE::ActorValue::kEnchanting)) {
			return SkillGroup(v - static_cast<int>(RE::ActorValue::kOneHanded));
		}
		if (v >= static_cast<int>(RE::ActorValue::kOneHandedModifier) &&
			v <= static_cast<int>(RE::ActorValue::kEnchantingModifier)) {
			return SkillGroup(v - static_cast<int>(RE::ActorValue::kOneHandedModifier));
		}
		if (v >= static_cast<int>(RE::ActorValue::kOneHandedPowerModifier) &&
			v <= static_cast<int>(RE::ActorValue::kEnchantingPowerModifier)) {
			return SkillGroup(v - static_cast<int>(RE::ActorValue::kOneHandedPowerModifier));
		}
		switch (a_av) {
		case RE::ActorValue::kMagicka:
		case RE::ActorValue::kMagickaRate:
			return kMage;
		case RE::ActorValue::kStamina:
		case RE::ActorValue::kStaminaRate:
			return kWarrior;
		case RE::ActorValue::kSpeedMult:
			return kThief;
		default:
			return std::nullopt;
		}
	}

	bool IsPassiveStatEffect(RE::EffectSetting* a_effect)
	{
		using A = RE::EffectSetting::Archetype;
		switch (a_effect->GetArchetype()) {
		case A::kValueModifier:
		case A::kPeakValueModifier:
		case A::kDualValueModifier:
			return true;
		default:
			return false;
		}
	}

	// --- Read the plugin file: which MGEF records carry scripts (VMAD)? --------
	namespace PluginScan
	{
		struct Reader
		{
			const std::vector<char>& data;

			template <class T>
			T Get(std::size_t a_pos) const
			{
				T v{};
				if (a_pos + sizeof(T) <= data.size()) {
					std::memcpy(&v, data.data() + a_pos, sizeof(T));
				}
				return v;
			}
			bool Is(std::size_t a_pos, const char* a_tag) const
			{
				return a_pos + 4 <= data.size() && std::memcmp(data.data() + a_pos, a_tag, 4) == 0;
			}
		};

		// True if the subrecord block has a VMAD with at least one script.
		bool HasScripts(const char* a_body, std::size_t a_size)
		{
			std::size_t p = 0;
			std::uint32_t bigSize = 0;
			while (p + 6 <= a_size) {
				const char* tag = a_body + p;
				std::uint16_t size16 = 0;
				std::memcpy(&size16, a_body + p + 4, 2);
				p += 6;
				std::size_t size = size16;
				if (std::memcmp(tag, "XXXX", 4) == 0) {
					std::memcpy(&bigSize, a_body + p, 4);
					p += size;
					continue;
				}
				if (bigSize) {
					size = bigSize;
					bigSize = 0;
				}
				if (std::memcmp(tag, "VMAD", 4) == 0 && size >= 6 && p + 6 <= a_size) {
					std::uint16_t scriptCount = 0;
					std::memcpy(&scriptCount, a_body + p + 4, 2);
					return scriptCount > 0;
				}
				p += size;
			}
			return false;
		}

		// Returns the local form IDs (inside the plugin itself) of scripted MGEF records.
		// nullopt if the file could not be read.
		std::optional<std::unordered_set<RE::FormID>> ScriptedEffects(const std::string& a_plugin)
		{
			const auto path = std::filesystem::current_path() / "Data" / a_plugin;
			std::ifstream file(path, std::ios::binary);
			if (!file) {
				SKSE::log::warn("Cannot open {} to check scripts", path.string());
				return std::nullopt;
			}
			std::vector<char> data((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
			Reader r{ data };
			if (!r.Is(0, "TES4")) {
				SKSE::log::warn("{} is not a plugin file", path.string());
				return std::nullopt;
			}

			// Masters: records whose top byte == master count belong to this plugin.
			const auto headerSize = r.Get<std::uint32_t>(4);
			std::uint32_t masters = 0;
			{
				std::size_t p = 24;
				const std::size_t end = 24 + headerSize;
				while (p + 6 <= end && p + 6 <= data.size()) {
					const auto size = r.Get<std::uint16_t>(p + 4);
					if (r.Is(p, "MAST")) {
						++masters;
					}
					p += 6 + size;
				}
			}

			std::unordered_set<RE::FormID> scripted;
			std::size_t mgefCount = 0;
			// Walk records; GRUPs are entered (their 24-byte header skipped).
			std::size_t p = 24 + headerSize;
			while (p + 24 <= data.size()) {
				const auto size = r.Get<std::uint32_t>(p + 4);
				if (r.Is(p, "GRUP")) {
					p += 24;  // descend
					continue;
				}
				const auto flags = r.Get<std::uint32_t>(p + 8);
				const auto formID = r.Get<std::uint32_t>(p + 12);
				const std::size_t bodyPos = p + 24;
				if (bodyPos + size > data.size()) {
					break;
				}
				if (r.Is(p, "MGEF")) {
					++mgefCount;
					bool hasScripts = false;
					if (flags & 0x00040000) {  // compressed
						const auto rawSize = r.Get<std::uint32_t>(bodyPos);
						std::vector<char> raw(rawSize);
						uLongf outLen = rawSize;
						if (size >= 4 && uncompress(reinterpret_cast<Bytef*>(raw.data()), &outLen,
											 reinterpret_cast<const Bytef*>(data.data() + bodyPos + 4), size - 4) == Z_OK) {
							hasScripts = HasScripts(raw.data(), outLen);
						} else {
							hasScripts = true;  // cannot tell: treat as scripted
						}
					} else {
						hasScripts = HasScripts(data.data() + bodyPos, size);
					}
					if (hasScripts && (formID >> 24) == masters) {
						scripted.insert(formID & 0x00FFFFFF);
					}
				}
				p = bodyPos + size;
			}
			SKSE::log::info("Read {}: {} magic effects, {} with scripts", a_plugin, mgefCount, scripted.size());
			return scripted;
		}
	}

	struct Ability
	{
		RE::SpellItem* spell;
		Group group;
	};
	std::array<std::vector<Ability>, kGroupCount> g_abilities;

	bool FromPlugin(RE::TESForm* a_form, const std::string& a_plugin)
	{
		const auto* file = a_form->GetFile(0);
		return file && _stricmp(std::string(file->GetFilename()).c_str(), a_plugin.c_str()) == 0;
	}

	std::size_t CollectAbilities()
	{
		std::size_t total = 0;
		const auto scripted = PluginScan::ScriptedEffects(g_config.plugin);
		if (!scripted && g_config.requireScriptCheck) {
			SKSE::log::error("Could not check the plugin for scripts - no ability is given (bRequireScriptCheck=1)");
			return 0;
		}
		for (auto* spell : RE::TESDataHandler::GetSingleton()->GetFormArray<RE::SpellItem>()) {
			if (!spell || !FromPlugin(spell, g_config.plugin)) {
				continue;
			}
			const auto localID = spell->GetLocalFormID();
			const char* name = spell->GetName();
			if (spell->GetSpellType() != RE::MagicSystem::SpellType::kAbility) {
				if (g_config.verbose) {
					SKSE::log::info("  skip {:06X} '{}': not an ability", localID, name);
				}
				continue;
			}
			if (g_config.excludeLocal.contains(localID)) {
				SKSE::log::info("  skip {:06X} '{}': [ExcludeAbility]", localID, name);
				continue;
			}

			std::array<int, kGroupCount> score{};
			bool passive = !spell->effects.empty();
			std::string effects;
			for (auto* effect : spell->effects) {
				auto* mgef = effect ? effect->baseEffect : nullptr;
				if (mgef && scripted && FromPlugin(mgef, g_config.plugin) && scripted->contains(mgef->GetLocalFormID())) {
					passive = false;
					effects += std::format(" [{} has scripts]", mgef->GetName());
					continue;
				}
				if (!mgef || !IsPassiveStatEffect(mgef)) {
					passive = false;
					if (mgef) {
						effects += std::format(" [{} {}]", mgef->GetName(), static_cast<int>(mgef->GetArchetype()));
					}
					continue;
				}
				effects += std::format(" [{} av {}]", mgef->GetName(), static_cast<int>(mgef->data.primaryAV));
				if (auto g = ActorValueGroup(mgef->data.primaryAV)) {
					++score[*g];
				}
				if (mgef->GetArchetype() == RE::EffectSetting::Archetype::kDualValueModifier) {
					if (auto g = ActorValueGroup(mgef->data.secondaryAV)) {
						++score[*g];
					}
				}
			}
			if (!passive) {
				SKSE::log::info("  skip {:06X} '{}': not a pure stat ability or uses scripts{}", localID, name, effects);
				continue;
			}

			Group group = kGeneral;
			int best = 0;
			for (int g = 0; g < kGeneral; ++g) {
				if (score[g] > best) {
					best = score[g];
					group = static_cast<Group>(g);
				}
			}
			if (auto it = g_config.groupOverrideLocal.find(localID); it != g_config.groupOverrideLocal.end()) {
				group = it->second;
			}
			g_abilities[group].push_back({ spell, group });
			++total;
			SKSE::log::info("  use  {:06X} '{}' -> {}{}", localID, name, kGroupNames[group], effects);
		}
		return total;
	}

	// --- NPC filters -----------------------------------------------------------
	RE::BGSKeyword* g_actorTypeNPC = nullptr;
	RE::TESFaction* g_potentialFollower = nullptr;
	RE::TESFaction* g_currentFollower = nullptr;

	Group NPCGroup(RE::TESNPC* a_npc)
	{
		auto* cls = a_npc->npcClass;
		if (!cls) {
			return kGeneral;
		}
		const auto& w = cls->data.skillWeights;
		const float warrior = (w.oneHanded + w.twoHanded + w.block + w.smithing + w.heavyArmor) / 5.0f;
		const float thief = (w.archery + w.lightArmor + w.pickpocket + w.lockpicking + w.sneak + w.alchemy + w.speech) / 7.0f;
		const float mage = (w.alteration + w.conjuration + w.destruction + w.illusion + w.restoration + w.enchanting) / 6.0f;
		if (warrior <= 0.0f && thief <= 0.0f && mage <= 0.0f) {
			return kGeneral;
		}
		if (warrior >= thief && warrior >= mage) {
			return kWarrior;
		}
		return mage >= thief ? kMage : kThief;
	}

	bool InFaction(RE::TESNPC* a_npc, RE::TESFaction* a_faction)
	{
		if (!a_faction) {
			return false;
		}
		for (auto& entry : a_npc->factions) {
			if (entry.faction == a_faction && entry.rank >= 0) {
				return true;
			}
		}
		return false;
	}

	std::string_view SkipReason(RE::TESNPC* a_npc)
	{
		if (a_npc->GetFormID() == 0x7) {
			return "player";
		}
		auto* race = a_npc->race;
		if (!race || !g_actorTypeNPC || !race->HasKeyword(g_actorTypeNPC)) {
			return "not humanoid";
		}
		if (race->IsChildRace()) {
			return "child";
		}
		if (a_npc->UsesTemplate() &&
			a_npc->actorData.templateUseFlags.all(RE::ACTOR_BASE_DATA::TEMPLATE_USE_FLAG::kSpells)) {
			return "spells from template";
		}
		if (g_config.skipUnique && a_npc->IsUnique()) {
			return "unique";
		}
		if (g_config.skipEssential && (a_npc->IsEssential() || a_npc->IsProtected())) {
			return "essential/protected";
		}
		if (g_config.skipFollowers && (InFaction(a_npc, g_potentialFollower) || InFaction(a_npc, g_currentFollower))) {
			return "follower";
		}
		// PC-leveled NPCs: use the level they can reach (max 0 = no cap).
		if (a_npc->HasPCLevelMult()) {
			const auto max = a_npc->actorData.calcLevelMax;
			if (max != 0 && max < g_config.minLevel) {
				return "level";
			}
		} else if (a_npc->actorData.level < g_config.minLevel) {
			return "level";
		}
		return {};
	}

	void Distribute()
	{
		std::array<std::size_t, kGroupCount> given{};
		std::map<RE::SpellItem*, std::size_t> perAbility;
		std::size_t checked = 0, eligible = 0;

		for (auto* npc : RE::TESDataHandler::GetSingleton()->GetFormArray<RE::TESNPC>()) {
			if (!npc) {
				continue;
			}
			++checked;
			if (const auto reason = SkipReason(npc); !reason.empty()) {
				continue;
			}
			++eligible;

			const auto roll = Mix(npc->GetFormID());
			if (static_cast<int>(roll % 100) >= g_config.chancePercent) {
				continue;
			}

			const Group group = NPCGroup(npc);
			// Pool: abilities of the NPC's group plus general ones.
			std::vector<RE::SpellItem*> pool;
			for (auto& a : g_abilities[group]) {
				pool.push_back(a.spell);
			}
			for (auto& a : g_abilities[kGeneral]) {
				pool.push_back(a.spell);
			}
			if (pool.empty()) {
				continue;
			}
			auto* spell = pool[static_cast<std::size_t>((roll >> 16) % pool.size())];

			auto* spells = npc->GetSpellList();
			if (!spells || !spells->AddSpell(spell)) {
				continue;
			}
			++given[group];
			++perAbility[spell];
			if (g_config.verbose) {
				SKSE::log::info("  {:08X} '{}' ({}) <- '{}'", npc->GetFormID(), npc->GetName(), kGroupNames[group],
					spell->GetName());
			}
		}

		SKSE::log::info("NPCs: {} checked, {} eligible, {} got an ability (warrior {}, mage {}, thief {}, general {})",
			checked, eligible, given[0] + given[1] + given[2] + given[3], given[kWarrior], given[kMage], given[kThief],
			given[kGeneral]);
		for (auto& [spell, count] : perAbility) {
			SKSE::log::info("  '{}': {} NPC(s)", spell->GetName(), count);
		}
	}

	void OnMessage(SKSE::MessagingInterface::Message* a_msg)
	{
		if (a_msg->type != SKSE::MessagingInterface::kDataLoaded) {
			return;
		}
		g_config.Load();
		SKSE::log::info("Config: plugin='{}' minLevel={} chance={}% skipUnique={} skipEssential={} skipFollowers={}",
			g_config.plugin, g_config.minLevel, g_config.chancePercent, g_config.skipUnique, g_config.skipEssential,
			g_config.skipFollowers);

		auto* dh = RE::TESDataHandler::GetSingleton();
		if (!dh->LookupModByName(g_config.plugin)) {
			SKSE::log::warn("'{}' is not loaded - nothing to do", g_config.plugin);
			return;
		}
		g_actorTypeNPC = dh->LookupForm<RE::BGSKeyword>(0x013794, "Skyrim.esm"sv);
		g_potentialFollower = dh->LookupForm<RE::TESFaction>(0x05C84D, "Skyrim.esm"sv);
		g_currentFollower = dh->LookupForm<RE::TESFaction>(0x05C84E, "Skyrim.esm"sv);

		SKSE::log::info("Abilities in '{}':", g_config.plugin);
		if (CollectAbilities() == 0) {
			SKSE::log::warn("No usable passive ability found - nothing to do");
			return;
		}
		Distribute();
	}
}

SKSEPluginInfo(
	.Version = REL::Version{ 0, 2, 0, 0 },
	.Name = "StoneSignNPCs"sv,
	.Author = "CorpseK"sv,
	.RuntimeCompatibility = SKSE::VersionIndependence::AddressLibrary)

SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
	SKSE::Init(a_skse);
	SetupLog();
	SKSE::log::info("StoneSignNPCs v0.2.0 loading (game {})", a_skse->RuntimeVersion().string());

	SKSE::GetMessagingInterface()->RegisterListener(OnMessage);
	return true;
}
