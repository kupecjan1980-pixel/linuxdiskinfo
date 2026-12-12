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
- **What the drive is built from:** product line, controller, DRAM, NAND type
  and cache (see [Hardware details](#hardware-details)).
- **Updates itself:** a new release is installed in the background, its
  release notes are shown, and Restart switches over. The drive database
  updates on its own too.
- **No root needed.** It reads the S.M.A.R.T. data udisks already collects
  over D-Bus, so it needs no password, setuid helper or smartctl. Sleeping
  hard disks are not woken.
- **NVMe drives in USB enclosures** (JMicron JMS583, ASMedia ASM2362/2364,
  Realtek RTL9210/9220): udisks only sees a USB disk there, so a small
  helper reads the drive through the bridge chip with read-only commands, as
  CrystalDiskInfo does. **Read S.M.A.R.T.** asks for your password once to set
  it up (a root-owned copy in `/usr/local/libexec` and a polkit rule for it);
  after that these drives show up like internal ones. Undo with
  `linuxdiskinfo usb-access --remove`.
- **SD cards, eMMC and USB flash drives:** product, connection speed, volumes
  and write protection. Cards in a built-in slot also show maker, production
  date and speed classes, and eMMC its wear. A USB card reader hides the
  card's own data, and SD cards and USB sticks do not report wear.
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

## Hardware details

Drives report almost nothing about their parts, so the app combines three
sources:

1. **NVMe controller:** read from the drive's PCI ID and named by the
   system's `pci.ids` (for example `InnoGrit IG5216`, `Silicon Motion
   SM2267XT`).
2. **DRAM-less NVMe drives** are recognised because they ask the kernel for a
   host memory buffer (`/sys/class/nvme/nvmeX/hmb`).
   In a USB enclosure, and where the PCI ID says nothing, the drive's own
   Identify data is used: many name the controller in the subsystem name, and
   DRAM-less ones state how much host memory they want.
3. **Everything else** comes from [`src/drives.json`](src/drives.json): SATA
   SSD controllers, NAND types, hard-disk cache and recording method.

When a drive is not in the database, the app still shows what the drive
reports itself: the NVMe controller, whether it is DRAM-less and how much
system RAM it borrows. The Product row then offers to open a suggestion here,
prefilled with model, firmware and capacity (never the serial number).
Values taken from SSD databases rather than the maker are marked
"(reported)".

The app fetches the newest database from this repository, so additions reach
everyone without a release. Pull requests with more drives are welcome.
Some drives (Kingston NV1/NV2/NV3, Crucial P2, BX500) change their parts
between batches under one model number; the app says so.

Production dates cannot be shown: neither ATA nor NVMe drives report one, so
only the label on the drive has it.

## Updates

The app checks GitHub for a new release when it starts and every six hours. When it was installed
for your user (`~/.local/bin`), it downloads the build made for your Qt
version, test-runs it and swaps it in; the notes of every version you skipped
appear in the window, and it restarts itself on the same drive. You can turn
automatic installing off in About (ⓘ).
A pacman-installed copy only tells you about the update.

From a terminal:

```sh
linuxdiskinfo update --check    # what is new
linuxdiskinfo update            # install it
```

## Install

Arch / Omarchy, as a package:

```sh
bin/install          # makepkg -fsi
```

Any distro, for your user only (`~/.local`, no sudo):

```sh
bin/install-user
```

Any distro with Qt 6.11 or newer on x86_64, Bazzite included, in one command
(for your user only, no sudo):

```sh
curl -fsSL https://raw.githubusercontent.com/kupecjan1980-pixel/linuxdiskinfo/main/get.sh | bash
```

Or by hand: download the
`linuxdiskinfo-x86_64-qt6.XX` file from the
[latest release](https://github.com/kupecjan1980-pixel/linuxdiskinfo/releases/latest)
that is not newer than your Qt, save it as `~/.local/bin/linuxdiskinfo` and
make it executable. It then updates itself.

Fedora Atomic / Bazzite, built from source (its system Qt is used; built in a
podman container on the target):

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
linuxdiskinfo update [--check]     # install the newest release
linuxdiskinfo --version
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
bin/release [fedora-host]          # tag, build both binaries, publish the GitHub release
LINUXDISKINFO_DEMO=1 LINUXDISKINFO_SNAPSHOT=shot.png build/linuxdiskinfo   # made-up drives, saved offscreen
```

MIT licensed; see [LICENSE](LICENSE).
