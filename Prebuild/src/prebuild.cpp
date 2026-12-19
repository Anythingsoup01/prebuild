#include "Core/Platform.h"
#include "Core/Utils.h"
#include <exception>

// Returns 0 on success and 1 on any error, so scripts can tell them apart
int main(int argc, char **argv) {
  if (argc < 2) {
    Utils::PrintError("Not enough arguments provided!");
    return 1;
  }
  if (argc > 3) {
    Utils::PrintError("Too many arguments provided!");
    return 1;
  }

  Utils::System system = Utils::GetSystem(argv[1]);
  if (system == Utils::System::NONE) {
    Utils::PrintError("Unknown system \"" + std::string(argv[1]) + "\", expected cmake");
    return 1;
  }

  try {
    std::filesystem::path currentPath = std::filesystem::current_path();
    if (argc == 3) {
      currentPath /= argv[2];
    }
    Prebuild::Platform platform(system, currentPath);
  } catch (const std::exception &e) {
    Utils::PrintError(e.what());
    return 1;
  }
  return 0;
}
