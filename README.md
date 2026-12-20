<div align="center">

# CIC xDrive

**Transfer case and DSC monitoring in the original BMW iDrive menu**

BMW CIC HIGH &nbsp; · &nbsp; E & F series &nbsp; · &nbsp; QNX SH4

[**Download v0.8.0**](https://github.com/josemalm32/cic-xdrive/releases/download/v0.8.0/xdrive-diagnosis-0.8.0.zip) &nbsp; · &nbsp; [Install](#installation) &nbsp; · &nbsp; [Controls](#using-idrive) &nbsp; · &nbsp; [Build](#building-from-source)

</div>

Open **Vehicle Information → xDrive** to check the latest drivetrain status, follow the transfer case clutch and see how many faults the DSC reports. Turn the iDrive controller to move through the list and press it to select a row. The plugin uses the CIC diagnostic service and runs its queries in the background.

## Inside iDrive

The screen follows the CIC language. Spanish uses the labels on the left and other CIC languages use English. These examples show a monitoring session with a ready VGSG clutch.

```text
 Información del vehículo › xDrive       Vehicle Information › xDrive

   xDrive: Listo                           xDrive: Ready
   Velocidad: 0                            Speed: 0
   Activar xDrive                          Enable xDrive
   Desactivar xDrive                       Disable xDrive
   [ ] Desactivar al arrancar · solicitud  [ ] Request disable at startup
   Detener seguimiento                     Stop monitoring
   Averías: 0                              Faults: 0
 › Datos VTG                             › VTG details
```

The first row shows clutch status on VGSG70 and VGSG90 or the LMV activation flag on supported UDS controllers. Speed comes from the CIC. A dash replaces a missing or expired speed sample. **Faults** counts the codes reported by the DSC.

## Using iDrive

| Spanish | English | Action |
| --- | --- | --- |
| Activar xDrive | Enable xDrive | Cancel the recurring disable and, on supported F-series DSCs at zero speed, write the flag back to active. |
| Desactivar xDrive | Disable xDrive | At zero speed write `2E DBE1 00` (LMV_FUNKTION) to the DSC, verify by reading it back and repeat every minute while active. |
| Desactivar al arrancar | Request disable at startup | Save the request for the next module start and begin checking now. |
| Iniciar seguimiento | Start monitoring | Read immediately and schedule the next scan 60 seconds after completion. |
| Detener seguimiento | Stop monitoring | Stop scheduled scans for this session and retain the startup preference. |
| Averías | Faults | Read the DSC fault list and open the manual service controls. |
| Datos VTG | VTG details | Open a dedicated transfer case page and request a full snapshot. |

The write applies only to the current ignition cycle (the DSC discards it at KL15 off), so **Request disable at startup** reapplies it on each start. It is available on F-series DSCs `0F1860`, `0F1BD0`, `0F2510` and `0F2850`. On E-series cars with a DXC (`0BC1`, `0BC5`, `0BC8`, `0BC9`, `0BCA`) and a transfer case it sends `31 20 01` (clutch passive) or `31 20 00` (active), the `STEUERN_KUPPLUNG` request from the DXC SGBDs. The reply `71 20 xx` confirms the state, which the plugin remembers for the session. A result line shows whether the controller accepted and verified the change. The first row always comes from a controller reading. A missing, expired or nonzero speed sample defers the disable check. The startup checkbox uses a separate preference from earlier monitoring releases.

## DSC fault memory

**Clear DSC faults removes the entire fault memory of the DSC.** The operation is manual and separate from the xDrive controls. Stop monitoring, park the vehicle, switch off the engine and keep the ignition on.

1. Open **Faults** and review the codes. Use **Next page** for lists longer than 12 entries.
2. Select **Clear DSC faults** and review the scope. Choose **Cancel** to return or **Confirm clear** to proceed.
3. The worker checks the controller identity and the fault list again, saves a timestamped report in the plugin data directory and checks for a recent zero speed sample before submitting the request.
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
python test.py
python build.py
```

Set `QNX_HOST` and `QNX_TARGET` for a custom SDK location. The default installation is `C:/QNX630`. The build checks the ELF architecture and writes `out/xdrive-diagnosis-0.8.0.zip`.

| Source | Responsibility |
| --- | --- |
| [module.c](module.c) | HMI events, background worker, monitoring timer and preferences |
| [screen.h](screen.h) | English and Spanish iDrive pages |
| [vtg.h](vtg.h) | Transfer case measurement decoding and unit conversions |
| [service.h](service.h) | Manual DSC service checks and verification |
| [scan.h](scan.h) | Controller identification, clutch decoding and fault retrieval |
| [plugin.ini](plugin.ini) | CFW menu registration and module startup |
| [test.py](test.py) | Desktop tests for the simulator, diagnostic parser and native screen |
| [NOTICE.md](NOTICE.md) | Component credits and licensing |
