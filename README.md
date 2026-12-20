<div align="center">

# CIC xDrive

**Switch xDrive off and on, watch the transfer case and clear DSC faults from the original BMW iDrive menu**

BMW CIC HIGH &nbsp; · &nbsp; E & F series &nbsp; · &nbsp; QNX SH4

[**Download v0.8.0**](https://github.com/josemalm32/cic-xdrive/releases/download/v0.8.0/xdrive-diagnosis-0.8.0.zip) &nbsp; · &nbsp; [Install](#installation) &nbsp; · &nbsp; [Controls](#using-idrive) &nbsp; · &nbsp; [Build](#building-from-source)

</div>

Open **Vehicle Information → xDrive** to disable or enable xDrive for the current ignition cycle, follow the transfer case clutch and see how many faults the DSC reports. Turn the iDrive controller to move through the list and press it to select a row. The plugin uses the CIC diagnostic service and runs its queries in the background.

## Inside iDrive

The screen follows the CIC language. Spanish uses the labels below and other CIC languages use English. The first example is the main page after xDrive was disabled and the DSC faults were cleared, with the hint rows the plugin adds after a write.

```text
Información del vehículo › xDrive
┌──────────────────────────────────────────────────┐
│ xDrive: Desactivado                              │
│ Velocidad: 0                                     │
│ Activar xDrive                                   │
│ Desactivar xDrive · activo                       │
│ [x] Desactivar al arrancar · solicitud           │
│ Detener seguimiento                              │
│ Averías: 0                                       │
│ Datos VTG                                        │
│ xDrive cambiado hasta apagar contacto            │
│ Borrado verificado                               │
└──────────────────────────────────────────────────┘
```

```text
Vehicle Information › xDrive
┌──────────────────────────────────────────────────┐
│ xDrive: Disabled                                 │
│ Speed: 0                                         │
│ Enable xDrive                                    │
│ Disable xDrive · active                          │
│ [x] Request disable at startup                   │
│ Stop monitoring                                  │
│ Faults: 0                                        │
│ VTG details                                      │
│ xDrive changed until ignition off                │
│ Clear verified                                   │
└──────────────────────────────────────────────────┘
```

Rows 1 to 8 are always present, in this order. The last two lines appear only after a write. A line **Waiting for zero speed** appears while a disable is pending and the car is moving. The first row shows the xDrive state: **Enabled** or **Disabled** from the controller, or the clutch state on VGSG70 and VGSG90 before any write. Speed comes from the CIC, and a dash replaces a missing or expired sample. **Faults** counts the codes reported by the DSC.

## Using iDrive

| Spanish | English | Action |
| --- | --- | --- |
| Activar xDrive | Enable xDrive | Stop the recurring disable and write xDrive back to active, once, at zero speed. |
| Desactivar xDrive | Disable xDrive | Write xDrive off at zero speed, verify it and repeat the check every minute while active. |
| Desactivar al arrancar | Request disable at startup | Save the request so every module start disables xDrive and begins checking. |
| Iniciar seguimiento | Start monitoring | Read immediately and schedule the next scan 60 seconds after completion. |
| Detener seguimiento | Stop monitoring | Stop scheduled scans for this session and retain the startup preference. |
| Averías | Faults | Read the DSC fault list and open the manual service controls. |
| Datos VTG | VTG details | Open a dedicated transfer case page and request a full snapshot. |

Only ignition on (KL15) is needed. The engine can stay off. A missing, expired or nonzero speed sample defers every write.

## Disabling xDrive

The change lasts for the current ignition cycle only. The controller drops it when the ignition goes off, so **Request disable at startup** applies it again on each start.

| Series | Controller | Request | Confirmation |
| --- | --- | --- | --- |
| F | DSC `0F1860` · `0F1BD0` · `0F2510` · `0F2850` | UDS `2E DB E1 00` off, `01` on (`LMV_FUNKTION`) | Read back `22 DB E1` |
| E | DXC `0BC1` · `0BC5` · `0BC8` · `0BC9` · `0BCA` with a transfer case | KWP `31 20 01` clutch passive, `31 20 00` active (`STEUERN_KUPPLUNG`) | Reply `71 20 xx` |

After a verified change the plugin waits two seconds, reads the DSC fault list and clears it without asking again. Codes go to the CFW log and no file is saved. A result line shows whether the controller accepted, rejected or could not verify each step. On E-series cars the plugin remembers the confirmed state for the session, because the controller has no read job for it.

## DSC fault memory

**Clear DSC faults removes the entire fault memory of the DSC.** The clear that follows an xDrive change is automatic. This page offers the same operation by hand, with a confirmation step. Stop monitoring, park the vehicle and keep the ignition on.

1. Open **Faults** and review the codes. Use **Next page** for lists longer than 12 entries.
2. Select **Clear DSC faults** and review the scope. Choose **Cancel** to return or **Confirm clear** to proceed.
3. The worker checks the controller identity and the fault list again, saves a timestamped report in the plugin data directory (the automatic clear skips the report) and checks for a recent zero speed sample before submitting the request.
4. The page shows the result of the follow-up read. If verification is unavailable, choose **Refresh** to read the DSC again.

## VTG details

Select **Refresh** to request a new snapshot or **Back** to return to the overview. Opening this page preserves your monitoring preference. When monitoring is active, each scheduled scan also updates the detail page while it is open.

| Reading | VGSG70 and VGSG90 | LMV_01 |
| --- | --- | --- |
| Controller identification | VTG and DSC | VTG and DSC |
| Torque | Requested and actual, Nm | Requested and actual, Nm, with signal qualifiers |
| Clutch | Operating state, fault and thermal load | Clutch stage, protection and emergency mode |
| Actuator | Current, position, temperature and thermal load | Actuator stage and position status |
| Power supply | KL30 and KL30g | KL30 and KL30B |
| Other readings | Oil temperature, VTG speed and engine rpm | Controller state |
| Fault memory | Total and up to six codes with status | Total and up to six codes with status |

A dash means no usable measurement was returned. The overview and VTG fault counts refer to separate control units.

## Installation

1. Install the [CIC Plugin Framework](https://github.com/josemalm32/cic-plugin-framework) with background HMI subscriptions (0.8.12). Enable `REMOTE_HMI` on the CIC.
2. Download the [SH4 plugin ZIP](https://github.com/josemalm32/cic-xdrive/releases/download/v0.8.0/xdrive-diagnosis-0.8.0.zip) and extract it **inside the plugins folder** on a FAT32 USB drive.
3. Insert the drive and open **Settings → CFW → Install and manage apps**. Select **xDrive** and install or update it.
4. Restart the CIC to refresh the BMW menu entry. Open **Vehicle Information → xDrive** and select **Iniciar seguimiento**.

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
| UDS | DSC `0F1860` · `0F1BD0` · `0F2510` · `0F2850` | LMV function activation flag |

For example, the VGSG response byte `0x02` produces **Ready** and **No fault** on the detail page. The low nibble describes readiness and the high nibble describes the clutch fault. The DSC fault count comes from a separate request.

Use **CFW log export** to collect the request and response data, DSC fault codes and the first three samples of each HMI signal. The module subscribes to speed, parking brake and speed lock. The [CFW subscription guide](https://github.com/josemalm32/cic-plugin-framework/blob/main/docs/sdk/hmi-data.md) describes how background delivery works.

## Building from source

Use Windows with Python 3, MinGW GCC with pthreads and QNX Momentics 6.3 for SH4. Keep these three repositories side by side.

```powershell
git clone https://github.com/josemalm32/cic-plugin-framework.git
git clone https://github.com/josemalm32/cic-bmw-diagnostics.git
git clone https://github.com/josemalm32/cic-xdrive.git
Set-Location cic-xdrive
python tests/run.py
python build.py
```

Set `QNX_HOST` and `QNX_TARGET` for a custom SDK location. The default installation is `C:/QNX630`. The build checks the ELF architecture and writes `out/xdrive-diagnosis-0.8.0.zip`.

| Source | Responsibility |
| --- | --- |
| [src/module.c](src/module.c) | HMI events, background worker, monitoring timer and preferences |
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
