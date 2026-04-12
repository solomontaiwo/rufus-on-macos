This directory contains the first portability layer for a native macOS port.

Current scope:
- Platform abstraction for disk operations (enumeration, unmount, raw write, privileges)
- macOS backend skeleton with raw write + privilege check
- Platform-neutral image writer that depends only on the abstraction

What is still missing:
- Disk enumeration on macOS via DiskArbitration/IOKit
- Safe unmount flow on macOS
- Windows backend wiring to existing Rufus device code
- Integration with current Rufus UI and workflows
