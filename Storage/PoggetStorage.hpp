#pragma once
#include "VinaStorage.hpp"
#include "ContainerFolderProfiles.hpp"
#include "ArchiveStorage.hpp"

inline void CommitArchiveConfiguration(PoggetCore::ArchiveStorage::Document document,
	const VinaStorage& storage) noexcept {
	try { PoggetCore::ArchiveStorage::Active.Commit(document, storage); }
	catch (const std::exception& error) {
		PoggetCore::PoggetLogger::Log(L"Archive", L"WARNING", UTF8ToWString(error.what()));
	}
	catch (...) {
		PoggetCore::PoggetLogger::Log(L"Archive", L"WARNING", L"Could not publish archive changes. The local copy is retained.");
	}
}

class PoggetSettingsStorage : public VinaStorage {
public:
	void Save() {
		VinaStorage::Save();
		CommitArchiveConfiguration(PoggetCore::ArchiveStorage::Document::Preferences, *this);
	}
};

inline PoggetSettingsStorage PoggetMain;

inline bool IsPerResolutionMemoryEnabled() {
	return PoggetMain.GetFromRoot<int>(L"PoggetRef", L"ResolutionAdaptationMode", 1) == 1;
}

class PoggetDesktopContainerStorage : public VinaStorage {
	PoggetCore::ContainerFolderProfiles::Store folderProfiles_;
	bool folderProfilesEnabled_ = false;
public:
	void Load(const std::wstring& filename) {
		VinaStorage::Load(filename);
		folderProfilesEnabled_ =
			PoggetCore::ContainerFolderProfiles::PreserveLegacyConfiguration(*this, filename);
		if (folderProfilesEnabled_) folderProfiles_.Initialize(*this, IsPerResolutionMemoryEnabled());
	}
	void SaveLocal() {
		if (folderProfilesEnabled_) folderProfiles_.Save(*this, false, false, IsPerResolutionMemoryEnabled());
		else VinaStorage::Save();
	}
	bool FolderProfilesEnabled() const noexcept { return folderProfilesEnabled_; }
	void RetryFolderProfiles() {
		if (folderProfilesEnabled_ &&
			GetFromRoot<std::wstring>(PoggetCore::ManagedContainerDirectory::RenameRoot, L"id").empty())
			folderProfiles_.Retry(*this, true);
	}
	void Save();
};

class PoggetQuickPanelStorage : public VinaStorage {
public:
	void Save();
};

class PoggetMagWinStorage : public VinaStorage {
public:
	void Save();
};

inline PoggetDesktopContainerStorage DesktopContainerStorage;
inline PoggetMagWinStorage MagWinStorage;
inline PoggetQuickPanelStorage QuickPanelStorage;

inline bool IsFileIntegrityVerificationEnabled() {
	try {
		return PoggetMain[L"PoggetRef"][L"verifyFileIntegrity"].get<bool>(false);
	}
	catch (...) {
		return false;
	}
}
