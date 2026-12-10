# LinuxDiskInfo Anime Edition

Disk health at a glance for Linux, in the spirit of CrystalDiskInfo, with
its anime themes (Shizuku, Kurei Kei, Aoi and all their variants) as
switchable skins instead of separate editions.

![LinuxDiskInfo with the built-in light skin](docs/screenshot.png)

- **Every drive:** NVMe, SATA SSDs, hard disks and USB disks.
- **For each drive:** a health status (Good, Caution, Bad), the temperature,
  the remaining life of SSDs, and the full S.M.A.R.T. attribute table or NVMe
  health log.
- **Details:** firmware, serial number, PCIe or SATA link speed, mount
  points, power-on hours and counts, and total reads and writes.
- **No root needed.** It reads the S.M.A.R.T. data udisks already collects
  over D-Bus, so it needs no password, setuid helper or smartctl. Sleeping
  hard disks are not woken.
- **Themes switch live**, from a picture grid (`T`) or with `[` and `]`. The
  choice is remembered.
- **The anime themes are fetched** from CrystalDiskInfo's official
  SourceForge page with one click in the theme picker. The newest version is
  found automatically.
- **Your own downloads:** drop a CrystalDiskInfo zip or theme folder on the
  window.
- **Language:** English and Czech. It follows Omarchy's language setting, or
  the system language on other desktops.

## The anime themes

The artwork is © Crystal Dew World (hiyohiyo), kirino kasumu, Pronama LLC and
the credited illustrators. It is **not** part of this program or this
repository.

The app reads CrystalDiskInfo's theme folders exactly as they ship (theme.ini
plus PNGs, with parent themes for variants). The theme picker downloads an
edition's zip to your own computer and unpacks only `themes/` and the licence
notes into `~/.local/share/linuxdiskinfo/themes`. The theme's copyright line
is shown under the character, as in CrystalDiskInfo.

Please support the original: <https://crystalmark.info/>.

## Install

Arch / Omarchy, as a package:

```sh
bin/install          # makepkg -fsi
```

Any distro, for your user only (`~/.local`, no sudo):

```sh
bin/install-user
```

Fedora Atomic / Bazzite (its system Qt is used; built in a podman container on
the target):

```sh
bin/build-fedora user@host        # or user@localhost
```

Needs Qt 6.5 or newer (base, declarative, wayland), udisks2, and bsdtar or
unzip.

## Command line

```sh
linuxdiskinfo                      # the window
linuxdiskinfo --disk 2 --themes    # start on drive 2 with the theme picker open
linuxdiskinfo list [--json]        # health of every drive; exit 1 if one is bad
linuxdiskinfo themes [--json]      # installed themes
linuxdiskinfo themes download Shizuku|KureiKei|Aoi
linuxdiskinfo themes import CrystalDiskInfo9_9_5Aoi.zip
```

## Shortcuts

| Key | Action |
|---|---|
| `F5`, `R`, `Space` | Read the drives again |
| `←` `→`, `Tab` | Previous / next drive |
| `1` … `9` | Go to drive |
| `T` | Theme picker |
| `[` `]` | Previous / next theme |
| `?` | Shortcut help |
| `Esc` | Close |
| `Q` | Quit |

## How health is judged

- **Bad:** udisks says the drive is failing; an attribute is at or below its
  threshold; or an NVMe critical warning other than temperature, or its
  spare area below the threshold.
- **Caution:** reallocated, pending or uncorrectable sectors; SSD life at
  10 % or less; NVMe media errors or a temperature warning.
- **Temperature:**
  - hard disks: caution from 50 °C, bad from 55 °C;
  - SATA SSDs: 60 °C and 70 °C;
  - NVMe: the drive's own warning and critical limits.

## Development

```sh
bin/build && build/linuxdiskinfo
bin/test
LINUXDISKINFO_DEMO=1 LINUXDISKINFO_SNAPSHOT=shot.png build/linuxdiskinfo   # made-up drives, saved offscreen
```

MIT licensed; see [LICENSE](LICENSE).
