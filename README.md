<div align="center">

# CIC xDrive

**Switch xDrive off and on, watch the transfer case and clear DSC faults from the original BMW iDrive menu**

BMW CIC HIGH &nbsp; · &nbsp; E & F series &nbsp; · &nbsp; QNX SH4

[**Download v0.8.7**](https://github.com/josemalm32/cic-xdrive/releases/download/v0.8.7/xdrive-diagnosis-0.8.7.zip) &nbsp; · &nbsp; [Install](#installation) &nbsp; · &nbsp; [Controls](#using-idrive) &nbsp; · &nbsp; [Build](#building-from-source)

</div>

Open **Vehicle Information → xDrive** to disable or enable xDrive for the current ignition cycle, follow the transfer case clutch and see how many faults the DSC reports. Turn the iDrive controller to move through the list and press it to select a row. The plugin uses the CIC diagnostic service and runs its queries in the background.

## Inside iDrive

The screen follows the CIC language. Spanish uses the labels below and other CIC languages use English.

```text
Información del vehículo › xDrive
┌──────────────────────────────────────────┐
│ xDrive: Desactivado                      │
│ Velocidad: 0 km/h                        │
│ Activar xDrive                           │
│ [x] Desactivar al arrancar               │
│ Averías: 0                               │
│ Datos VTG                                │
└──────────────────────────────────────────┘
```

```text
Vehicle Information › xDrive
┌──────────────────────────────────────────┐
│ xDrive: Disabled                         │
│ Speed: 0 km/h                            │
│ Enable xDrive                            │
│ [x] Disable at startup                   │
│ Faults: 0                                │
│ VTG details                              │
└──────────────────────────────────────────┘
```

The plugin reads the controllers once at start. It keeps scanning every 60 seconds only while xDrive is disabled, a change is pending or **Disable at startup** is marked, so there is no monitoring switch. The first row shows **Enabled** or **Disabled** from the controller, or the clutch state on VGSG70 and VGSG90 before any write. Speed comes from the CIC, and a dash replaces a missing or expired sample. **Faults** counts the codes reported by the DSC. A line **Waiting for zero speed** appears while a change is pending and the car is moving. If the car does not accept a change, the last line says so: **Rejected by the car** with the code of the controller, **Change not confirmed** or **No answer**.

## Using iDrive

| Spanish | English | Action |
| --- | --- | --- |
| Desactivar xDrive / Activar xDrive | Disable xDrive / Enable xDrive | One button that follows the state read from the car. It writes the change at zero speed and verifies it, and reads **Cancel change** while a change is pending. A rejected change is not repeated, and one without an answer is tried three times. Once xDrive is disabled, the plugin disables it again if the car turns it back on. |
| Desactivar al arrancar | Disable at startup | Save the preference so every module start disables xDrive and begins right away. Not available with the LMV_84. |
| Averías | Faults | Read the DSC fault list and open the manual service controls. |
| Datos VTG | VTG details | Open a dedicated transfer case page and request a full snapshot. |

Only ignition on (KL15) is needed. The engine can stay off. A missing, expired or nonzero speed sample, or an active speed lock, defers every write.

## Disabling xDrive

> **No car has confirmed the disconnect yet.** The requests are the ones of the BMW diagnosis files, but so far no owner has reported a car that drives with two wheels after them. Look at the row **xDrive** and at the CFW log, which keeps the request and the exact answer of the controller, and do not count on the disconnect for a dynamometer or for towing.

With the DSC functions the change lasts for the current ignition cycle only. The controller drops it when the ignition goes off, so **Disable at startup** applies it again on each start.

| Series | Controller | Request | Confirmation |
| --- | --- | --- | --- |
| F | DSC `0F1060` · `0F1620` · `0F1860` · `0F1BD0` · `0F2510` · `0F2850`, and any other that answers `22 DB E1` in a car with a transfer case | UDS `2E DB E1 00` off, `01` on (`LMV_FUNKTION`) | Read back `22 DB E1` |
| E with VGSG70 or VGSG90 | DXC `0BC1` · `0BC5` · `0BC8` · `0BC9` · `0BCA` | KWP `31 20 01` clutch passive, `31 20 00` active (`STEUERN_KUPPLUNG`) | Reply `71 20 xx` |
| E with LMV_84 (`1230`: E84, E70 40d) | Transfer case `0x19` | `2E F0 16 01 FF 01 4E 10` clutch open, `2E F0 16 00 FF 00 4E 20` normal (`STEUERN_PRUEFSTAND`) | Read back `22 40 12` |
| E70 with LMV_84 that answers `7F 22 31` to `22 40 12`, DXC `0BC5` | DSC `0x29` | KWP `31 20 01` clutch passive, `31 20 00` active, after a confirmation | Reply `71 20 xx` |

If the car has none of these functions, the button reads **Switching unavailable on this car**.

**LMV_84.** On these cars the transfer case controls its own clutch, so the plugin uses its test bench mode, a workshop function that fixes the torque request to an open clutch. The normal control of the front axle stops while it is active.

- Use it in a closed area only. Do not use it on public roads.
- It asks for a confirmation every time and never runs at startup.
- If the state cannot be read back, the plugin sends the normal mode again.
- Press **Enable xDrive** before you leave the area. Whether the mode ends with the ignition is not documented.
- The DSC faults are not cleared after the change.

**E70 without the test bench mode.** Some LMV_84 do not have that mode. On an E70 with DSC `0BC5` the plugin then uses the clutch command of the DSC, with the same rules. While xDrive is off, the ABS, DSC, parking brake and brake warning lights are on and the DSC stores the fault `5DE8`: treat ABS and stability control as not working. If the DSC does not confirm the change, the plugin sends the normal state again, up to three times. The plugin remembers the state, so after an ignition change it can be out of date.

After a verified change through the DSC the plugin waits two seconds, reads the DSC fault list and clears it without asking again. Codes go to the CFW log and no file is saved. The screen shows no result line. The CFW log keeps the answer to every write, also the rejected ones with their code. On cars with a VGSG the plugin remembers the confirmed state for the session, because the controller has no read job for it.

## DSC fault memory

**Clear DSC faults removes the entire fault memory of the DSC.** The clear that follows an xDrive change is automatic. This page offers the same operation by hand, with a confirmation step. Park the vehicle and keep the ignition on.

1. Open **Faults** and review the codes. Use **Next page** for lists longer than 12 entries.
2. Select **Clear DSC faults** and review the scope. Choose **Cancel** to return or **Confirm clear** to proceed.
3. The worker checks the controller identity and the fault list again, saves a timestamped report in the plugin data directory (the automatic clear skips the report) and checks for a recent zero speed sample before submitting the request.
4. The page shows the result of the follow-up read. If verification is unavailable, choose **Refresh** to read the DSC again.

## VTG details

Select **Refresh** to request a new snapshot or **Back** to return to the overview. Each scheduled scan also updates the detail page while it is open.

| Reading | VGSG70 and VGSG90 | LMV_84 (E84, E70 40d) | LMV_01 |
| --- | --- | --- | --- |
| Controller identification | VTG and DSC | VTG and DSC | VTG and DSC |
| Torque | Requested and actual, Nm | Requested and actual, Nm | Requested and actual, Nm, with signal qualifiers |
| Clutch | Operating state, fault and thermal load | Operating state and fault | Clutch stage, protection and emergency mode |
| Actuator | Current, position, temperature and thermal load | — | Actuator stage and position status |
| Power supply | KL30 and KL30g | — | KL30 and KL30B |
| Other readings | Oil temperature, VTG speed and engine rpm | — | Controller state |
| Fault memory | Total and up to six codes with status | Total and up to six codes with status | Total and up to six codes with status |

While this page is open the torque is read again every few seconds, also while driving. The CFW log keeps each reading, and one before and one after every xDrive change.

A dash means no usable measurement was returned. The overview and VTG fault counts refer to separate control units.

## Installation

**Everything in one package:** extract [CFW-0.12.7-xDrive-0.8.7-usb.zip](https://github.com/josemalm32/cic-xdrive/releases/download/v0.8.7/CFW-0.12.7-xDrive-0.8.7-usb.zip) at the root of an empty FAT32 USB drive and insert it with the CIC already running. It installs or updates CFW and xDrive and restarts the CIC by itself. `REMOTE_HMI` must be active.

**xDrive alone:**

1. Install the [CIC Plugin Framework](https://github.com/josemalm32/cic-plugin-framework) with background HMI subscriptions (0.8.12). Enable `REMOTE_HMI` on the CIC.
2. Download the [SH4 plugin ZIP](https://github.com/josemalm32/cic-xdrive/releases/download/v0.8.7/xdrive-diagnosis-0.8.7.zip) and extract it **inside the plugins folder** on a FAT32 USB drive.
3. Insert the drive and open **Settings → CFW → Install and manage apps**. Select **xDrive** and install or update it.
4. Restart the CIC to refresh the BMW menu entry. Open **Vehicle Information → xDrive**. The first read starts on its own.

```text
USB/
└── plugins/
    └── cic-xdrive/
        ├── plugin.ini
        ├── xdrive.so
        ├── LICENSE.md
        └── NOTICE.md
```

CFW stores the startup request in `request.cfg` under the plugin data directory. Updating the plugin keeps this setting.

## Reading the diagnostics

The worker identifies the DSC and transfer case before choosing a decoder. The controller identifier determines which reading appears on screen.

| Protocol | Controller identifiers | Reading |
| --- | --- | --- |
| KWP | VGSG90 `0950` · VGSG70 `0D60` | Clutch state and fault from `STATUS_KUPPLUNG` |
| UDS | DSC `0F1060` · `0F1620` · `0F1860` · `0F1BD0` · `0F2510` · `0F2850` | LMV function activation flag |

For example, the VGSG response byte `0x02` produces **Ready** and **No fault** on the detail page. The low nibble describes readiness and the high nibble describes the clutch fault. The DSC fault count comes from a separate request.

Use **CFW log export** to collect the request and response data, DSC fault codes and the first three samples of each HMI signal. The module subscribes to speed, parking brake and speed lock. The [CFW subscription guide](https://github.com/josemalm32/cic-plugin-framework/blob/main/docs/develop/hmi-data.md) describes how background delivery works.

## Building from source

Use Windows with Python 3, MinGW GCC with pthreads and QNX Momentics 6.3 for SH4. Keep these two repositories side by side.

```powershell
git clone https://github.com/josemalm32/cic-plugin-framework.git
git clone https://github.com/josemalm32/cic-xdrive.git
Set-Location cic-xdrive
python tests/run.py
python build.py
```

Set `QNX_HOST` and `QNX_TARGET` for a custom SDK location. The default installation is `C:/QNX630`. The build checks the ELF architecture and writes `out/xdrive-diagnosis-0.8.7.zip`. With a CFW USB ZIP as argument it also writes a single package with both: `python build.py ../cic-plugin-framework/out/CFW-0.12.7-usb.zip`.

| Source | Responsibility |
| --- | --- |
| [src/module.c](src/module.c) | HMI events, background worker, 60 second scan and preferences |
| [src/screen.h](src/screen.h) | English and Spanish iDrive pages |
| [src/vtg.h](src/vtg.h) | Transfer case measurement decoding and unit conversions |
| [src/service.h](src/service.h) | xDrive on/off writes, automatic and manual DSC fault clearing |
| [src/scan.h](src/scan.h) | Controller identification, clutch decoding and fault retrieval |
| [plugin.ini](plugin.ini) | CFW menu registration and module startup |
| [tests/run.py](tests/run.py) | Desktop tests for the simulator, diagnostic parser and native screen |
| [LICENSE.md](LICENSE.md) | PolyForm Noncommercial License 1.0.0 |
| [NOTICE.md](NOTICE.md) | Component credits and licensing |

## License

The original software is available under the [PolyForm Noncommercial License 1.0.0](LICENSE.md). You may use, modify and share it for noncommercial purposes under those terms. For commercial use, including sales, paid installations and bundling with a paid product or service, contact [josemalm32](https://github.com/josemalm32) for a separate license.

See [NOTICE.md](NOTICE.md) for the required attribution and third-party terms.

Changing a safety controller's state can have consequences for the vehicle. The xDrive write and the automatic fault clear have not yet been confirmed on a car. You use this plugin at your own risk, and nothing here has been validated by BMW.
