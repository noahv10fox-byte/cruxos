# CruxOS v0.31.0 - demo script

Short guide for recording the showcase video. Boot the ISO in QEMU
(`make run` or CI smoke). Wait for the boot splash to finish.

## 1. Boot and desktop (10 s)
- Show the boot splash reaching 100%.
- Desktop appears with wallpaper 02-min-prompt, empty (clean boot).
- Move the mouse over the dock to show magnification.
- Open Mission Control with F3; switch workspaces with 1/2/3/4 or the tabs.

## 2. Terminal (20 s)
- Click the Terminal dock icon (or desktop Terminal icon).
- Run: `help`, `about`, `mem`, `fps`, `ticks`, `time`.
- Run: `ls`, `write /demo.txt hello`, `cat /demo.txt`.
- Run: `disk` (shows ATA info if a disk is attached).

## 3. Files (15 s)
- Open Files from the dock.
- Browse /, /etc, /linux. Open a file to show preview.

## 4. Browser (15 s)
- Open Browser from the dock.
- Show the home page and quick links.

## 5. Mission Control and widgets (15 s)
- Press F3: Mission Control with all windows and workspace tabs.
- Press F4: Notification Center with Clock, FPS and RAM widgets.
- Show the toast by switching workspace (Ctrl not needed; use menubar Desk).

## 6. Persistence (15 s)
- In Terminal: `write /save.txt persisted`, then `disk save`.
- `disk load`, then `cat /save.txt` to confirm restore.

## 7. Linux compatibility (10 s)
- Run `linux /linux/hello` and show `LINUX_HELLO_OK`.

## 8. Wrap up (5 s)
- Toggle theme in Control Center (top-right menubar area) or press F2 spotlight.
- Shut down with `halt` or the menubar Shut Down entry.
