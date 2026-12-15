# Global panic shortcut (F21, M11.5)

**Super+Shift+P** anywhere (even when Maskwright is not focused) does the
same thing as the Panic button: blocks all traffic immediately and reverts
the timezone. Release with the kill switch Resume action, as usual.

## Running the helper

Settings → Kill switch has a **Global panic shortcut** section with
**Start helper** / **Stop helper**. The helper is a tiny separate program
(`maskwright-hotkey`) that grabs the combo on the X11 root window and, when
pressed, sends the daemon the panic command. It runs as your normal user,
talks only to the daemon socket, and keeps running after the Maskwright
window closes. You can also run it by hand — it stays in the foreground
until Ctrl+C or SIGTERM:

```
maskwright-hotkey [--socket PATH] [--combo TEXT]
```

A different combo is accepted in the form `Modifier+Key`, for example
`Ctrl+Alt+Escape` or run it as `maskwright-hotkey --combo Ctrl+Alt+P`.
At least one modifier is required, so a plain letter is never swallowed
system-wide. The Settings screen always shows and starts the default
Super+Shift+P.

## Wayland

There is no X11 grab under Wayland: the helper detects `WAYLAND_DISPLAY`,
warns, and its grab only ever sees X11 windows. For a true global shortcut
on Wayland, bind your desktop environment's custom-shortcut feature to:

```
maskwrightctl panic
```

## From the terminal

`maskwrightctl panic` does the same thing without any helper:

```
maskwrightctl panic
```

It prints `panic sent: all traffic blocked until you resume` on success.

## Honest limits

- The helper must be running; nothing autostarts it (packaging is M13.2).
  If another program already owns Super+Shift+P, the helper reports the
  combo as taken and exits.
- The grab fires for the combo itself; CapsLock/NumLock states do not
  block it.
- Panic still needs the kill switch enabled in the daemon, exactly like
  the Panic button; otherwise the daemon refuses and the helper says so.
