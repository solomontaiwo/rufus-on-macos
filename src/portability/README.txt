This directory contains the first portability layer for a native macOS port.

Current scope:
- Platform abstraction for disk operations (enumeration, unmount, raw write, privileges)
- macOS backend with:
  - basic external physical disk enumeration through diskutil
  - disk unmount through diskutil
  - raw write + privilege check
- Platform-neutral image writer that depends only on the abstraction

What is still missing:
- Disk enumeration on macOS via DiskArbitration/IOKit (currently diskutil-based)
- Safer unmount/eject lifecycle and richer error mapping
- Windows backend wiring to existing Rufus device code
- Integration with current Rufus UI and workflows
