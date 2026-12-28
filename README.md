# Inkboard

Inkboard is a Windows screen annotation app built with [Blood](https://github.com/anomalyco/blood) and Win32.

[Download Inkboard.exe for Windows x64](https://github.com/iamhmza/inkboard/releases/latest/download/Inkboard.exe) · [Release notes](https://github.com/iamhmza/inkboard/releases/latest)

Open **Inkboard.exe** to freeze the display under the mouse pointer. Draw by holding the left mouse button. Press **Ctrl+S** to choose a PNG file and finish. Canceling the dialog keeps the drawing open.

![Inkboard toolbar and a drawing on a sample background](preview.png)

## Capture with a shortcut

Run this command in PowerShell from the folder containing Inkboard.exe.

```powershell
.\Inkboard.exe --tray
```

Press **Ctrl+Shift+F8** whenever you need a new board. Saving or dismissing the board returns to the tray. Click the yellow pen icon to capture or right-click it to quit.

You can also create a Windows shortcut to Inkboard.exe and append ` --tray` after the closing quote in its **Target** field.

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
| Drag the six dots | Move the toolbar |
| Ctrl+C | Copy the annotated screen and keep editing |
| Ctrl+S | Save a full-resolution PNG |
| Esc | Cancel a stroke or close the board. Unsaved marks prompt for confirmation. |

Only the selected monitor is captured. The toolbar, tooltips and pointer stay out of the export. The app holds the image in memory until you save, copy, or close. It makes no network requests and registers no startup task. Windows may mask protected video or secure windows.

## Building on Windows x64

Built with Blood 0.0.24, Clang 23, Visual Studio 2022 C++ tools and the Windows SDK. Blood's Windows support is experimental. The executable uses Windows APIs and the Microsoft Visual C++ runtime.

```powershell
blood test
blood check
blood lint
blood build -o Inkboard.exe
```

`board.blood` owns the drawing state, geometry, history, hit testing and shortcuts. `main.blood` runs the event loop, controls the toolbar and replays strokes. `windows.cpp` supplies the Win32 window, monitor capture, system tray, GDI+ drawing primitives, clipboard and PNG dialog through Blood's native interface.

Run `pwsh -File tests/verify.ps1` for the synthetic drawing test. It builds a separate fixture in a sibling inkboard-qa directory and checks pixels in the PNG. Run `pwsh -File tests/window.ps1` on an interactive desktop to open both launch modes, exercise the Save dialog and cancel it. Quit an existing tray instance first to free the shortcut. The window test posts the Windows hotkey message to the test instance.
