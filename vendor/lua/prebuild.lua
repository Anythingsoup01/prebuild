-- Lua 5.4.9, from https://www.lua.org/ftp/lua-5.4.9.tar.gz
-- SHA-256: 2335b6c582a52654f94612bf10d2f4672805d05329aa6568b1d8cd9e5c6fb8e6
-- src/ is unmodified, but lua.c, luac.c and the Makefile are left out, since
-- they are only for the standalone lua and luac programs.
-- The license is at the bottom of src/lua.h
Project = {
  name = "lua",
  kind = "StaticLib",
  language = "C",
  dialect = "99",

  files = {
    "src/*.c",
  },

  -- Enables io.popen and safer temporary files
  filters = {
    {
      type = "system",
      param = "linux",
      defines = "LUA_USE_POSIX",
    },
    {
      type = "system",
      param = "macos",
      defines = "LUA_USE_POSIX",
    },
  },
}
