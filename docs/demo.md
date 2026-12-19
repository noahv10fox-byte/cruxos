# CruxOS v0.33.0 - demo script

Short guide for recording the showcase video. Boot the ISO in QEMU
(`make run` or CI smoke). Wait for the boot splash to finish.

## 1. Boot and desktop (10 s)
- Show the boot splash reaching 100%.
- Desktop appears with wallpaper 02-min-prompt, empty (clean boot).
- Move the mouse over the dock to show magnification.
- Press F3 to open Mission Control; switch workspaces with 1/2/3/4 or the tabs.

## 2. Terminal (20 s)
- Click the Terminal dock icon (or desktop Terminal icon) to open it.
- Run: `help`, `about`, `mem`, `fps`, `ticks`, `time`.
- Run: `ls`, `write /demo.txt hello`, `cat /demo.txt`.
- Run: `disk` (shows ATA info if a disk is attached).
- Close the Terminal with the red window button.

## 3. Files (15 s)
- Open Files from the dock.
- Browse folders and open a file to show preview.
- Close the window.

## 4. Browser (15 s)
- Open Browser from the dock.
- Show the home page and quick links (Google, Firefox, Tor panel).
- Show the Tor-like panel note (.onion not resolved in this build).

## 5. Mission Control and notifications (15 s)
- Press F3: Mission Control with all windows and workspace tabs.
- Press F4: Notification Center with Clock, FPS and RAM widgets.
- Switch desktop with the menubar Desk control and see the toast.

## 6. Spotlight and dock (10 s)
- Press F2 to open Spotlight, type an app name, press Enter to open it.
- Show dock magnification and open/close an app from the dock.

## 7. Persistence (15 s)
- In Terminal: `write /save.txt persisted`, then `disk save`.
- `disk load`, then `cat /save.txt` to confirm restore.

## 8. Linux compatibility (10 s)
- Run `linux /linux/hello` and show `LINUX_HELLO_OK`.

## 9. Wrap up (5 s)
- Toggle theme from Control Center (menubar) or Spotlight/app menu.
- Shut down with `halt` or the menubar Shut Down entry.
