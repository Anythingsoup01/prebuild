-- The root file. It needs a Workspace, and is the one you run prebuild on.
-- These are normal Lua files, so comments, variables and loops all work.
Workspace = {
  name = "docs-example",

  -- Oldest CMake version allowed to build the project, defaults to "3.20".
  -- The quotes are required, as a number 3.20 would turn into 3.2
  cmakeversion = "3.20",

  -- Allowed build types, the first is used if you don't choose one
  configurations = { "Debug", "Release", "RelWithDebInfo" },

  -- Added to every project
  defines = {
    "EXAMPLE_DEFINE",
    "EXAMPLE_VALUE=1",
  },
  flags = {
    "-Wall",
  },

  -- Switches that start off, turned on with: cmake -S . -B build -DEXAMPLE_SHARED=ON
  -- Use them in an option filter, see external-folder/prebuild.lua
  options = {
    { name = "EXAMPLE_SHARED", description = "Build example-lib as a shared library" },
  },
}

Project = {
  name = "example-app",
  -- These two have to be written exactly like this, capitals included
  kind = "ConsoleApp", -- ConsoleApp, StaticLib, SharedLib or Test
  language = "C++",    -- C++, C or ASM
  dialect = "17",      -- The C or C++ standard, depending on the language

  -- Precompiled header
  pch = "src/pch.h",

  files = {
    "src/main.cpp",      -- One file
    "src/core/*.cpp",    -- Every .cpp directly in src/core
    "src/tools/**.cpp",  -- Every .cpp in src/tools and all folders below it
    -- Assembly works too: .s and .S use the compiler, .asm and .nasm use NASM
    -- "src/fast/*.asm",
  },

  includedirs = {
    "include",
  },

  -- Other projects, or libraries installed on the system
  links = {
    "example-lib",
  },
}

-- A program that returns 0 if it passes, run with: ctest --test-dir build
-- It can use the include directories of the projects it links
Project = {
  name = "example-tests",
  kind = "Test",
  language = "C++",
  dialect = "17",

  files = {
    "tests/*.cpp",
  },

  links = {
    "example-lib",
  },
}

-- Adds another folder, see external-folder/prebuild.lua.
-- For more than one, repeat the line
External = "external-folder"

-- The same as a table. With ignore_prebuild_files = true, the folder's
-- prebuild.lua isn't read and its own CMakeLists.txt is used as it is
-- External = { path = "external-folder", ignore_prebuild_files = false }
