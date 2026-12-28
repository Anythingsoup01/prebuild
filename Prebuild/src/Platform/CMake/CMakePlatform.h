#pragma once

#include "Core/Platform.h"

#include <map>
#include <set>

namespace Prebuild {
class CMakePlatform : public Platform {
private:
public:
  CMakePlatform(const WorkspaceConfig &workspaceConfig,
                const std::vector<ProjectFileConfig> &fileConfigs);

private:
  void Build();
  std::string BuildConfigurations();
  std::string BuildEnableLanguages();
  std::string BuildRequired();
  std::string BuildEnableTesting();
  std::string BuildOptions();
  std::string BuildProjectFiles(const std::string &projName, const std::vector<std::filesystem::path>& files, const std::filesystem::path &relPath, const std::string &condition, const std::string &config = "");
  std::string BuildProjectKind(const ProjectConfig &proj);
  std::string BuildProjectKind(const std::string &projName, const KindType &projKind);
  std::string BuildProjectLanguage(const std::string &projName, const LanguageType &projLang, const std::string &projDialect);
  std::string BuildProjectIncludeDirs(const std::string &projName, const std::vector<std::filesystem::path> &projIncludeDirs, const std::string &config = "");
  std::string BuildProjectLinks(const std::string &projName, const std::vector<std::string> projLinks, const std::string &config = "");
  std::string BuildProjectFlags(const std::string &projName, const std::vector<std::string> &projFlags, const std::vector<std::string> &projAsmFlags, const std::string &config = "");
  std::string BuildProjectDefines(const std::string &projName, const std::vector<std::string> projDefines, const std::string &config = "");
  
  std::string BuildProject(ProjectConfig &proj, const std::filesystem::path &relPath);

  // Gives a test the include directories of the projects it links
  std::string BuildTestIncludeDirs(const std::string &projName, const std::vector<std::string> &links, const std::string &config = "");

  std::string BuildFilter(const FilterConfig &cfg);

private:
  WorkspaceConfig m_WorkspaceConfig;
  std::vector<ProjectFileConfig> m_FileConfigs;

  // CMake names of the languages to enable, grouped by the if() they are needed in.
  // An empty condition means always. Filled in while the projects are built
  std::map<std::string, std::set<std::string>> m_Languages;
};
} // namespace Prebuild
