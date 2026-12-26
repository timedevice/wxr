# Microsoft account sign-in (experimental, unfinished)

WXR signs in to a Microsoft account with **Windows 10's own account stack**, running on Windows 7. Nothing here
reimplements Microsoft's protocol: the Win10 binaries talk to Microsoft's servers themselves. WXR provides the
environment they expect (a host process, a sign-in window, some missing OS functions) and stays out of the data path.

Status: the Microsoft Store's own **Sign in** works with a real account: the account pane, the Library and "Owned" show the
account's data, and the sign-in is still there after the Store is restarted. Signing out and switching accounts are not
tested yet (see [Known gaps](#known-gaps)). Everything is optional (setup component "Microsoft account sign-in") and off by default.

Install it with the setup program, or with `wxrsetup components uwp,msa --iso <Windows 10 ISO>` (the list names every
component to keep). The sign-in window needs Microsoft Edge WebView2; setup and the window itself say so when it is
missing, with a link to Microsoft's download page. The older command line tool WXR Sign-in (`wxrsignin.exe`) is
deprecated: it is no longer installed, and setup removes it.

## What runs where

```
 app (UWP / WinUI)                       WXR broker (wxrsvc.exe)                        sign-in window
 ------------------                      -----------------------                        --------------
 WebAuthenticationCoreManager            TokenBroker.dll   (Win10, in-process)
   (Windows.Security.Authentication      usermgr.dll       (Win10, in-process)          wxrmsaui.exe
    .Web.Core, Win10)  ──factory pipe──► wlidsvc.dll       (Win10, in-process) ◄─RPC─   (WebView2 host of the
                                         starts on first request, not at launch         CloudExperienceHost page)
```

1. The app asks Windows' Web.Core for a token. Web.Core needs the TokenBroker service; in Windows 10 that is a
   service, here the layer asks the broker for the class over the broker pipe (`factory <class> <iid>`).
2. The broker **starts the account services on the first such request** (manual start, like a demand-start service)
   and hands back the marshaled factory. Nothing of them is loaded until then.
3. TokenBroker launches the Microsoft account provider (`MicrosoftAccount.TokenProvider.BackgroundTokenProvider`,
   from Win10's CloudExperienceHost package) which needs a sign-in UI. WXR's `wxrmsaui.exe` is that UI.
4. `wxrmsaui.exe` hosts the page `login.live.com/…/InlineLogin.srf` in a WebView2 control and answers the
   CloudExperienceHost JavaScript bridge (`CloudExperienceHost.*` calls from the page). The user types the
   credentials **into Microsoft's page**; WXR never sees or stores them.
5. When the page finishes it calls `saveAuthStateAndCompleteWebFlow`; the window then calls the provider's
   `ResumeAuthentication`. TokenBroker asks **wlidsvc** (the Microsoft account service) to acquire the tokens.
6. wlidsvc authenticates the device, signs its requests, posts them to `login.live.com/RST2.srf`, decrypts the
   reply and keeps the result (user token, service tickets). The app receives its token from Web.Core.

## Components

| Part | Where | What it does |
|---|---|---|
| Layer (`wxrsys.dll`) | `src/layer` | Win10 API shims the account stack needs (below) |
| Broker (`wxrsvc.exe`) | `src/broker/wxroop.inc`, `wxrsvc.c`, `wxrsvc.rc` | Hosts TokenBroker, UserManager and wlidsvc on demand; serves their factories |
| Sign-in window (`wxrmsaui.exe`) | `src/msa/ui/wxrmsaui.c` | WebView2 host + CloudExperienceHost bridge, plain C over COM vtables |
| Background task stand-in | `src/msa/ondemand` | `OnDemandBrokerClient.dll`: answers TokenBroker's background task sessions; the sign-in does not need the tasks themselves |
| Probes | `src/msa/native` | `acpane_probe.c` (requests a token like an app would), `actprobe.c` (activates a WinRT class) |
| Interface lister | `tools/winmd.py` | Prints interface IDs and vtable order from `.winmd` files (used to write the COM calls) |
| Setup | `src/wxrsetup` | Copies the Win10 files (`[msa]` in `files.txt`), registers the apps and registry keys (`k_msa_keys`) and turns the sign-in on (`environment.ini` `[msa] signin=windows`) |

Win10 files used (copied by setup from the user's own ISO, never shipped): `TokenBroker.dll`, `usermgr.dll`,
`usermgrcli.dll`, `wlidsvc.dll`, `wlidcli.dll`, `msauserext.dll`, `vaultcli.dll`, `Windows.Security.Authentication.Web.Core.dll`,
`MicrosoftAccountWAMExtension.dll`, the AccountsControl and CloudExperienceHost packages, and `en-US\ShCore.dll.mui`.

### What the layer adds for this

Windows 7 lacks several things these DLLs rely on. All are small and live in the layer (`wxrapisets.inc`,
`wxrldr.inc`, `wxrsys.def`, `wxruser.inc`, `wxrbuiltin.inc`, `wxrwin8.inc`):

- **CNG key derivation** (`BCryptKeyDerivation`, SP800-108 counter mode with HMAC): wlidsvc signs its requests with
  keys derived this way. The HMAC itself is Windows 7's own.
- **C runtime and version**: `_vscprintf`, `_wcslwr_s`, `_wcsupr_s` (exported by Win10's ntdll, not Win7's) and
  `GetVersionExW` answering 10.0.19041 **only inside the broker**. wlidsvc puts these into the user agent it sends to
  Microsoft; a Windows 7 user agent is refused by the device-registration step.
- **Registry overlay**: Windows 10's `Internet Settings\5.0\User Agent\Post Platform` list and the TokenBroker extension
  keys are provided under `HKCU\Software\WXR\Machine` (HKLM writes of the services are redirected there too); WXR
  never writes to the real machine hive.
- **Device contracts**: `MsaDevice_*` (XToken device authentication) answer "not used" so wlidsvc uses its classic device
  credentials; `NgcEnumContainers` (Windows Hello) answers "no more items" (the caller loops until it hears that).
- **StateRepository stand-in**: answers "the Microsoft account provider is registered" to TokenBroker's extension query.
- **Resources**: `msauserext.dll` is a default implementation that returns "not implemented" for the display name; wlidsvc
  then formats the name itself from `ShCore.dll`'s string table, loaded as a data file. The layer maps that to
  `en-US\ShCore.dll.mui`.

## Data and privacy

- Credentials: typed on Microsoft's page only. The window's helper that protects them for the page (`encryptUserData`)
  uses the user's DPAPI; calls that carry account data (`MSA.*`, `Storage.*`, `MSAUIHandler.*`) are logged **by name
  only**, never with arguments. DevTools events are limited to script errors, console messages and failed loads; no
  requests, responses, cookies or form data are logged, and addresses are logged without their query string.
- State kept by wlidsvc is Windows' own: `HKCU\Software\Microsoft\IdentityCRL` and the Credential Manager entries named
  `MicrosoftAccount:…` and `WindowsLive:…`. Removing an account is done through Windows' own account APIs.
- Logs (development builds only; the released packages write none of them): `<root>\Layer\wxrmsaui.log`,
  `<root>\Layer\override\odbc.log`, `<root>\Logs\wxrsvc.log`, `<root>\Layer\wxrsys.log`.
- The Store's client id used by the probe is public; it is not a secret.

## Debugging aids (environment variables, off by default)

| Variable | Effect |
|---|---|
| `WXR_TBTRACE=@file` | Logs calls and return values of functions listed in a file (`module+rva name` or `module!export`) |
| `WXR_TBTRACE_EARLY=mod!fn,…` | The same, armed before the services start |
| `WXR_DUMPAFTER=<s>` | Dumps all broker thread stacks once after that many seconds (hangs) |
| `WXR_CRASHDUMP=<folder>` | Writes a memory dump when an app ends in a fail-fast (it can hold account data: delete it afterwards) |
| `WXR_APPSID=1` | Unfinished: UWP apps sign in with their own AppContainer SID (set it for the broker too), see Known gaps |
| `WXR_OOP_DELAY=<s>` | Waits before starting the services |

The trace redacts element text and attributes that look like secrets and long values. Win10 symbols for the DLLs come
from Microsoft's public symbol server (use with a debugger on a copy of the DLL; do not attach to the broker).

Test with the probe (a token request like an app's):

```
wxrrun --root C:\WXR <path>\acpane_probe.exe token
```

Defaults request the Store's client id and scope; `ACPANE_SCOPE` / `ACPANE_CLIENT` override them.

## Known gaps

- Signing out of the Store, a second account and an expired sign-in are not tested.
- The page is the older "Add your Microsoft account" layout.
- No Windows Hello / NGC, no XToken device authentication, no work or school accounts.
- The services run as the current user, not as SYSTEM, so system-store writes go to the per-user overlay.
- Tested on Windows 10 22H2 files only.
- Windows Clock (To Do) cannot sign in. The account picker opens and offers the saved account, but the token request for
  `User.Read Tasks.ReadWrite` fails and Clock shows no message. Probable cause: TokenBroker names the app to the account
  server by the AppContainer SID in the caller's token (class 31). Our tokens have none, so every UWP app signs in as
  `ms-app://S-1-5-11/`, a desktop program; the Store's request passes that way. `WXR_APPSID=1` gives the app its real SID.
  The request then ends without an error in TokenBroker and before the sign-in window starts; not explained yet.
  The account pane must keep the desktop identity (`pkg_account_pane`): TokenBroker lets no AppContainer app list accounts.

## Why the tokens did not flow at first (for maintainers)

Each of these produced a misleading error ("Please wait", 0x80048842 / "network location cannot be reached"); the real
cause was one level down:

1. The page posts its results with `setImmediate` (a legacy-Edge-only function): a shim defines it.
2. wlidsvc's user agent was malformed because the ntdll C runtime thunks returned 0.
3. Signing needed SP800-108 key derivation, which Windows 7's bcrypt does not have.
4. After Microsoft's success reply, wlidsvc's last step formats the account's display name from the string table of `ShCore.dll`;
   the missing file failed the whole request (0x80070002, reported as a network error).
5. The Windows Hello enumeration spun forever on a stub that never said "no more items" (the sign-in window stayed on
   "Please wait").
6. UserManager took Windows 7 for an edition without winlogon (`RtlIsMultiSessionSku` answered FALSE): it waited 5 minutes
   for a token to launch the shell with, then stopped. It is now answered TRUE, for `usermgr.dll` only.
7. The Store said "Check your connection" after a good sign-in: the broker's pipe had no listener for a moment between two
   requests, and the layer remembered the one failed request for good, so every later token request failed.
8. For an account Windows already knows, wlidsvc wants a parent window (`HandleAcquireTokensWithNGC`, 0x80070578), which the
   provider takes from the thread's CoreWindow. `wxrmsaui.exe` has a plain window and hands it over (`provider_window`).

### Why the Store forgot the account at its next start

At start the Store reads its saved account, gets a token for it without a window, and drops the account if any step fails:

1. The layer listed only the subfolders of a settings container, not its values (`EnumerateStateContainerItems`), so the
   Store found no saved account.
2. The account's properties cross processes as a string map, whose proxies live in `WinTypes.dll` and were not registered
   (0x80040155). They are now in `g_oopps` (`wxrmarshal.inc`).
3. TokenBroker asks how the Windows user signed in, through an LSA extension and an identity store Windows 7 does not have.
   `wxrwinacct.inc` answers "a local Windows account".
4. The Store asks Windows which account it used last (`StoreConfiguration.GetStoreWebAccountId`) and removes every saved
   account with another id. The stand-in always answered "none"; it now keeps the id under
   `HKCU\Software\wxr\StoreConfiguration` (`rt_storecfg.c`), for sign-ins through this account stack only.
