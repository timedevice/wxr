/* wxrhandler.exe - template of the per-app handler exes that wxr sync writes to
   <root>\ProgramData\Shell\Handlers\<AUMID>.exe, each with the app's name (FileDescription) and icon. Windows 7 names
   and draws "Open with" entries from the exe on a ProgID's command line, so every app needs its own. Explorer and
   ShellExecute launch through the ProgID's DelegateExecute (the broker); this exe runs only for a program that reads
   the command line and starts it itself. Then it passes its arguments on to <root>\Layer\wxr.exe. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

int WINAPI wWinMain(HINSTANCE hi, HINSTANCE hp, LPWSTR cl, int show)
{
    WCHAR self[MAX_PATH], cmd[32768], *s;
    const WCHAR *tail = GetCommandLineW();
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    int up;
    (void)hi;
    (void)hp;
    (void)cl;
    (void)show;
    GetModuleFileNameW(NULL, self, MAX_PATH);
    /* <root>\ProgramData\Shell\Handlers\x.exe -> <root> */
    for (up = 0; up < 4; up++) {
        if (!(s = wcsrchr(self, L'\\'))) {
            return 1;
        }
        *s = 0;
    }
    /* skip this exe's own name on the command line */
    if (*tail == L'"') {
        tail = wcschr(tail + 1, L'"');
        tail = tail ? tail + 1 : L"";
    } else {
        while (*tail && *tail != L' ' && *tail != L'\t') {
            tail++;
        }
    }
    wsprintfW(cmd, L"\"%s\\Layer\\wxr.exe\"", self);
    lstrcatW(cmd, tail);
    ZeroMemory(&si, sizeof si);
    si.cb = sizeof si;
    if (!CreateProcessW(NULL, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
        return 1;
    }
    AllowSetForegroundWindow(pi.dwProcessId);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return 0;
}
