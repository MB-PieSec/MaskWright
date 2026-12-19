# Global panic shortcut (F21, M11.5)

**Super+Shift+P** anywhere (even when SteadiPie is not focused) does the
same thing as the Panic button: blocks all traffic immediately and reverts
the timezone. Release with the kill switch Resume action, as usual.

## Running the helper

Settings → Kill switch has a **Global panic shortcut** section with
**Start helper** / **Stop helper**. The helper is a tiny separate program
(`steadipie-hotkey`) that grabs the combo on the X11 root window and, when
pressed, sends the daemon the panic command. It runs as your normal user,
talks only to the daemon socket, and keeps running after the SteadiPie
window closes. You can also run it by hand — it stays in the foreground
until Ctrl+C or SIGTERM:

```
steadipie-hotkey [--socket PATH] [--combo TEXT]
```

A different combo is accepted in the form `Modifier+Key`, for example
`Ctrl+Alt+Escape` or run it as `steadipie-hotkey --combo Ctrl+Alt+P`.
At least one modifier is required, so a plain letter is never swallowed
system-wide. The Settings screen always shows and starts the default
Super+Shift+P.

Holding the combo sends one panic request, not one per auto-repeat; release
and press again for another. Panic is idempotent, so extra requests would only
re-sync the firewall and add log noise.

## Wayland

There is no X11 grab under Wayland: the helper detects `WAYLAND_DISPLAY`,
warns, and its grab only ever sees X11 windows. For a true global shortcut
on Wayland, bind your desktop environment's custom-shortcut feature to:

```
steadipiectl panic
```

## From the terminal

`steadipiectl panic` does the same thing without any helper:

```
steadipiectl panic
```

It prints `panic sent: all traffic blocked until you resume` on success.

## Honest limits

- The helper must be running; nothing autostarts it. The package installs the
  `steadipie-hotkey` binary, but you still start it from Settings or by hand.
  If another program already owns Super+Shift+P, the helper reports the
  combo as taken and exits.
- The grab fires for the combo itself; CapsLock/NumLock states do not
  block it.
- Panic still needs the kill switch enabled in the daemon, exactly like
  the Panic button; otherwise the daemon refuses and the helper says so.
