# Mica in WXR

Add this to the WXR root's environment.ini, then close and reopen the app:

    [render]
    Mica=1

Mica is opt-in. WXR_MICA=1 or WXR_MICA=0 overrides the setting for a process.
WXR also accepts a per-user DWORD named Mica under HKCU\Software\WXR\Render
for broker-started applications. To turn Mica off, clear both persistent
settings or use WXR_MICA=0 for testing.

The compatibility layer accepts WinUI 2 BackdropMaterial requests on UWP
CoreWindows and DWM requests for Mica or Mica Alt. It samples the current
desktop wallpaper, not other windows, and updates the material when the
wallpaper changes. It does not force apps without a backdrop request to
be transparent. On a UWP window already using Mica, in-window Acrylic-style
overlays (e.g. navigation panes and tooltips) that blur a composition
backdrop reuse the window's wallpaper material instead of the flat effect
tint. This is a WXR approximation, not live Acrylic blur. Standalone Acrylic,
ordinary fills and unrelated image effects are unchanged.

When Aero is active, WXR keeps the previous usable wallpaper material while
loading a replacement. If there is no cached texture yet, it uses native
Aero glass on DXGI targets rather than painting a solid placeholder.
An inactive Mica window deliberately uses a solid theme color and resumes wallpaper rendering when activated. High-contrast windows continue to use the application fallback.

The wallpaper cache uses a neutral theme luminance, gamut-limited wallpaper
chroma and a separate tint. Three box passes serve as an efficient approximate
Gaussian. The wallpaper worker prepares light and dark textures at 16 and 28
texture-pixel box radii respectively; this preserves the broad wallpaper
colors while reducing smaller details in dark mode. These are preview values,
not a pixel-exact reimplementation of the Windows 11 compositor.
