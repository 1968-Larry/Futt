# To do

Planned changes, not done yet.

## Master

- **Show the timing mode on the display when it changes.** When `TIMINGMODE` is set, the master sends an `EVT` line such as `EVT,MODE PARASLALOM`, so the panel shows which mode is active. Document it in `docs/display-api.md`. The display treats it as an `Other` line, so it is shown and never stored.
- **DS3231 real-time clock (master only).** Read it at boot when present. Add `GET,<seq>,CLOCK` → `CLOCK,<seq>,<ISO UTC>,VALID=0|1` (`VALID=0` when the oscillator-stop flag is set) and `SET,<seq>,CLOCK,<ISO UTC>`. Waiting for which pins the module is wired to.

## Display

- Fetch the time from the master (`GET,CLOCK`) when there is no WiFi/NTP, so results get real timestamps instead of `boot+…`.
- Optional login for the web page (password configurable on the page), since anyone on the same WiFi can change settings today.
