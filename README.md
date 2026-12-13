# GameBOX official GOG plugin

Windows x64 store adapter for GameBOX Plugin API 1. The host handles the login window, library database, download queue and removal confirmation. This process speaks JSON-RPC over stdio and uses heroic-gogdl for GOG operations. The private profile under GAMEBOX_PLUGIN_DATA reuses the existing GameBOX gog directory. Never package or commit profile data.

## Build and check

Use Visual Studio 2022, CMake and Qt 6.8.3 MSVC x64 (Core and Network). Set CMAKE_PREFIX_PATH to your Qt installation and add its bin directory to PATH. The first build requires network access for pinned dependencies.

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
python test_package.py build/Release/gog/plugin.exe
cpack --config build/CPackConfig.cmake -C Release -B build
```

The offline smoke test does not require a GOG account. The ZIP uses the GameBOX Qt runtime and TLS plugins. GameBOX pins the adapter, manifest and helper at build time. See NOTICE.md for third-party distribution details.
