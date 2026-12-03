// ThunderchildNPCs - SKSE plugin (no ESP): some NPCs learn one shout from
// "Thunderchild - Epic Shouts and Immersion", like a SPID distribution.
//
// How (at kDataLoaded, in memory only, nothing is written to the save):
//  1. Collect the shouts (SHOU) defined in the Thunderchild plugin. The plugin
//     file is read from Data/ to find magic effects that carry Papyrus scripts
//     (VMAD): a shout whose spells use any of them is skipped, so NPCs never
//     run Thunderchild's scripts (many of them read player-only data).
//     Shouts can also be excluded or limited to humanoids / undead in the INI.
//  2. Two NPC groups:
//       humanoid - race with ActorTypeNPC (bandits, soldiers, ...)
//       undead   - draugr and dragon priests (race name match)
//     For every NPC base record that passes the filters (level, not unique /
//     essential / follower / child, not a template-driven spell list) a
//     deterministic roll (same result every launch) gives it at most one
//     shout, added to the base NPC's spell list.
//
// Config: Data/SKSE/Plugins/ThunderchildNPCs.ini

#include "RE/Skyrim.h"
#include "SKSE/SKSE.h"

#include <spdlog/sinks/basic_file_sink.h>

#include <format>
#include <fstream>
#include <map>
#include <unordered_map>
#include <unordered_set>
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
		auto path = *logDir / "ThunderchildNPCs.log";
		auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(path.string(), true);
		auto logger = std::make_shared<spdlog::logger>("global", std::move(sink));
		logger->set_level(spdlog::level::info);
		logger->flush_on(spdlog::level::info);
		spdlog::set_default_logger(std::move(logger));
		spdlog::set_pattern("[%H:%M:%S] [%l] %v");
	}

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

	enum Target : std::uint8_t
	{
		kNone = 0,
		kHumanoid = 1 << 0,
		kUndead = 1 << 1,
		kBoth = kHumanoid | kUndead
	};

	struct Config
	{
		std::string plugin = "Thunderchild - Epic Shout Package.esp";
		int humanoidMinLevel = 25;
		int humanoidChance = 8;
		int undeadMinLevel = 30;
		int undeadChance = 15;
		std::vector<std::string> undeadRaceNames{ "draugr", "dragon priest" };
		bool skipUnique = true;
		bool skipEssential = true;
		bool skipFollowers = true;
		bool skipIfHasShout = false;
		bool requireScriptCheck = true;
		bool verbose = false;
		std::unordered_map<RE::FormID, Target> targetLocal;  // local ID -> who may get it

		static std::string Path()
		{
			return (std::filesystem::current_path() / "Data" / "SKSE" / "Plugins" / "ThunderchildNPCs.ini").string();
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
					auto value = Trim(line.substr(eq + 1));
					if (const auto semi = value.find(';'); semi != std::string::npos) {
						value = Trim(std::string_view(value).substr(0, semi));
					}
					result.emplace_back(Trim(line.substr(0, eq)), std::move(value));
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
			char buf[512]{};
			GetPrivateProfileStringA("General", "sPlugin", plugin.c_str(), buf, sizeof(buf), path.c_str());
			plugin = Trim(buf);
			auto readInt = [&](const char* a_key, int a_default) {
				return static_cast<int>(GetPrivateProfileIntA("General", a_key, a_default, path.c_str()));
			};
			auto readBool = [&](const char* a_key, bool a_default) {
				return readInt(a_key, a_default ? 1 : 0) != 0;
			};
			humanoidMinLevel = readInt("iHumanoidMinLevel", humanoidMinLevel);
			humanoidChance = std::clamp(readInt("iHumanoidChancePercent", humanoidChance), 0, 100);
			undeadMinLevel = readInt("iUndeadMinLevel", undeadMinLevel);
			undeadChance = std::clamp(readInt("iUndeadChancePercent", undeadChance), 0, 100);
			skipUnique = readBool("bSkipUnique", skipUnique);
			skipEssential = readBool("bSkipEssential", skipEssential);
			skipFollowers = readBool("bSkipFollowers", skipFollowers);
			skipIfHasShout = readBool("bSkipIfHasShout", skipIfHasShout);
			requireScriptCheck = readBool("bRequireScriptCheck", requireScriptCheck);
			verbose = readBool("bVerboseLog", verbose);

			// sUndeadRaces=draugr,dragon priest  (parts of race names, case-insensitive)
			buf[0] = '\0';
			GetPrivateProfileStringA("General", "sUndeadRaces", "", buf, sizeof(buf), path.c_str());
			if (const auto list = Lower(Trim(buf)); !list.empty()) {
				undeadRaceNames.clear();
				std::size_t start = 0;
				while (start <= list.size()) {
					const auto comma = list.find(',', start);
					auto item = Trim(std::string_view(list).substr(start, comma == std::string::npos ? std::string::npos : comma - start));
					if (!item.empty()) {
						undeadRaceNames.push_back(std::move(item));
					}
					if (comma == std::string::npos) {
						break;
					}
					start = comma + 1;
				}
			}

			// [ExcludeShout]  AnyName=0x00ABCD   (form ID inside the Thunderchild plugin)
			for (const auto& [key, value] : ReadSection("ExcludeShout")) {
				if (auto id = ParseID(value.empty() ? key : value)) {
					targetLocal[*id] = kNone;
				}
			}
			// [ShoutTarget]  0x00ABCD=humanoid|undead|both|none
			for (const auto& [key, value] : ReadSection("ShoutTarget")) {
				auto id = ParseID(key);
				const auto name = Lower(value);
				if (!id) {
					continue;
				}
				if (name == "humanoid") {
					targetLocal[*id] = kHumanoid;
				} else if (name == "undead") {
					targetLocal[*id] = kUndead;
				} else if (name == "both") {
					targetLocal[*id] = kBoth;
				} else if (name == "none") {
					targetLocal[*id] = kNone;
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

	bool FromPlugin(RE::TESForm* a_form, const std::string& a_plugin)
	{
		const auto* file = a_form->GetFile(0);
		return file && _stricmp(std::string(file->GetFilename()).c_str(), a_plugin.c_str()) == 0;
	}

	std::vector<RE::TESShout*> g_humanoidShouts;
	std::vector<RE::TESShout*> g_undeadShouts;

	std::size_t CollectShouts()
	{
		const auto scripted = PluginScan::ScriptedEffects(g_config.plugin);
		if (!scripted && g_config.requireScriptCheck) {
			SKSE::log::error("Could not check the plugin for scripts - no shout is given (bRequireScriptCheck=1)");
			return 0;
		}
		for (auto* shout : RE::TESDataHandler::GetSingleton()->GetFormArray<RE::TESShout>()) {
			if (!shout || !FromPlugin(shout, g_config.plugin)) {
				continue;
			}
			const auto localID = shout->GetLocalFormID();
			const char* name = shout->GetName();

			Target target = kBoth;
			if (auto it = g_config.targetLocal.find(localID); it != g_config.targetLocal.end()) {
				target = it->second;
			}
			if (target == kNone) {
				SKSE::log::info("  skip {:06X} '{}': excluded in INI", localID, name);
				continue;
			}

			bool ok = false;
			std::string why;
			std::string effects;
			for (const auto& variation : shout->variations) {
				auto* spell = variation.spell;
				if (!spell) {
					continue;
				}
				ok = true;
				for (auto* effect : spell->effects) {
					auto* mgef = effect ? effect->baseEffect : nullptr;
					if (!mgef) {
						continue;
					}
					if (scripted && FromPlugin(mgef, g_config.plugin) && scripted->contains(mgef->GetLocalFormID())) {
						why = std::format("'{}' has scripts", mgef->GetName());
					} else if (mgef->GetArchetype() == RE::EffectSetting::Archetype::kScript) {
						why = std::format("'{}' is a script effect", mgef->GetName());
					}
					if (!why.empty()) {
						break;
					}
					if (effects.find(mgef->GetName()) == std::string::npos) {
						effects += std::format(" [{}]", mgef->GetName());
					}
				}
				if (!why.empty()) {
					break;
				}
			}
			if (!ok) {
				SKSE::log::info("  skip {:06X} '{}': no spell", localID, name);
				continue;
			}
			if (!why.empty()) {
				SKSE::log::info("  skip {:06X} '{}': {}", localID, name, why);
				continue;
			}

			if (target & kHumanoid) {
				g_humanoidShouts.push_back(shout);
			}
			if (target & kUndead) {
				g_undeadShouts.push_back(shout);
			}
			SKSE::log::info("  use  {:06X} '{}' -> {}{}", localID, name,
				target == kBoth ? "both" : (target == kHumanoid ? "humanoid" : "undead"), effects);
		}
		return g_humanoidShouts.size() + g_undeadShouts.size();
	}

	// --- NPC filters -----------------------------------------------------------
	RE::BGSKeyword* g_actorTypeNPC = nullptr;
	RE::TESFaction* g_potentialFollower = nullptr;
	RE::TESFaction* g_currentFollower = nullptr;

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

	bool IsUndeadRace(RE::TESRace* a_race)
	{
		const auto name = Lower(a_race->GetName() ? a_race->GetName() : "");
		if (name.empty()) {
			return false;
		}
		for (const auto& part : g_config.undeadRaceNames) {
			if (name.find(part) != std::string::npos) {
				return true;
			}
		}
		return false;
	}

	int Level(RE::TESNPC* a_npc)
	{
		// PC-leveled NPCs: use the level they can reach (max 0 = no cap).
		if (a_npc->HasPCLevelMult()) {
			const auto max = a_npc->actorData.calcLevelMax;
			return max == 0 ? 1000 : max;
		}
		return a_npc->actorData.level;
	}

	// Returns the NPC's group, or kNone with a reason.
	Target Classify(RE::TESNPC* a_npc, std::string_view& a_reason)
	{
		if (a_npc->GetFormID() == 0x7) {
			a_reason = "player";
			return kNone;
		}
		auto* race = a_npc->race;
		if (!race) {
			a_reason = "no race";
			return kNone;
		}
		Target group = kNone;
		if (IsUndeadRace(race)) {
			group = kUndead;
		} else if (g_actorTypeNPC && race->HasKeyword(g_actorTypeNPC)) {
			group = kHumanoid;
		} else {
			a_reason = "creature";
			return kNone;
		}
		if (race->IsChildRace()) {
			a_reason = "child";
			return kNone;
		}
		if (a_npc->UsesTemplate() &&
			a_npc->actorData.templateUseFlags.all(RE::ACTOR_BASE_DATA::TEMPLATE_USE_FLAG::kSpells)) {
			a_reason = "spells from template";
			return kNone;
		}
		if (g_config.skipUnique && a_npc->IsUnique()) {
			a_reason = "unique";
			return kNone;
		}
		if (g_config.skipEssential && (a_npc->IsEssential() || a_npc->IsProtected())) {
			a_reason = "essential/protected";
			return kNone;
		}
		if (g_config.skipFollowers && (InFaction(a_npc, g_potentialFollower) || InFaction(a_npc, g_currentFollower))) {
			a_reason = "follower";
			return kNone;
		}
		const int minLevel = group == kUndead ? g_config.undeadMinLevel : g_config.humanoidMinLevel;
		if (Level(a_npc) < minLevel) {
			a_reason = "level";
			return kNone;
		}
		auto* spells = a_npc->GetSpellList();
		if (!spells) {
			a_reason = "no spell list";
			return kNone;
		}
		if (g_config.skipIfHasShout && spells->numShouts > 0) {
			a_reason = "already has a shout";
			return kNone;
		}
		return group;
	}

	void Distribute()
	{
		std::map<RE::TESShout*, std::size_t> perShout;
		std::size_t checked = 0, eligibleH = 0, eligibleU = 0, givenH = 0, givenU = 0;

		for (auto* npc : RE::TESDataHandler::GetSingleton()->GetFormArray<RE::TESNPC>()) {
			if (!npc) {
				continue;
			}
			++checked;
			std::string_view reason;
			const Target group = Classify(npc, reason);
			if (group == kNone) {
				continue;
			}
			const bool undead = group == kUndead;
			(undead ? eligibleU : eligibleH)++;

			const auto roll = Mix(npc->GetFormID() ^ 0x5348'4F55ull);  // differs from StoneSignNPCs' roll
			const int chance = undead ? g_config.undeadChance : g_config.humanoidChance;
			if (static_cast<int>(roll % 100) >= chance) {
				continue;
			}
			const auto& pool = undead ? g_undeadShouts : g_humanoidShouts;
			if (pool.empty()) {
				continue;
			}
			auto* shout = pool[static_cast<std::size_t>((roll >> 16) % pool.size())];
			auto* spells = npc->GetSpellList();
			if (spells->GetIndex(shout)) {
				continue;  // already knows it
			}
			if (!spells->AddShout(shout)) {
				continue;
			}
			(undead ? givenU : givenH)++;
			++perShout[shout];
			if (g_config.verbose) {
				SKSE::log::info("  {:08X} '{}' ({}, lv {}) <- '{}'", npc->GetFormID(), npc->GetName(),
					undead ? "undead" : "humanoid", Level(npc), shout->GetName());
			}
		}

		SKSE::log::info("NPCs: {} checked; humanoid {} eligible, {} got a shout; undead {} eligible, {} got a shout",
			checked, eligibleH, givenH, eligibleU, givenU);
		for (auto& [shout, count] : perShout) {
			SKSE::log::info("  '{}': {} NPC(s)", shout->GetName(), count);
		}
	}

	void OnMessage(SKSE::MessagingInterface::Message* a_msg)
	{
		if (a_msg->type != SKSE::MessagingInterface::kDataLoaded) {
			return;
		}
		g_config.Load();
		SKSE::log::info(
			"Config: plugin='{}' humanoid lv>={} {}% | undead lv>={} {}% | skipUnique={} skipEssential={} "
			"skipFollowers={} skipIfHasShout={}",
			g_config.plugin, g_config.humanoidMinLevel, g_config.humanoidChance, g_config.undeadMinLevel,
			g_config.undeadChance, g_config.skipUnique, g_config.skipEssential, g_config.skipFollowers,
			g_config.skipIfHasShout);

		auto* dh = RE::TESDataHandler::GetSingleton();
		if (!dh->LookupModByName(g_config.plugin)) {
			SKSE::log::warn("'{}' is not loaded - nothing to do", g_config.plugin);
			return;
		}
		g_actorTypeNPC = dh->LookupForm<RE::BGSKeyword>(0x013794, "Skyrim.esm"sv);
		g_potentialFollower = dh->LookupForm<RE::TESFaction>(0x05C84D, "Skyrim.esm"sv);
		g_currentFollower = dh->LookupForm<RE::TESFaction>(0x05C84E, "Skyrim.esm"sv);

		SKSE::log::info("Shouts in '{}':", g_config.plugin);
		if (CollectShouts() == 0) {
			SKSE::log::warn("No usable shout found - nothing to do");
			return;
		}
		SKSE::log::info("{} shout(s) for humanoids, {} for undead", g_humanoidShouts.size(), g_undeadShouts.size());
		Distribute();
	}
}

SKSEPluginInfo(
	.Version = REL::Version{ 0, 1, 0, 0 },
	.Name = "ThunderchildNPCs"sv,
	.Author = "CorpseK"sv,
	.RuntimeCompatibility = SKSE::VersionIndependence::AddressLibrary)

SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
	SKSE::Init(a_skse);
	SetupLog();
	SKSE::log::info("ThunderchildNPCs v0.1.0 loading (game {})", a_skse->RuntimeVersion().string());

	SKSE::GetMessagingInterface()->RegisterListener(OnMessage);
	return true;
}
