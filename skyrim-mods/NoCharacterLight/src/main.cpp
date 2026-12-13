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
// Config: Data/SKSE/Plugins/NoCharacterLight.ini

#include "RE/Skyrim.h"
#include "SKSE/SKSE.h"

#include <spdlog/sinks/basic_file_sink.h>

#include <string>
#include <vector>

// Windows API headers must come after CommonLib.
#include <Windows.h>

using namespace std::literals;

namespace
{
	struct Config
	{
		std::vector<std::string> commands{ "cl off" };
		bool verbose = false;

		void Load()
		{
			const auto path =
				(std::filesystem::current_path() / "Data" / "SKSE" / "Plugins" / "NoCharacterLight.ini").string();
			char buf[1024]{};
			GetPrivateProfileStringA("General", "sCommands", "cl off", buf, sizeof(buf), path.c_str());
			verbose = GetPrivateProfileIntA("General", "bVerboseLog", 0, path.c_str()) != 0;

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

	void OnMessage(SKSE::MessagingInterface::Message* a_msg)
	{
		switch (a_msg->type) {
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
	.Version = REL::Version{ 0, 1, 0, 0 },
	.Name = "NoCharacterLight"sv,
	.Author = "CorpseK"sv,
	.RuntimeCompatibility = SKSE::VersionIndependence::AddressLibrary)

SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
	SKSE::Init(a_skse);
	SetupLog();
	SKSE::log::info("NoCharacterLight v0.1.0 loading (game {})", a_skse->RuntimeVersion().string());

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
