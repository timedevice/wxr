# Compatibility

Programs that have been tested on WXR. If you'd like an app to be tested or to get a fix attempt, open an issue. This list can have inaccuracies.

Tested on: Windows 7 SP1 x64, VxKex `1.2.1.2229`, Windows 10 ISO build `19045.3803`.

| Status | Meaning |
|---|---|
| Works | Most or all features work. |
| Partial | Starts and is usable, with some features missing or broken. |
| Starts | Opens but is barely or not usable. |
| Fails | Does not open. |

## Apps

| App | Status | Notes |
|---|---|---|
| Calculator | Works | Full functionality excluding Graphing mode. |
| Media Player | Partial | Proper file handling, decoding and playback of most audio file types, and CD drive support. Video playback is not functional. |
| Windows Clock | Partial | Features like World Clock or signing in fail. |
| Microsoft Store | Works | Can browse, when signed in downloading / installing / uninstalling works for apps that are not encrypted. (Requires MSA component from installer) |
| WinUI 3 Gallery | Works | Large majority of controls work. |
| Notepad (Win11) | Works | Fully functional excluding AI tools and logging in; can have rendering bugs. |
| App Installer | Works | Installs .msix / .appxbundle / .appinstaller files. Assigns as default opener for app package files. |
| Accounts Control | Starts | Windows 10's system UWP accounts app. Works, but list is blank for the time being. |
| Sound Recorder | Starts | Opens, renders, but fails in many places. |
| Paint 3D | Works | Fully functional excluding "3D Library" features. |
| Paint (Win11) | Fails | Used to work without proper canvas rendering, now fails. |
| Claude App | Works | Fully functional. |
| Photos | Starts | Opens and idles in background, UI fails to render, properly responds to Open With on files. |
| Photos Legacy | Partial | Functional excluding photo or video editing. |

## Games

| Game | Status | Notes |
|---|---|---|
| Minecraft for Windows (Bedrock) | Partial | Runs as trial mode, missing internet connection, logging in, controller support, otherwise fully playable. |
| Microsoft Minesweeper | Works | Playable. |
| Angry Birds 2 | Works | Fully playable. |

