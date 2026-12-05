# To do

Planned changes, not done yet.

## Master

- **Show the timing mode on the display when it changes.** When `TIMINGMODE` is set, the master sends an `EVT` line such as `EVT,MODE PARASLALOM`, so the panel shows which mode is active. Document it in `docs/display-api.md`. The display treats it as an `Other` line, so it is shown and never stored.

## Display

- Optional login for the web page (password configurable on the page), since anyone on the same WiFi can change settings today.
