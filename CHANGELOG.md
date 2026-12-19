# Changelog

## 0.2.12 — 2026-12-19

- **English by default, Czech in a Language menu:** the app no longer follows Omarchy's or the system language. A new **Language** button at the top picks English or Čeština, the window switches at once and remembers the choice (~/.config/linuxdiskinfo/language).

## 0.2.11 — 2026-12-19

- **PCIe port wording:** when the processor's or chipset's port offers more lanes than the drive uses (the DeskMini X600's M.2 port says x8 while the slot has 4), the Supported row now says "processor or chipset port: up to 8 lanes … (the slot itself may have fewer)" instead of a bare "port: 8 lanes", which read as if the slot had 8.
- The Link and Supported rows are translated (Czech: "4 linky PCIe 4.0 · plná rychlost").

## 0.2.10 — 2026-12-12

- **USB connection speed for every USB drive:** next to the capacity, on the drive buttons' tooltips and in `linuxdiskinfo list`. Until now only sticks, card readers and NVMe enclosures had it; external hard disks and SATA SSDs get the Link row too, with a hint when a USB 3 drive runs at USB 2 speed.
- **One-command install** on any distro with Qt 6.11 or newer, see the README.

## 0.2.9 — 2026-12-12

- **SD cards and USB flash drives** now show details instead of an almost empty page:
  - **USB flash drives and card readers:** the real product name from the USB database, connection speed and whether the port or the device limits it, power draw, write protection, volumes with free space, and data read and written since plugged in.
  - **Cards in a built-in slot:** maker, model, production date, speed classes (Class, UHS, V, A) with the guaranteed write speed, SD version and erase unit, read from the card. A USB card reader passes on only the capacity, and the app says so.
  - **eMMC:** the same, plus wear and spare blocks, which give it a real health status.
  - A card or stick that went read-only shows **Caution**. Wear is not reported by SD cards and USB sticks, so their health otherwise stays **Unknown**.
- **Plugging a drive in or out shows up by itself**, without Refresh.

## 0.2.8 — 2026-12-11

- **Fixed: drives in USB enclosures stopped showing S.M.A.R.T. data** after about ten minutes without use. The enclosure puts the drive to sleep, and the S.M.A.R.T. command does not wake it; the app now wakes it first.
  - **Read S.M.A.R.T.** asks for the password one more time, to replace the helper.
- **Idle drives in enclosures are left asleep:** the minute refresh only asks a drive that has been used since. Refresh (F5) always reads it.
- **No more retrying every minute** when an enclosure does not answer; each attempt made the system reset it.
- **Chip row for the Maxio MAP1202:** cores, foundry and process, and flash channels.

## 0.2.7 — 2026-12-11

- **Controller and DRAM are now read from the drive itself**, also in USB enclosures and for models nobody has entered in the database:
  - from the drive's NVMe identification, which often names the controller (a Maxio MAP1202, for example), and from whether it asks for system RAM, which only DRAM-less drives do;
  - this beats the model database, because makers change the parts without changing the model name. Where a drive only gives away the controller's maker, that is shown.
- **Product row:** an unknown model shows its name and type instead of asking you to suggest it.
- **New in the database:** Apacer AS2280P4.

## 0.2.6 — 2026-12-11

- **Version number in the header**, next to the name.

## 0.2.5 — 2026-12-11

- **NVMe drives in USB enclosures now show up like internal drives:** real model, health, temperature and all S.M.A.R.T. data as soon as the app opens or the enclosure is plugged in.
  - The password is asked for only once, at the first **Read S.M.A.R.T.**, not in every session. That sets up a root-owned helper that can only send the read-only Identify and SMART log commands, and a polkit rule for exactly that helper.
  - Undo: `linuxdiskinfo usb-access --remove`.
- **Updates:** a release that has no build for your system yet is no longer offered without an Install button.

## 0.2.4 — 2026-12-11

- **NVMe drives in USB enclosures** now show their full S.M.A.R.T. data, model, serial number and firmware, like in CrystalDiskInfo:
  - udisks only sees such a drive as a USB disk, so the app talks to the bridge chip directly: JMicron JMS583 (tested), ASMedia ASM2362/ASM2364 and Realtek RTL9210/RTL9220;
  - this needs administrator rights, so a banner offers **Read S.M.A.R.T.**, which asks for your password once per session through pkexec; a small helper then only sends the read-only Identify and SMART log commands;
  - from the command line: `linuxdiskinfo list --usb`.
- **Link row for USB enclosures:** the USB speed, UASP or BOT, the bridge chip, and a hint when a 10 Gb/s enclosure runs at USB 2 speed (cable or port).
## 0.2.3 — 2026-12-10

- **New Chip row** for SSDs, from the TechPowerUp SSD database:
  - the controller's cores and clock, the foundry and process, and how many NAND channels it drives and at what speed;
  - for example, 2× Cortex-R5 525 MHz · TSMC 28 nm · 4 channels 1,066 MT/s.
- **Controllers covered:** InnoGrit IG5216; Silicon Motion SM2258, SM2267XT, SM2269XT; Phison E13T, E18, E21T, E25, E26; Maxio MAP1602.
- **Updates:** the drive database (version 20261212) reaches installed copies without a new release.

## 0.2.2 — 2026-12-10

- **PCIe lanes:**
  - Link shows how many lanes the drive runs on and at which PCIe generation, the usable bandwidth, and whether that is full speed or limited by the port.
  - Supported shows the most the drive's controller and the port can do (for example drive: 4 lanes of PCIe 3.0 · port: 8 lanes of PCIe 3.0).
- **SATA drives:** the Link row shows the negotiated speed (6.0 Gb/s, SATA III, ≈ 600 MB/s). Transfer Mode no longer claims a supported speed the kernel doesn't report.
- **"Updated from … to …" banner:** it now actually appears after an automatic update restart.
- **Taller window:** the default window is taller, so the S.M.A.R.T. table keeps its room.

## 0.2.1 — 2026-12-10

- **Restarts itself after an update**, like the other apps. It comes back on the same drive and shows "Updated from … to …" with the new notes one click away. It waits while a theme download is running.
- **Checks for updates every six hours** instead of once a day.
- **DRAM:** how much the drive has (where the maker publishes it, such as 1 GB on a 1 TB Samsung 970 EVO Plus). DRAM-less drives show how much system RAM they borrow, read from the kernel (for example 64 MB). The DRAM speed shows where it is known; makers rarely publish it.
- **NAND:** maker and layer count (Micron 176-layer TLC). Where the maker keeps them secret, the row says so instead of staying empty.
- **"(reported)" values:** some come from SSD databases, not the maker or a teardown. Those values are marked, and the product's tooltip explains it.
- **Drives the database doesn't know:**
  - they still show everything the drive reports, including the NVMe controller and DRAM-less detection;
  - the Product row offers to suggest the drive on GitHub, prefilled with model, firmware and capacity, never the serial number.
- **Your drives:** Transcend MTS430S and Mushkin Tempest entries now name their reported controller and NAND.

## 0.2.0 — 2026-12-10

- **What the drive is built from:** product line and form factor, controller, DRAM, NAND type and cache. NVMe controllers come from the drive's own PCI ID. A DRAM-less drive is recognised when it asks the system for memory (HMB). Everything else comes from a built-in database of popular SSDs and hard disks.
- **The drive database updates itself** from GitHub, so new models appear without a new version.
- **Automatic updates:** the app looks for a new release once a day and installs the build made for your Qt. The release notes of every version you skipped appear in the window, and Restart switches over. Turn this off in About; `linuxdiskinfo update` does the same from a terminal.
- **About** (the ⓘ button): this version's notes, update status and database version.
- **New icon:** a drawn hard disk with an M.2 SSD over it.
- **Narrow numbers:** counters take a narrow column, so long values (transfer mode, serial number) fit.

## 0.1.0 — 2026-12-10

- **First release:**
  - health, temperature and S.M.A.R.T. for NVMe, SATA and USB drives through udisks, without root;
  - CrystalDiskInfo's Shizuku, Kurei Kei and Aoi themes as live-switchable skins, downloaded from the official SourceForge page;
  - Dark and Light built-in skins;
  - English and Czech.
