#pragma once
#include "Core.h"
#include "Core/Utils.h"

#include <lua.hpp>

const size_t NPOS = std::string::npos;

namespace Prebuild {
class Platform {
public:
  enum class ProjectType {
    INLINE,
    EXTERNAL,
  };

  enum class KindType {
    STATICLIB,
    SHAREDLIB,
    CONSOLEAPP,
  };

  enum class LanguageType {
    C,
    CXX,
  };

  enum class ArchitectureType {
    X86,
    X64,
  };

  enum class KeywordType {
    WORKSPACE,
    PROJECT,
    FILTER,
    FILEPATH,
  };

public:
  struct WorkspaceConfig {
    std::filesystem::path WorkingDirectory;
    std::string Name;
    ArchitectureType Architecture;

    std::vector<std::string> Configurations;
    std::vector<std::string> Defines;
    std::vector<std::string> CompileFlags;

    std::vector<std::string> Externals;
  };

  struct ProjectConfig;

  struct FilterConfig {
    std::string Type;
    std::string Param;
    std::vector<std::filesystem::path> Files;
    std::vector<std::string> Defines;
    std::vector<std::string> Links;
    std::vector<std::string> CompileFlags;
    ProjectConfig *ParentProject;
  };

  struct ProjectConfig {
    std::string Name;
    std::string Dialect;
    LanguageType Language = LanguageType::CXX;
    KindType Kind = KindType::CONSOLEAPP;

    std::string PrecompiledHeader;

    std::filesystem::path WorkingDirectory;

    std::vector<std::filesystem::path> Files;
    std::vector<std::filesystem::path> IncludedDirectories;
    std::vector<std::string> Defines;
    std::vector<std::string> Links;
    std::vector<std::string> CompileFlags;

    std::vector<FilterConfig> Filters;
  };

  struct ProjectFileConfig {
    std::filesystem::path Directory;
    std::vector<ProjectConfig> Projects;
    std::vector<std::string> Externals;
  };

  WorkspaceConfig m_WorkspaceConfig;

public:
  Platform() = default;
  Platform(const Utils::System &system,
           const std::filesystem::path &searchDirectory =
               std::filesystem::current_path());
  ~Platform() {}
  static bool StrEqual(const std::string &in, const std::string &check);

private:
  // Runs a prebuild.lua, leaving a list of its { keyword, value } declarations on
  // top of the Lua stack. On failure, prints the error and leaves nothing.
  bool LoadFile(lua_State *L, const std::filesystem::path &filePath);

  WorkspaceConfig GetWorkspaceVariables(lua_State *L);
  ProjectConfig GetProjectVariables(lua_State *L);

  FilterConfig ProcessFilter(lua_State *L);

  ArchitectureType StringToArchitectureType(const std::string &archStr);
  LanguageType StringToLanguageType(const std::string &langStr);
  KindType StringToKindType(const std::string &kindStr);

  Scope<Platform> Create(const WorkspaceConfig &workspaceConfig,
                         const std::vector<ProjectFileConfig> &fileConfigs);

private:
  Utils::System m_System;
  std::filesystem::path m_SearchDirectory;
};
} // namespace Prebuild
