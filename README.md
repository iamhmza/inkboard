# Inkboard

Inkboard is a Windows screen annotation app built with [Blood](https://github.com/anomalyco/blood) and Win32.

[Download Inkboard.exe for Windows x64](https://github.com/iamhmza/inkboard/releases/latest/download/Inkboard.exe) · [Release notes](https://github.com/iamhmza/inkboard/releases/latest)

Open **Inkboard.exe** to freeze the display under the mouse pointer. Draw by holding the left mouse button. Press **Ctrl+S** to choose a PNG file and finish. Canceling the dialog keeps the drawing open.

![Inkboard toolbar and a drawing on a sample background](preview.png)

## Keep Inkboard ready

After the first launch, Inkboard stays in the notification area when you save or close a board. Press **Ctrl+Shift+F8** anywhere to capture the monitor under your pointer. Press it again to minimize the board, then again to resume the same drawing. Clicking the yellow pen icon or opening the app again also brings back a minimized drawing.

**Start with Windows** is off by default. To enable it, put Inkboard.exe where you plan to keep it, then right-click the yellow pen icon near the clock and select **Start with Windows**. Look under the hidden icons arrow if necessary. Inkboard will start in the tray at sign-in without taking a screenshot. Select the same option again to remove the startup shortcut before moving or deleting the app.

To exit completely, right-click the icon and choose **Quit Inkboard**. Inkboard asks before discarding unsaved marks.

To launch directly into the tray without enabling startup, run this from the folder containing Inkboard.exe.

```powershell
.\Inkboard.exe --tray
```

## Drawing

| Key or gesture | Action |
| --- | --- |
| P / H | Pen / translucent highlighter |
| A / R / O | Arrow / rectangle / ellipse |
| E | Erase ink to reveal the original screen |
| 1–7 | Choose a color from left to right |
| Mouse wheel | Change stroke width |
| Ctrl+Z / Ctrl+Y | Undo / redo |
| Delete | Clear the board. Undo restores it. |
| Tab | Hide or show the toolbar |
| Ctrl+M or the minus button | Minimize to the tray with your drawing and undo history intact |
| Ctrl+Shift+F8 | Capture, minimize, or restore the board from any app |
| Drag the six dots | Move the toolbar |
| Ctrl+C | Copy the annotated screen and keep editing |
| Ctrl+S | Save a full-resolution PNG |
| Esc | Cancel a stroke or close the board. Unsaved marks prompt for confirmation. |

Only the selected monitor is captured. The toolbar, tooltips and pointer stay out of the export. The image stays in memory while minimized. Saving or closing the board releases it. Inkboard makes no network requests. Windows may mask protected video or secure windows.

## Building on Windows x64

Built with Blood 0.0.24, Clang 23, Visual Studio 2022 C++ tools and the Windows SDK. Blood's Windows support is experimental. The executable uses Windows APIs and the Microsoft Visual C++ runtime.

```powershell
blood test
blood check
blood lint
blood build -o Inkboard.exe
```

`board.blood` owns the drawing state, geometry, history, hit testing and shortcuts. `main.blood` runs the event loop, controls the toolbar and replays strokes. `windows.cpp` supplies the Win32 window, monitor capture, system tray, GDI+ drawing primitives, clipboard and PNG dialog through Blood's native interface.

Run `pwsh -File tests/verify.ps1` to verify PNG pixels and the startup shortcut in a sibling inkboard-qa folder. This leaves your actual Startup folder unchanged.

Quit any running Inkboard instance before running `pwsh -File tests/window.ps1` on an interactive desktop. It checks shortcut registration and release, sends the hotkey message, cancels Save As, and tests minimize, restore, duplicate launches, and closing a board with unsaved marks.
