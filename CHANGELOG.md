# Changelog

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
