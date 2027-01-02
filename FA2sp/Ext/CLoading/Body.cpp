#include "Body.h"
#include "AssetLookup.h"

#include <CFinalSunApp.h>
#include <CMixFile.h>
#include <CINI.h>
#include "../../Helpers/Translations.h"
#include "../../FA2sp.h"
#include <filesystem>
#include "../CFinalSunApp/Body.h"
#include "../../Helpers/STDHelpers.h"
#include "../../Miscs/AudioBagSound.h"

bool CLoadingExt::HasFile_ReadyToReadFromFolder = false;
Palette CLoadingExt::TempISOPalette = { };
bool CLoadingExt::IsLoadingObjectView = false;
FHashSet CLoadingExt::SwimableInfantries;

std::vector<FString> CLoadingExt::s_extraDirectories;
bool CLoadingExt::s_extraDirectoriesLoaded = false;

const std::vector<FString>& CLoadingExt::GetExtraDirectories()
{
	if (!s_extraDirectoriesLoaded)
	{
		s_extraDirectoriesLoaded = true;
		s_extraDirectories.clear();

		if (auto pSection = CINI::FAData->GetSection("ExtraDirectories"))
		{
			std::map<int, FString> collector;

			for (const auto& [key, index] : pSection->GetIndices())
				collector[index] = key;

			for (const auto& [_, key] : collector)
			{
				FString path;

				if (CINI::FAData->GetBool("ExtraDirectories", key))
					path = CFinalSunApp::ExePath();
				else
					path = CFinalSunApp::FilePath();

				path += "\\" + key;
				if (!path.empty() && path.back() != '\\' && path.back() != '/')
					path += "\\";

				s_extraDirectories.push_back(path);
			}
		}
	}
	return s_extraDirectories;
}

void CLoadingExt::TrackMix(int index, const char* name, int parent)
{
	static const std::unordered_map<std::string,char> theaters = {
		{"TEMPERATMD.MIX",'T'},
		{"TEMPERAT.MIX",'T'},
		{"TEM.MIX",'T'},
		{"ISOTEMMD.MIX",'T'},
		{"ISOTEMP.MIX",'T'},
		{"SNOWMD.MIX",'A'},
		{"SNOW.MIX",'A'},
		{"SNO.MIX",'A'},
		{"ISOSNOMD.MIX",'A'},
		{"ISOSNOW.MIX",'A'},
		{"ISOSNO.MIX",'A'},
		{"DESERTMD.MIX",'D'},
		{"DESERT.MIX",'D'},
		{"DES.MIX",'D'},
		{"ISODESMD.MIX",'D'},
		{"ISODES.MIX",'D'},
		{"URBANMD.MIX",'U'},
		{"URBAN.MIX",'U'},
		{"URB.MIX",'U'},
		{"ISOURBMD.MIX",'U'},
		{"ISOURB.MIX",'U'},
		{"URBANNMD.MIX",'N'},
		{"URBANN.MIX",'N'},
		{"UBN.MIX",'N'},
		{"ISOUBNMD.MIX",'N'},
		{"ISOUBN.MIX",'N'},
		{"LUNARMD.MIX",'L'},
		{"LUNAR.MIX",'L'},
		{"LUN.MIX",'L'},
		{"ISOLUNMD.MIX",'L'},
		{"ISOLUN.MIX",'L'},
	};
	std::string key(name);
	for (char& c : key) if (c>='a' && c<='z') c -= 'a'-'A';
	if (auto it = theaters.find(key); it != theaters.end())
		TheaterMixes[index] = it->second;
	else if (auto it = TheaterMixes.find(parent); it != TheaterMixes.end())
		TheaterMixes[index] = it->second;
}

bool CLoadingExt::VisibleMix(int index)
{
	if (!ExtConfigs::UseStrictNewTheater) return true;
	auto it = TheaterMixes.find(index);
	if (it == TheaterMixes.end()) return true;
	const auto theater = CLoading::Instance->TheaterIdentifier;
	return !theater || theater == it->second;
}

bool CLoadingExt::InitMixFilesFix()
{
	HasMdFile = true;
	CLoadingExt::Ra2dotMixes.clear();
	TheaterMixes.clear();
	AssetLookup::Invalidate();
	CLoadingExt::NotFoundFiles.clear();

	// Force [ExtraDirectories] to be re-parsed on every initialization
	CLoadingExt::s_extraDirectoriesLoaded = false;
	CLoadingExt::s_extraDirectories.clear();

	// Load encrypted packages
	ResourcePackManager::instance().clear();
	if (auto pSection = CINI::FAData->GetSection("ExtraPackages"))
	{
		std::map<int, FString> collector;

		for (const auto& [key, index] : pSection->GetIndices())
			collector[index] = key;

		FString path;

		for (const auto& [_, key] : collector)
		{
			if (CINI::FAData->GetBool("ExtraPackages", key))
				path = CFinalSunApp::Instance->ExePath();
			else
				path = CFinalSunApp::Instance->FilePath();
			path += "\\" + key;

			if (ResourcePackManager::instance().loadPack(path))
			{
				Logger::Raw("[MixLoader][Package] %s loaded.\n", path);
			}
			else
			{
				Logger::Raw("[MixLoader][Package] %s failed!\n", path);
			}
		}
	}

	// Init Ignored Mixes
	FSet IgnoredMixes;
	if (auto pSection = CINI::FAData->GetSection("IgnoredMixes"))
	{
		for (const auto& [_, mix] : pSection->GetEntities())
		{
			IgnoredMixes.insert(STDHelpers::ToUpperCase(mix.GetString()));
		}
	}

	// Init Nested Mixes
	FMap<std::vector<FString>> NestedMixes;
	if (auto pSection = CINI::FAData->GetSection("NestedMixes"))
	{
		std::map<int, FString> collector;

		for (const auto& [key, index] : pSection->GetIndices())
			collector[index] = key;

		for (const auto& [_, key] : collector)
		{
			auto value = pSection->GetString(key);
			auto name = FString::SplitString(value, "\\");
			name.back().MakeLower();
			NestedMixes[name.back()].push_back(key);
		}
	}

	if (!ExtConfigs::ExtMixLoader)
	{ 
		auto LoadNestedMix = [&NestedMixes](auto&& self, const FString& fileName, int parent, bool addToRa2 = false) -> void
		{
			auto name = FString::SplitString(fileName, "\\");
			name.back().MakeLower();

			for (const auto& file : NestedMixes[name.back()])
			{
				int result = CMixFile::Open(file, parent);
				if (result)
				{
					Logger::Raw("[MixLoader] %04d - %s loaded.\n", result, file);
					TrackMix(result, file, parent);
					self(self, file, result, addToRa2);
					if (addToRa2)
					{
						CLoadingExt::Ra2dotMixes.insert(result);
					}
				}
				else
					Logger::Raw("[MixLoader] %s failed!\n", file);
			}
		};

		// Load Extra Mixes
		if (auto pSection = CINI::FAData->GetSection("ExtraMixes"))
		{
			std::map<int, FString> collector;

			for (const auto& [key, index] : pSection->GetIndices())
				collector[index] = key;

			FString path;

			for (const auto& [_, key] : collector)
			{
				if (CINI::FAData->GetBool("ExtraMixes", key))
					path = CFinalSunApp::Instance->ExePath();
				else
					path = CFinalSunApp::Instance->FilePath();
				path += "\\" + key;
				if (auto id = CMixFile::Open(path, 0))
				{
					Logger::Raw("[MixLoader][EXTRA] %04d - %s loaded.\n", id, path);
					LoadNestedMix(LoadNestedMix, key, id);
				}
				else
				{
					Logger::Raw("[MixLoader][EXTRA] %s failed!\n", path);
				}
			}
		}

		FString Dir = CFinalSunApp::Instance->FilePath();
		Dir += "\\";
		auto LoadMixFile = [this, Dir, &LoadNestedMix, IgnoredMixes](const char* Mix, int Parent = 0, bool addToRA2 = false)
		{
			if (IgnoredMixes.contains(STDHelpers::ToUpperCase(Mix)))
			{
				Logger::Raw("[MixLoader] %s ignored!\n", Mix);
				return false;
			}
			if (Parent)
			{
				int result = CMixFile::Open(Mix, Parent);
				if (result)
				{
					Logger::Raw("[MixLoader] %04d - %s loaded.\n", result, Mix);
					TrackMix(result, Mix, Parent);
					LoadNestedMix(LoadNestedMix, Mix, result, addToRA2);
					if (addToRA2)
					{
						CLoadingExt::Ra2dotMixes.insert(result);
					}
				}
				else
					Logger::Raw("[MixLoader] %s failed!\n", Mix);
				return ExtConfigs::DisableDirectoryCheck || result;
			}
			else
			{
				FString FullPath = Dir + Mix;
				int result = CMixFile::Open(FullPath, 0);
				if (result)
				{
					Logger::Raw("[MixLoader] %04d - %s loaded.\n", result, FullPath);
					TrackMix(result, Mix, Parent);
					LoadNestedMix(LoadNestedMix, Mix, result, addToRA2);
					if (addToRA2)
					{
						CLoadingExt::Ra2dotMixes.insert(result);
					}
					return ExtConfigs::DisableDirectoryCheck || result;
				}
				if (int nMix = SearchFileExt(Mix))
				{
					result = CMixFile::Open(Mix, nMix);
					if (result)
					{
						Logger::Raw("[MixLoader] %04d - %s loaded.\n", result, Mix);
						TrackMix(result, Mix, Parent);
						LoadNestedMix(LoadNestedMix, Mix, result, addToRA2);
						if (addToRA2)
						{
							CLoadingExt::Ra2dotMixes.insert(result);
						}
					}
					else
						Logger::Raw("[MixLoader] %s failed!\n", Mix);
					return ExtConfigs::DisableDirectoryCheck || result;
				}
				if (std::filesystem::exists(FullPath.c_str()))
				{
					Logger::Raw("[ExtMixLoader] %s failed!\n", Mix);
				}
				return ExtConfigs::DisableDirectoryCheck || result;
			}
		};
		auto SetMixFile = [LoadMixFile](const char* Mix, int& value)
		{
			value = LoadMixFile(Mix);
			return value;
		};

		if (IgnoredMixes.contains("FA2EXTRA.MIX"))
		{
			Logger::Raw("[MixLoader] %s ignored!\n", "fa2extra.mix");
		}
		else
		{
			FString fa2extra = CFinalSunApp::Instance->ExePath();
			fa2extra += "\\";
			fa2extra += "fa2extra.mix";
			if (auto id = CMixFile::Open(fa2extra, 0))
			{
				Logger::Raw("[MixLoader] %04d - %s loaded.\n", id, fa2extra);
				LoadNestedMix(LoadNestedMix, "fa2extra.mix", id);
			}
			else
			{
				Logger::Raw("[MixLoader] %s failed!\n", fa2extra);
			}
		}

		auto loadLanguages = [&]() {
			LoadMixFile("LANGMD.MIX");
			LoadMixFile("LANGUAGE.MIX");
		};
		if (!ExtConfigs::AresMixOrder) loadLanguages();
		FString format = "EXPAND" + CINI::FAData->GetString("Filenames", "MixExtension", "MD") + "%02d.MIX";
		for (int i = 99; i >= 0; --i)
		{
			FString filename;
			filename.Format(format, i);
			LoadMixFile(filename);
		}

		if (ExtConfigs::AresMixOrder) LoadMixFile("ARES.MIX");
		if (!LoadMixFile("RA2MD.MIX", 0, true))		return false;
		if (!LoadMixFile("RA2.MIX", 0, true))		return false;
		if (!LoadMixFile("CACHEMD.MIX", 0, true))	return false;
		if (!LoadMixFile("CACHE.MIX", 0, true))		return false;
		if (!LoadMixFile("LOCALMD.MIX", 0, true))	return false;
		if (!LoadMixFile("LOCAL.MIX", 0, true))		return false;

		if (ExtConfigs::AresMixOrder) loadLanguages();
		LoadMixFile("AUDIOMD.MIX");
		// Init_Expansion_Mixfiles
		// ECACHE and ELOCAL
		WIN32_FIND_DATA fd;
		HANDLE hf = FindFirstFile(Dir + "ECACHE*.MIX", &fd);
		if (hf != INVALID_HANDLE_VALUE)
		{
			do
			{
				if (fd.dwFileAttributes & (FILE_ATTRIBUTE_TEMPORARY | FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_HIDDEN))
					continue;
				LoadMixFile(fd.cFileName);
			} while (FindNextFile(hf, &fd));
			FindClose(hf);
		}
		hf = FindFirstFile(Dir + "ELOCAL*.MIX", &fd);
		if (hf != INVALID_HANDLE_VALUE)
		{
			do
			{
				if (fd.dwFileAttributes & (FILE_ATTRIBUTE_TEMPORARY | FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_HIDDEN))
					continue;
				LoadMixFile(fd.cFileName);
			} while (FindNextFile(hf, &fd));
			FindClose(hf);
		}

		// Init_Secondary_Mixfiles
		if (!LoadMixFile("CONQMD.MIX", 0, true))		return false;
		if (!LoadMixFile("GENERMD.MIX", 0, true))	return false;
		if (!LoadMixFile("GENERIC.MIX", 0, true))	return false;
		if (!LoadMixFile("ISOGENMD.MIX", 0, true))	return false;
		if (!LoadMixFile("ISOGEN.MIX", 0, true))		return false;
		if (!LoadMixFile("CONQUER.MIX", 0, true))	return false;

		if (IgnoredMixes.contains("MARBLE.MIX"))
		{
			Logger::Raw("[MixLoader] %s ignored!\n", "MARBLE.MIX");
		}
		else 
		{
			//MARBLE should be ahead of normal theater mixes
			FString FullPath = CFinalSunAppExt::ExePathExt;
			FullPath += "\\MARBLE.MIX";
			int result = CMixFile::Open(FullPath, 0);
			if (result)
			{
				Logger::Raw("[MixLoader] %04d - %s loaded.\n", result, FullPath);
				CFinalSunApp::Instance->MarbleLoaded = TRUE;
				LoadNestedMix(LoadNestedMix, "MARBLE.MIX", result);
			}
			else
			{
				if (LoadMixFile("MARBLE.MIX"))
					CFinalSunApp::Instance->MarbleLoaded = TRUE;
				else
				{
					CFinalSunApp::Instance->MarbleLoaded = FALSE;
					FString pMessage = Translations::TranslateOrDefault("MarbleMadnessNotLoaded",
						"Failed to load marble.mix! Framework mode won't be able to use!");
					::MessageBox(NULL, pMessage, Translations::TranslateOrDefault("Error", "Error"), MB_OK | MB_ICONEXCLAMATION);
				}
			}
		}

		// Init_Theaters
		if (!ExtConfigs::UseStrictNewTheater) LoadMixFile("TEMPERATMD.MIX", 0, true);
		LoadMixFile("TEMPERAT.MIX", 0, true);
		LoadMixFile("TEM.MIX", 0, true);
		LoadMixFile("ISOTEMMD.MIX", 0, true);
		LoadMixFile("ISOTEMP.MIX", 0, true);

		LoadMixFile("SNOWMD.MIX", 0, true);
		LoadMixFile("ISOSNOMD.MIX", 0, true);
		LoadMixFile("SNOW.MIX", 0, true);
		LoadMixFile("ISOSNOW.MIX", 0, true);
		LoadMixFile("ISOSNO.MIX", 0, true);
		LoadMixFile("SNO.MIX", 0, true);

		LoadMixFile("URBANMD.MIX", 0, true);
		LoadMixFile("ISOURBMD.MIX", 0, true);
		LoadMixFile("URBAN.MIX", 0, true);
		LoadMixFile("ISOURB.MIX", 0, true);
		LoadMixFile("URB.MIX", 0, true);

		LoadMixFile("DESERT.MIX", 0, true);
		LoadMixFile("ISODES.MIX", 0, true);
		LoadMixFile("ISODESMD.MIX", 0, true);
		LoadMixFile("DES.MIX", 0, true);
		LoadMixFile("DESERTMD.MIX", 0, true);

		LoadMixFile("URBANNMD.MIX", 0, true);
		LoadMixFile("ISOUBNMD.MIX", 0, true);
		LoadMixFile("URBANN.MIX", 0, true);
		LoadMixFile("ISOUBN.MIX", 0, true);
		LoadMixFile("UBN.MIX", 0, true);

		LoadMixFile("LUNARMD.MIX", 0, true);
		LoadMixFile("ISOLUNMD.MIX", 0, true);
		LoadMixFile("LUNAR.MIX", 0, true);
		LoadMixFile("ISOLUN.MIX", 0, true);
		LoadMixFile("LUN.MIX", 0, true);

		LoadMixFile("AUDIO.MIX", 0, false);

		FString theme;
		theme.Format("THEME%s.MIX", CINI::FAData->GetString("Filenames", "MixExtension", "MD"));
		LoadMixFile(theme, 0, false);
	}
	else
	{
		Logger::Raw("[ExtMixLoader] ExtMixLoader Enabled!\n");
		auto& manager = MixLoader::Instance();
		manager.Clear();

		auto LoadNestedMix = [&NestedMixes, &manager](auto&& self, const FString& fileName, int parent, bool addToRa2 = false) -> void
		{
			auto name = FString::SplitString(fileName, "\\");
			name.back().MakeLower();

			for (const auto& file : NestedMixes[name.back()])
			{
				int result = manager.LoadMixFile(file, parent);
				if (result)
				{
					Logger::Raw("[ExtMixLoader] %04d - %s loaded.\n", result, file);
					TrackMix(result, file, parent);
					self(self, file, result, addToRa2);
					if (addToRa2)
					{
						CLoadingExt::Ra2dotMixes.insert(result);
					}
				}
				else
					Logger::Raw("[ExtMixLoader] %s failed!\n", file);
			}
		};

		// Load Extra Mixes
		if (auto pSection = CINI::FAData->GetSection("ExtraMixes"))
		{
			std::map<int, FString> collector;

			for (const auto& [key, index] : pSection->GetIndices())
				collector[index] = key;

			FString path;

			for (const auto& [_, key] : collector)
			{
				if (CINI::FAData->GetBool("ExtraMixes", key))
					path = CFinalSunApp::Instance->ExePath();
				else
					path = CFinalSunApp::Instance->FilePath();
				path += "\\" + key;
				if (auto id = manager.LoadMixFile(path))
				{
					Logger::Raw("[ExtMixLoader][EXTRA] %04d - %s loaded.\n", id, path);
					LoadNestedMix(LoadNestedMix, key, id);
				}
				else
				{
					Logger::Raw("[ExtMixLoader][EXTRA] %s failed!\n", path);
				}
			}
		}

		FString Dir = CFinalSunApp::Instance->FilePath();
		Dir += "\\";
		auto LoadMixFile = [&manager, this, Dir, &LoadNestedMix, IgnoredMixes](const char* Mix, int Parent = 0, bool addToRA2 = false)
		{
			if (IgnoredMixes.contains(STDHelpers::ToUpperCase(Mix)))
			{
				Logger::Raw("[ExtMixLoader] %s ignored!\n", Mix);
				return false;
			}
			FString FullPath = Dir + Mix;
			int parent = -1;
			auto id = manager.LoadMixFile(FullPath, &parent);
			if (id)
			{
				if (parent >= 0)
					Logger::Raw("[ExtMixLoader] %04d - %s loaded.\n", id, Mix);
				else
					Logger::Raw("[ExtMixLoader] %04d - %s loaded.\n", id, FullPath);
				TrackMix(id, Mix, Parent);
				LoadNestedMix(LoadNestedMix, Mix, id, addToRA2);
				if (addToRA2)
				{
					CLoadingExt::Ra2dotMixes.insert(id);
				}
				return ExtConfigs::DisableDirectoryCheck || id;
			}
			if (std::filesystem::exists(FullPath.c_str()))
			{
				Logger::Raw("[ExtMixLoader] %s failed!\n", Mix);
			}
			return ExtConfigs::DisableDirectoryCheck || id;
		};

		if (IgnoredMixes.contains("FA2EXTRA.MIX"))
		{
			Logger::Raw("[ExtMixLoader] %s ignored!\n", "fa2extra.mix");
		}
		else
		{
			FString fa2extra = CFinalSunApp::Instance->ExePath();
			fa2extra += "\\";
			fa2extra += "fa2extra.mix";
			if (auto id = manager.LoadMixFile(fa2extra))
			{
				Logger::Raw("[ExtMixLoader] %04d - %s loaded.\n", id, fa2extra);
				LoadNestedMix(LoadNestedMix, "fa2extra.mix", id);
			}
			else
			{
				Logger::Raw("[ExtMixLoader] %s failed!\n", fa2extra);
			}
		}

		auto loadLanguages = [&]() {
			LoadMixFile("LANGMD.MIX");
			LoadMixFile("LANGUAGE.MIX");
		};
		if (!ExtConfigs::AresMixOrder) loadLanguages();
		FString format = "EXPAND" + CINI::FAData->GetString("Filenames", "MixExtension", "MD") + "%02d.MIX";
		for (int i = 99; i >= 0; --i)
		{
			FString filename;
			filename.Format(format, i);
			LoadMixFile(filename);
		}

		if (ExtConfigs::AresMixOrder) LoadMixFile("ARES.MIX");
		if (!LoadMixFile("RA2MD.MIX", 0, true))		return false;
		if (!LoadMixFile("RA2.MIX", 0, true))		return false;
		if (!LoadMixFile("CACHEMD.MIX", 0, true))	return false;
		if (!LoadMixFile("CACHE.MIX", 0, true))		return false;
		if (!LoadMixFile("LOCALMD.MIX", 0, true))	return false;
		if (!LoadMixFile("LOCAL.MIX", 0, true))		return false;

		if (ExtConfigs::AresMixOrder) loadLanguages();
		LoadMixFile("AUDIOMD.MIX");
		// Init_Expansion_Mixfiles
		// ECACHE and ELOCAL
		WIN32_FIND_DATA fd;
		HANDLE hf = FindFirstFile(Dir + "ECACHE*.MIX", &fd);
		if (hf != INVALID_HANDLE_VALUE)
		{
			do
			{
				if (fd.dwFileAttributes & (FILE_ATTRIBUTE_TEMPORARY | FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_HIDDEN))
					continue;
				LoadMixFile(fd.cFileName);
			} while (FindNextFile(hf, &fd));
			FindClose(hf);
		}
		hf = FindFirstFile(Dir + "ELOCAL*.MIX", &fd);
		if (hf != INVALID_HANDLE_VALUE)
		{
			do
			{
				if (fd.dwFileAttributes & (FILE_ATTRIBUTE_TEMPORARY | FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_HIDDEN))
					continue;
				LoadMixFile(fd.cFileName);
			} while (FindNextFile(hf, &fd));
			FindClose(hf);
		}

		// Init_Secondary_Mixfiles
		if (!LoadMixFile("CONQMD.MIX", 0, true))		return false;
		if (!LoadMixFile("GENERMD.MIX", 0, true))	return false;
		if (!LoadMixFile("GENERIC.MIX", 0, true))	return false;
		if (!LoadMixFile("ISOGENMD.MIX", 0, true))	return false;
		if (!LoadMixFile("ISOGEN.MIX", 0, true))		return false;
		if (!LoadMixFile("CONQUER.MIX", 0, true))	return false;

		if (IgnoredMixes.contains("MARBLE.MIX"))
		{
			Logger::Raw("[ExtMixLoader] %s ignored!\n", "MARBLE.MIX");
		}
		else
		{
			//MARBLE should be ahead of normal theater mixes
			FString FullPath = CFinalSunAppExt::ExePathExt();
			FullPath += "\\MARBLE.MIX";
			int id = manager.LoadMixFile(FullPath);
			if (id)
			{
				Logger::Raw("[ExtMixLoader] %04d - %s loaded.\n", id, FullPath);
				CFinalSunApp::Instance->MarbleLoaded = TRUE;
				LoadNestedMix(LoadNestedMix, "MARBLE.MIX", id);
			}
			else
			{
				if (LoadMixFile("MARBLE.MIX"))
					CFinalSunApp::Instance->MarbleLoaded = TRUE;
				else
				{
					CFinalSunApp::Instance->MarbleLoaded = FALSE;
					FString pMessage = Translations::TranslateOrDefault("MarbleMadnessNotLoaded",
						"Failed to load marble.mix! Framework mode won't be able to use!");
					::MessageBox(NULL, pMessage, Translations::TranslateOrDefault("Error", "Error"), MB_OK | MB_ICONEXCLAMATION);
				}
			}
		}

		// Init_Theaters
		if (!ExtConfigs::UseStrictNewTheater) LoadMixFile("TEMPERATMD.MIX", 0, true);
		LoadMixFile("TEMPERAT.MIX", 0, true);
		LoadMixFile("TEM.MIX", 0, true);
		LoadMixFile("ISOTEMMD.MIX", 0, true);
		LoadMixFile("ISOTEMP.MIX", 0, true);

		LoadMixFile("SNOWMD.MIX", 0, true);
		LoadMixFile("ISOSNOMD.MIX", 0, true);
		LoadMixFile("SNOW.MIX", 0, true);
		LoadMixFile("ISOSNOW.MIX", 0, true);
		LoadMixFile("ISOSNO.MIX", 0, true);
		LoadMixFile("SNO.MIX", 0, true);

		LoadMixFile("URBANMD.MIX", 0, true);
		LoadMixFile("ISOURBMD.MIX", 0, true);
		LoadMixFile("URBAN.MIX", 0, true);
		LoadMixFile("ISOURB.MIX", 0, true);
		LoadMixFile("URB.MIX", 0, true);

		LoadMixFile("DESERT.MIX", 0, true);
		LoadMixFile("ISODES.MIX", 0, true);
		LoadMixFile("ISODESMD.MIX", 0, true);
		LoadMixFile("DES.MIX", 0, true);
		LoadMixFile("DESERTMD.MIX", 0, true);

		LoadMixFile("URBANNMD.MIX", 0, true);
		LoadMixFile("ISOUBNMD.MIX", 0, true);
		LoadMixFile("URBANN.MIX", 0, true);
		LoadMixFile("ISOUBN.MIX", 0, true);
		LoadMixFile("UBN.MIX", 0, true);

		LoadMixFile("LUNARMD.MIX", 0, true);
		LoadMixFile("ISOLUNMD.MIX", 0, true);
		LoadMixFile("LUNAR.MIX", 0, true);
		LoadMixFile("ISOLUN.MIX", 0, true);
		LoadMixFile("LUN.MIX", 0, true);

		LoadMixFile("AUDIO.MIX", 0, false);

		FString theme;
		theme.Format("THEME%s.MIX", CINI::FAData->GetString("Filenames", "MixExtension", "MD"));
		LoadMixFile(theme, 0, false);
	}

	AudioBagSound::LoadIndexes();

	return true;
}