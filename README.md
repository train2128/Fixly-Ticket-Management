<div align="center">

<img src="resources/icons/icon_colored.png" alt="Fixly" width="112">

# Fixly - Ticket Management

**A repair-ticket manager for small repair shops. It runs on one computer and needs no server, no account and no internet.**

[![Latest release](https://img.shields.io/github/v/release/train2128/Fixly-Ticket-Management?label=download&color=2ea44f)](https://github.com/train2128/Fixly-Ticket-Management/releases/latest)
[![Linux](https://img.shields.io/badge/Linux-AppImage%20%7C%20tar.gz-1793D1?logo=linux&logoColor=white)](https://github.com/train2128/Fixly-Ticket-Management/releases/latest)
[![Windows](https://img.shields.io/badge/Windows-installer-0078D6?logo=windows&logoColor=white)](https://github.com/train2128/Fixly-Ticket-Management/releases/latest)
[![Qt 6](https://img.shields.io/badge/Qt-6-41CD52?logo=qt&logoColor=white)](https://www.qt.io/)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)

<a href="https://buymeacoffee.com/cheriff"><img src="https://img.shields.io/badge/Buy%20me%20a%20coffee-support%20Fixly-FFDD00?logo=buymeacoffee&logoColor=black&style=for-the-badge" alt="Buy me a coffee"></a>

<img src="docs/screenshots/tickets.png" alt="Fixly - Ticket Management: the ticket list" width="900">

</div>

---

Fixly follows every device from the moment a client hands it over until they pick it up. It keeps the history of
every client and device, reminds you who to call, and prints tags and repair reports. This is the
standalone edition: everything is saved in one SQLite file on your computer. Nothing is sent anywhere.

## Features

| | |
|---|---|
| 🎫 **Tickets** | Client, device, problem, unlock code, accessories and a ready-by date. Search by name, phone, serial or ticket number. |
| 🧰 **Repair board** | The jobs on your bench, what's next, what's waiting for parts or for the client, and what's ready to pick up. |
| 🔁 **Stages you choose** | In queue, in progress, waiting, repaired, unrepairable… Rename, recolour and reorder them. |
| 📝 **History and notes** | Every change is logged with its time. Notes at each stage go into the repair report. |
| 📷 **Photos** | Attach photos of the device's condition to the ticket. |
| 💰 **Prices and payments** | Repair lines from templates with the usual price, advances, payments and what's left to pay. |
| 📞 **Calling clients** | Note when you called, whether they'll come and when, or to call again. The bell reminds you. |
| 🔔 **Notifications** | Late repairs, repairs due soon, clients to call, devices waiting too long for pickup. |
| 👥 **Clients and devices** | Every visit, device and payment of a client. Find any device by its serial or IMEI. |
| 🖨️ **Printing** | Ticket tags and A4/A5 or 80 mm receipt-printer repair reports, with a print preview. |
| 📊 **Statistics** | Devices in and out, money collected per month, what you repair most, average repair time. |
| 💾 **Automatic backups** | A copy of the database every day (or as often as you like), keeping the newest ones. |
| 🎨 **Dark and light themes** | Three text sizes and optional animations. |

## Screenshots

<table>
  <tr>
    <td><img src="docs/screenshots/board.png" alt="Repair board"></td>
    <td><img src="docs/screenshots/ticket.png" alt="A ticket"></td>
  </tr>
  <tr>
    <td align="center"><b>Repair board</b></td>
    <td align="center"><b>A ticket with its steps, repairs and history</b></td>
  </tr>
  <tr>
    <td><img src="docs/screenshots/clients.png" alt="Clients"></td>
    <td><img src="docs/screenshots/statistics.png" alt="Statistics"></td>
  </tr>
  <tr>
    <td align="center"><b>Clients</b></td>
    <td align="center"><b>Statistics</b></td>
  </tr>
  <tr>
    <td colspan="2"><img src="docs/screenshots/tickets-light.png" alt="Light theme"></td>
  </tr>
  <tr>
    <td colspan="2" align="center"><b>Light theme</b></td>
  </tr>
</table>

## Download

Get the latest version from the **[Releases page](https://github.com/train2128/Fixly-Ticket-Management/releases/latest)**.

### Linux

**AppImage** (one file, nothing to install):

```bash
chmod +x Fixly-Ticket-Management-*-x86_64.AppImage
./Fixly-Ticket-Management-*-x86_64.AppImage
```

**tar.gz** (if your system can't run AppImages):

```bash
tar -xzf Fixly-Ticket-Management-*-linux-x86_64.tar.gz
./Fixly-Ticket-Management-*/fixly
```

Both bundle the Qt libraries they need. They run on 64-bit (x86_64) distributions with glibc 2.38 or newer,
for example Ubuntu 24.04, Linux Mint 22, Debian 13 and Fedora 39 or later. On an older distribution, [build it from source](#build-from-source).

### Windows

Download `Fixly-Ticket-Management-<version>-windows-x64-setup.exe` and run it. It installs for your user account,
with no administrator rights needed, and adds Fixly to the Start menu. Everything it needs is included.

It runs on 64-bit Windows 10 (version 1809 or newer) and Windows 11.

The installer isn't code-signed, so Windows SmartScreen may warn you the first time. Click **More info → Run anyway**.
You can check the download against `SHA256SUMS-<version>-windows.txt` on the Releases page.

To update, run the newer installer over the old version. Updating or uninstalling doesn't touch your tickets.

## Getting started

1. Open Fixly. There's no sign-in: your name is taken from your computer account.
   Change it in **Settings → Appearance → Change my name**.
2. Go to **Settings → Shop & printing** and enter your shop's name, address, phone, currency and ticket numbering.
3. Adjust the repair stages, device types and repair templates under **Workflow** and **Templates & devices**.
4. Click **New Ticket** and receive your first device.

## Your data

Everything is in one folder:

| System | Folder |
|---|---|
| Linux | `~/.local/share/Fixly/Ticket Management/` |
| Windows | `%APPDATA%\Fixly\Ticket Management\` |

- `fixly.db` is the database. `backups/` holds the automatic copies. You can open the folder from **Settings → Data & backups**.
- **To restore a backup:** close Fixly, then copy a file from `backups/` over `fixly.db`.
- **To move to another computer:** close Fixly and copy the whole folder.
- **To keep the data somewhere else** (a USB stick, a synced folder), start Fixly with `FIXLY_DATA_DIR`:

  ```bash
  FIXLY_DATA_DIR=/media/usb/fixly ./Fixly-Ticket-Management-*-x86_64.AppImage
  ```

  On Windows, in PowerShell:

  ```powershell
  $env:FIXLY_DATA_DIR = "E:\fixly"
  & "$env:LOCALAPPDATA\Programs\Fixly Ticket Management\fixly.exe"
  ```

Only one copy of Fixly should use the same folder at a time.

## Build from source

You need CMake 3.16+, a C++17 compiler and Qt 6 (Widgets, Sql and PrintSupport).

```bash
# Debian / Ubuntu
sudo apt install build-essential cmake qt6-base-dev

git clone https://github.com/train2128/Fixly-Ticket-Management.git
cd Fixly-Ticket-Management
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/bin/fixly
```

`ctest --test-dir build` runs the smoke test: a whole repair, from receiving the device to pickup, through the
built-in engine. `packaging/make-linux-release.sh` builds the AppImage and tar.gz into `dist/`.

On Windows, install Qt 6 for MinGW with its MinGW, CMake and Ninja tools, and [Inno Setup 6](https://jrsoftware.org/isinfo.php).
This builds the app, runs the smoke test and puts the installer in `dist\`:

```powershell
powershell -ExecutionPolicy Bypass -File packaging\make-windows-release.ps1
```

If Qt isn't in `C:\Qt\6.11.3\mingw_64`, add `-QtDir <folder>`.

### How it's built

This app comes from Fixly, a client–server app. Its server's code runs inside the app here
(`app/src/engine/`): the same routes and rules, answered on this computer instead of over the network.

```
app/src/engine   database, rules and backups (the built-in "server")
app/src/core     the bridge the pages talk to, notifications, sound
app/src/pages    tickets, board, archive, clients, devices, statistics, settings
app/src/dialogs  new ticket and the small windows
app/src/print    tags and repair reports
app/src/kit      the shared look: styles, animations, dialogs, icons
tests/           smoke test
packaging/       Linux and Windows release scripts, desktop entry, installer script
```

## Support

Fixly is free. If it saves your shop some time, you can buy me a coffee ☕

<a href="https://buymeacoffee.com/cheriff"><img src="https://img.buymeacoffee.com/button-api/?text=Buy%20me%20a%20coffee&emoji=%E2%98%95&slug=cheriff&button_colour=FFDD00&font_colour=000000&font_family=Inter&outline_colour=000000&coffee_colour=ffffff" alt="Buy me a coffee" height="48"></a>

Found a bug or have an idea? [Open an issue](https://github.com/train2128/Fixly-Ticket-Management/issues).

## License

[MIT](LICENSE)
