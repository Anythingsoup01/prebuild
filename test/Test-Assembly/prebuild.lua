-- Not part of the other tests, since it only works on x86-64 Linux with NASM.
-- Run it with: prebuild cmake test/Test-Assembly
Workspace = {
  name = "Test-Assembly-Wks",
  -- NASM fails if it's given this one
  flags = "-fno-exceptions",
  asmflags = "-DFROM_WORKSPACE=1",
}

Project = {
  name = "Test-Assembly",
  kind = "Test",
  language = "C++",
  dialect = "20",

  files = {
    "src/main.cpp",
  },

  -- NASM fails if it's given this one
  flags = "-fno-rtti",

  filters = {
    {
      type = "system",
      param = "linux",

      files = { "src/*.asm", "src/*.s", "src/*.S" },
      links = "Test-Assembly-Only",
      defines = "HAS_ASSEMBLY",
      -- Every assembly file needs this one
      asmflags = "-DFROM_ASMFLAGS=1",
    },
    {
      type = "configuration",
      param = "Debug",
      asmflags = "-DFROM_DEBUG=1",
    },
  },
}

-- No C++ files, which CMake can't link by itself
Project = {
  name = "Test-Assembly-Only",
  kind = "SharedLib",
  language = "ASM",

  filters = {
    {
      type = "system",
      param = "linux",

      files = "src/only/*.asm",
    },
  },
}
