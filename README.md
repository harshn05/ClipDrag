# ClipDrag

A lightweight, portable Windows screenshot clipping utility built with native C++ and Win32 APIs.

## Usage

1. Run `ClipDrag.exe`.
2. Press `Ctrl+Shift+X`.
3. Drag with the left mouse button to select a rectangular screen region.
4. Release to copy the selected image to the clipboard.
5. Paste with `Ctrl+V`. Press `Esc` or right-click to cancel.

ClipDrag stays in the system tray. Right-click its icon to capture or to **Exit**.

## Build with CMake (MSVC or MinGW)

```bash
cmake -GNinja -S . -B build -DCMAKE_BUILD_TYPE=Release 
cd build
ninja
```

The executable is `build/ClipDrag.exe`.

## Portability

No installer, administrator rights, registry changes, or third-party libraries are required. The app registers a global hotkey only while it is running.

## Limitations

Protected video, secure desktop prompts, and some hardware-accelerated surfaces may not be capturable. The clipboard currently receives a `CF_BITMAP` format.
