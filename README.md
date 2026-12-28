# Prebuild
## My own custom build generator, inspired by premake5

Describe your project in `prebuild.lua`, and Prebuild generates the `CMakeLists.txt` files for it.

### To install
You need CMake 3.20 or newer, and a C and C++20 compiler. Lua is included, so it doesn't need to be installed.

```
git clone https://github.com/Anythingsoup01/prebuild /desired/path/to/repo
cd /desired/path/to/repo
./install.sh
```
This builds Prebuild and installs it to `~/.local/bin`, which needs to be on your `PATH`. To install it somewhere else, use `PREFIX=/usr/local ./install.sh`

To update, run this in the same folder:
```
./install.sh --update
```
Without `--update` the script installs the code as it is, including your own changes.

#### Without the script
```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```
On Linux the program is then at `build/prebuild`.

### To use
```
cd /path/to/project
prebuild cmake
```
To run it on another folder, add the path: `prebuild cmake path/to/root`

Prebuild exits with 0 on success and 1 on any error. Errors in a `prebuild.lua` are found before anything is written, so your existing `CMakeLists.txt` files are left alone.

> `CMakeLists.txt` files next to a `prebuild.lua` are overwritten, so make your changes in `prebuild.lua`

### Supported systems
cmake<br/>

### Syntax
A small project looks like this:
```lua
Workspace = {
  name = "my-workspace",
}

Project = {
  name = "my-app",
  kind = "ConsoleApp",
  language = "C++",
  dialect = "20",

  files = {
    "src/**.cpp",
  },
}
```
The [docs](docs) folder has a larger example with every option. Anything that takes a list also accepts a single string.

#### Workspace
Required in the root file. A `Workspace` inside an external is ignored with a warning, so a project can work both alone and as an external.

| Option | Description |
|---|---|
| `name` | Name of the workspace |
| `cmakeversion` | Oldest CMake version allowed, in quotes. Defaults to `"3.20"` |
| `defines` | Defines for every project |
| `flags` | C and C++ compiler flags for every project |
| `asmflags` | Assembler flags for every project |
| `configurations` | Allowed build types, the first is the default. See below |
| `options` | Switches set with `cmake -DNAME=ON`, used by option filters. See below |

#### Project
A file can have any number of projects.

| Option | Description |
|---|---|
| `name` | Name of the project, used by other projects to link to it |
| `kind` | `ConsoleApp` (default), `StaticLib`, `SharedLib` or `Test` |
| `language` | `C++` (default), `C` or `ASM` |
| `dialect` | The C or C++ standard, such as `"20"`. Not used for `ASM` |
| `pch` | Precompiled header |
| `files` | Source files, can use wildcards |
| `includedirs` | Include directories |
| `required` | Packages that have to be installed. See below |
| `links` | Projects or libraries to link |
| `defines` | Defines, also passed on to projects that link this one |
| `flags` | C and C++ compiler flags, one per entry |
| `asmflags` | Assembler flags, one per entry. See below |
| `filters` | Values for one system, configuration or option, see below |

`kind` and `language` have to be written exactly as above, anything else is an error. Options that Prebuild doesn't know give a warning and are ignored.

#### Assembly
Add assembly files to `files`, next to the C or C++ ones. The extension decides which assembler is used:

| Extension | Assembler |
|---|---|
| `.s`, `.S` | The one that comes with the C or C++ compiler (GCC or Clang) |
| `.asm`, `.nasm` | [NASM](https://www.nasm.us), which has to be installed |

```lua
files = { "src/*.cpp", "src/*.asm" },
flags = { "-Wall" },   -- only for C and C++
asmflags = { "-g" },   -- only for assembly
```
Flags like `-m32` that both need have to be in both lists. `defines` are given to both.

An assembler is only looked for if it's used. Put files for one system in a `system` filter, so the others don't need its assembler.

For a project with only assembly files, use `language = "ASM"`. It still needs a C compiler, which links it, so a program starts at `main`. If it links a C++ library, use `language = "C++"` instead. Projects that mix assembly with C or C++ also keep `C` or `C++`.

#### Configurations
```lua
configurations = { "Debug", "Release", "RelWithDebInfo" }
```
Without `-DCMAKE_BUILD_TYPE`, the first one is used. Any other build type is an error. If you leave `configurations` out, CMake decides.

CMake comes with `Debug`, `Release`, `RelWithDebInfo` (release with debug info) and `MinSizeRel`. You can add your own names too, but those start without any compiler flags, so add them with a `configuration` filter.

#### Options
```lua
options = {
  { name = "MYLIB_SHARED", description = "Build mylib as a shared library" },
},
```
Names can only use letters, digits and `_`. Options start off. Turn one on with `cmake -S . -B build -DMYLIB_SHARED=ON`, then use it in an `option` filter. CMake remembers the value in the build folder, so it stays on until you pass `-DMYLIB_SHARED=OFF` or delete the folder.

Options are shared with every project that includes yours, so give them a prefix like `MYLIB_` rather than a plain `SHARED`. An option filter with a name that isn't declared here gives a warning, but still works with `-D`.

#### Required packages
```lua
required = { "Threads", "ZLIB 1.2" },
links = { "Threads::Threads", "ZLIB::ZLIB" },
```
These are written to the `CMakeLists.txt` of the root file, so every project can use them.

CMake stops with an error if a package isn't installed. It only checks, so you have to install them yourself. A version is optional, and is usually the oldest one allowed.

The names are the ones CMake uses in `find_package`, which can differ from the name in your package manager. What to put in `links` is listed in the documentation of each package.

#### Tests
```lua
Project = {
  name = "my-lib-tests",
  kind = "Test",
  language = "C++",
  dialect = "20",

  files = { "tests/*.cpp" },
  links = { "my-lib" },
}
```
A test is a program that returns 0 if it passes, and anything else if it fails. Build the project, then run every test with:
```
ctest --test-dir build --output-on-failure
```
With Visual Studio, Xcode and other generators with more than one configuration, also add which one to test, like `-C Debug`.

- Tests can use the include directories of the projects they link
- Tests run in the folder of their `prebuild.lua`, so they can open files next to it
- Tests, and the packages only they require, are skipped when another project includes yours

Only libraries can be linked, not a `ConsoleApp`. To test a program, move everything except `main` into a `StaticLib`, and link that in both the program and the test.

#### External
Adds another folder, relative to the current file. Repeat the line to add more.
```lua
External = "libs/one"
External = { path = "libs/two" }                                -- the same as a plain path
External = { path = "framework", ignore_prebuild_files = true }
```
With `ignore_prebuild_files = true`, the folder's `prebuild.lua` isn't read and its `CMakeLists.txt` isn't changed. Use this for a project that is generated on its own, such as a framework inside a template. Its `required` packages and its externals are then left to its own `CMakeLists.txt`, which has to exist.

If the folder has no `prebuild.lua`, its own `CMakeLists.txt` is used as it is. A folder that is already included is skipped with a warning.

#### Wildcards
| Pattern | Matches |
|---|---|
| `src/*.cpp` | `.cpp` files directly in `src` |
| `src/**.cpp` | `.cpp` files in `src` and every folder below it |
| `src/test_*.cpp` | `.cpp` files in `src` starting with `test_` |

Files are searched when you run Prebuild, so run it again after adding or removing files. A pattern that matches nothing gives a warning, and a folder that doesn't exist is an error.

#### Paths
Paths are relative to the `prebuild.lua` they are in. In `files`, `includedirs` and `pch`, start a path with `${WORKSPACEDIR}` to make it relative to the root file instead.

#### Filters
```lua
filters = {
  {
    type = "system",
    param = "linux",
    links = { "pthread" },
  },
  {
    type = "configuration",
    param = "Debug",
    defines = { "APP_DEBUG" },
  },
  {
    type = "option",
    param = "MYLIB_SHARED",
    kind = "SharedLib",
    defines = { "MYLIB_SHARED" },
  },
}
```
| `type` | `param` |
|---|---|
| `system` | `linux`, `windows` or `macos` |
| `configuration` | Any configuration, such as `Debug` or `Release` |
| `option` | An option from the Workspace, used when it's on |

Filters can have `files`, `includedirs`, `defines`, `links`, `flags`, `asmflags`, `required` and `kind`. These are added to the values of the project, except `kind`, which replaces it.

`required` and `kind` only work in `system` and `option` filters, since CMake looks for packages and creates projects before the configuration is known.

`kind` switches a `StaticLib` or `SharedLib` project between those two. Other kinds aren't allowed, since a program can't be linked. If more than one filter with a `kind` matches, the first one is used.

On Linux, a `StaticLib` that is linked into a `SharedLib` has to be built with `-fPIC`, or linking fails with `recompile with -fPIC`. Prebuild doesn't add it, since other static libraries don't need it. Add it to the static library, for example only when the option is on:
```lua
filters = {
  { type = "option", param = "MYLIB_SHARED", flags = { "-fPIC" } },
},
```

CMake's Xcode generator doesn't support `files` in a `configuration` filter.

### License
Prebuild's license is in [LICENSE](LICENSE). Lua is included under the MIT license, found at the bottom of [lua.h](vendor/lua/src/lua.h).
