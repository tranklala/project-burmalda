# Third-party components

## raylib 5.5

- Upstream: https://github.com/raysan5/raylib
- License: zlib
- Location: `third_party/raylib-win64/raylib-5.5_win64_mingw-w64/`
- Full license text: `third_party/raylib-win64/raylib-5.5_win64_mingw-w64/LICENSE`

The Windows package ships headers, `libraylib.a`, `libraylibdll.a` and `raylib.dll`.
This project links the static `libraylib.a`; the DLL is not required at runtime.

On Linux/macOS CMake uses a system raylib installation or downloads raylib 5.5 with
`FetchContent`; that copy is not committed to the repository.

## doctest 2.4.11

- Upstream: https://github.com/doctest/doctest
- License: MIT
- Location: `third_party/doctest/doctest.h`
- The license text is embedded at the top of the header.
