// NoCharacterLight - SKSE plugin (no ESP): turns off the game's "Character Light"
// every time a game is started or loaded, like the console command `cl off`.
//
// Why: Skyrim SE adds a fake light to every character (ported from Fallout 4).
// With pale / bright skin textures (Diamond Skin, Fair Skin, ...) it makes the
// skin glow, mostly in sunlight. ENB hides it with enblocal.ini
// [FIX] DisableFakeLights=true; this plugin does the same without ENB.
//
// How: on kNewGame / kPostLoadGame (main thread) each console command from the
// INI is compiled and run the same way the console does (RE::Script).
// Nothing is written to the save: remove the DLL and the light is back.
//
// Also (0.2.0): torches and light spells (Magelight, Candlelight) are dimmed at kDataLoaded
// (TESObjectLIGH fade x fTorchFade / fSpellLightFade), they made skin glow at close range.
//
// Config: Data/SKSE/Plugins/NoCharacterLight.ini

#include "RE/Skyrim.h"
#include "SKSE/SKSE.h"

#include <spdlog/sinks/basic_file_sink.h>

#include <string>
#include <unordered_set>
#include <vector>

// Windows API headers must come after CommonLib.
#include <Windows.h>

using namespace std::literals;

namespace
{
	struct Config
	{
		std::vector<std::string> commands{ "cl off" };
		float torchFade = 0.6f;
		float spellLightFade = 0.6f;
		bool verbose = false;

		void Load()
		{
			const auto path =
				(std::filesystem::current_path() / "Data" / "SKSE" / "Plugins" / "NoCharacterLight.ini").string();
			char buf[1024]{};
			GetPrivateProfileStringA("General", "sCommands", "cl off", buf, sizeof(buf), path.c_str());
			verbose = GetPrivateProfileIntA("General", "bVerboseLog", 0, path.c_str()) != 0;
			auto readFloat = [&](const char* a_key, float a_default) {
				char fbuf[64]{};
				GetPrivateProfileStringA("General", a_key, "", fbuf, sizeof(fbuf), path.c_str());
				try {
					return fbuf[0] ? std::stof(fbuf) : a_default;
				} catch (...) {
					return a_default;
				}
			};
			torchFade = readFloat("fTorchFade", 0.6f);
			spellLightFade = readFloat("fSpellLightFade", 0.6f);

			commands.clear();
			std::string all = buf;
			std::size_t start = 0;
			while (start <= all.size()) {
				auto end = all.find(';', start);
				if (end == std::string::npos) {
					end = all.size();
				}
				auto cmd = all.substr(start, end - start);
				const auto first = cmd.find_first_not_of(" \t");
				const auto last = cmd.find_last_not_of(" \t");
				if (first != std::string::npos) {
					commands.push_back(cmd.substr(first, last - first + 1));
				}
				start = end + 1;
			}
		}
	} g_config;

	void SetupLog()
	{
		auto logDir = SKSE::log::log_directory();
		if (!logDir) {
			return;
		}
		auto path = *logDir / "NoCharacterLight.log";
		auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(path.string(), true);
		auto logger = std::make_shared<spdlog::logger>("global", std::move(sink));
		logger->set_level(spdlog::level::info);
		logger->flush_on(spdlog::level::info);
		spdlog::set_default_logger(std::move(logger));
		spdlog::set_pattern("[%H:%M:%S] [%l] %v");
	}

	void RunCommand(const std::string& a_command)
	{
		auto script = RE::IFormFactory::Create<RE::Script>();
		if (!script) {
			SKSE::log::error("Could not create a Script form for '{}'", a_command);
			return;
		}
		script->SetCommand(a_command);
		script->CompileAndRun(nullptr);
		delete script;
		if (g_config.verbose) {
			SKSE::log::info("Ran console command '{}'", a_command);
		}
	}

	// Torches (carryable lights) and light spells (Magelight, Candlelight: archetype Light) are
	// strong point lights held right next to characters; scale their intensity (FNAM fade).
	void DimLights()
	{
		auto dh = RE::TESDataHandler::GetSingleton();
		std::unordered_set<RE::TESObjectLIGH*> done;
		auto dim = [&](RE::TESObjectLIGH* a_light, float a_mult, const char* a_why) {
			if (!a_light || a_mult == 1.0f || !done.insert(a_light).second) {
				return;
			}
			const float before = a_light->fade;
			a_light->fade *= a_mult;
			if (g_config.verbose) {
				SKSE::log::info("{:08X} ({}) fade {} -> {}", a_light->GetFormID(), a_why, before, a_light->fade);
			}
		};
		int torches = 0;
		for (auto light : dh->GetFormArray<RE::TESObjectLIGH>()) {
			if (light && light->CanBeCarried()) {
				dim(light, g_config.torchFade, "carried");
				++torches;
			}
		}
		int spells = 0;
		for (auto mgef : dh->GetFormArray<RE::EffectSetting>()) {
			if (!mgef || !mgef->HasArchetype(RE::EffectSetting::Archetype::kLight)) {
				continue;
			}
			dim(mgef->data.light, g_config.spellLightFade, "spell");
			if (mgef->data.projectileBase) {
				dim(mgef->data.projectileBase->data.light, g_config.spellLightFade, "spell projectile");
			}
			++spells;
		}
		SKSE::log::info("Dimmed {} carried lights (x{}) and lights of {} light spells (x{})", torches,
			g_config.torchFade, spells, g_config.spellLightFade);
	}

	void OnMessage(SKSE::MessagingInterface::Message* a_msg)
	{
		switch (a_msg->type) {
		case SKSE::MessagingInterface::kDataLoaded:
			DimLights();
			break;
		case SKSE::MessagingInterface::kNewGame:
		case SKSE::MessagingInterface::kPostLoadGame:
			for (const auto& cmd : g_config.commands) {
				RunCommand(cmd);
			}
			break;
		default:
			break;
		}
	}
}

SKSEPluginInfo(
	.Version = REL::Version{ 0, 2, 0, 0 },
	.Name = "NoCharacterLight"sv,
	.Author = "CorpseK"sv,
	.RuntimeCompatibility = SKSE::VersionIndependence::AddressLibrary)

SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
	SKSE::Init(a_skse);
	SetupLog();
	SKSE::log::info("NoCharacterLight v0.2.0 loading (game {})", a_skse->RuntimeVersion().string());

	g_config.Load();
	for (const auto& cmd : g_config.commands) {
		SKSE::log::info("Command on game load: '{}'", cmd);
	}

	if (!SKSE::GetMessagingInterface()->RegisterListener(OnMessage)) {
		SKSE::log::error("Could not register the SKSE message listener");
		return false;
	}
	return true;
}
