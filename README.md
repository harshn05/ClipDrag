# ClipDrag

A lightweight, portable Windows screenshot clipping utility built with native C++ and Win32 APIs.

ClipDrag runs quietly in the system tray. Use a global hotkey to select a rectangular region of the desktop and copy it directly to the clipboard.

## Features

- **Global hotkey:** Press `Ctrl+Shift+X` to start a capture.
- **System tray:** Right-click the tray icon to start a capture or exit.
- **Rectangular selection:** Drag with the left mouse button to select a region.
- **Live dimensions:** Displays the current selection width and height.
- **Multi-monitor support:** Captures the virtual desktop, including monitors positioned to the left or above the primary display.
- **DPI awareness:** Uses the best available Windows DPI-awareness mode and scales on-screen labels per monitor.
- **Native and lightweight:** Uses Win32 and GDI APIs without third-party runtime dependencies.

## Usage

1. Run `ClipDrag.exe`.
2. Press `Ctrl+Shift+X`, or double-click the ClipDrag tray icon.
3. Drag with the left mouse button to select a rectangular region.
4. Release the mouse button to copy the selected image to the clipboard.
5. Paste it wherever you need with `Ctrl+V`.

To cancel a selection, press `Esc` or right-click.

To exit ClipDrag, right-click its system tray icon and choose **Exit**.

If `Ctrl+Shift+X` is already registered by another application, ClipDrag will still stay running. You can start captures by double-clicking the tray icon or choosing **Capture** from its context menu.

## Build

ClipDrag uses CMake and Ninja. The same build instructions work with either MSVC or MinGW. Run them from the compiler environment you want to use. CMake detects the available toolchain, and Ninja builds the generated project.

### Requirements

- Windows
- CMake 3.20 or newer
- Ninja
- A C++17-capable Windows toolchain, such as MSVC or MinGW-w64

### Configure and build

From the repository root:

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

The executable is generated at:

```text
build/ClipDrag.exe
```

For MSVC, run the commands in an environment where the MSVC compiler and Windows SDK tools are available. For MinGW, run them in the appropriate MinGW environment. The commands themselves remain the same.

To use a different build directory, replace `build` with the directory of your choice.

## Project layout

```text
ClipDrag/
├── .github/
│   └── workflows/
│       └── build.yml      # MSVC CI build and artifact upload
├── assets/
│   ├── ClipDrag.ico       # Windows application icon
│   ├── ClipDrag.rc.in     # CMake resource script template
│   └── ClipDrag.svg       # Editable icon artwork
├── CMakeLists.txt
├── ClipDrag.cpp
├── LICENSE
├── README.md
└── resource.h             # Shared Windows resource identifiers
```

The checked-in ICO is embedded into the Windows executable through the resource compiler. The SVG is maintained as the editable artwork source.

## How it works

ClipDrag captures the virtual desktop into a bitmap when a capture is started. It then displays a topmost selection overlay using that snapshot, dims the surrounding area, and restores the original pixels inside the active selection. When the mouse button is released, the selected rectangle is copied to the Windows clipboard as a bitmap.

The desktop snapshot remains fixed during selection, so the captured region does not change as the overlay is drawn.

## Portability and privacy

- No installer is required.
- No administrator rights are required for normal use.
- No registry changes are made.
- No third-party libraries are required at runtime.
- The global hotkey is registered only while ClipDrag is running.
- Captures are handled locally and copied to the Windows clipboard.

## Limitations

- Protected video, secure desktop prompts, and some hardware-accelerated surfaces may not be capturable.
- The clipboard receives both `CF_DIB` (top-down 32-bit DIB) and `CF_BITMAP` formats for broad application compatibility.
- If another application owns `Ctrl+Shift+X`, the hotkey shortcut is unavailable, but tray-based capture remains available.
