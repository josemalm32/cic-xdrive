<div align="center">

# CIC xDrive

**Transfer case and DSC monitoring in the original BMW iDrive menu**

BMW CIC HIGH &nbsp; · &nbsp; E & F series &nbsp; · &nbsp; QNX SH4

[**Download v0.5.0**](https://github.com/josemalm32/cic-xdrive/releases/download/v0.5.0/xdrive-diagnosis-0.5.0.zip) &nbsp; · &nbsp; [Install](#installation) &nbsp; · &nbsp; [Controls](#using-idrive) &nbsp; · &nbsp; [Build](#building-from-source)

</div>

Open **Vehicle Information → xDrive** to check the latest drivetrain status, follow the transfer case clutch and see how many faults the DSC reports. Turn the iDrive controller to move through the list and press it to select a row. The plugin uses the CIC diagnostic service and runs its queries in the background.

## Inside iDrive

The Spanish labels below match the native screen. This example shows a VGSG90 reporting a ready clutch and no clutch error.

```text
 Información del vehículo  ›  xDrive

    xDrive: estado del embrague
    Velocidad HMI: 0
  › Detener seguimiento
    [x] Consultar al arrancar
    Transfer: Lista / Sin error
    Averias DSC: 0
    Simular controles de xDrive
```

| Row | What it tells you |
| --- | --- |
| **xDrive** | The LMV activation flag on supported UDS controllers, or a reference to the clutch status on VGSG70 and VGSG90. |
| **Velocidad HMI** | The numeric speed sample supplied by the CIC. The page shows **sin datos recientes** when the sample expires. |
| **Transfer** | On VGSG units, the first label describes the clutch state and the second describes the fault reported by the controller. |
| **Averias DSC** | The fault count from the most recent DSC scan. Individual codes are available in the exported log. |

## Using iDrive

| Select | Result |
| --- | --- |
| **Iniciar seguimiento** | Start a scan immediately. The next scan starts 60 seconds after the previous scan finishes. |
| **Detener seguimiento** | Stop scheduled scans for this session. The saved startup preference stays intact. |
| **[x] Consultar al arrancar** | Start monitoring now and each time CFW loads the module. Clear the checkbox to stop monitoring and turn off automatic scans. |
| **Simular controles de xDrive** | Open a separate interactive preview of the drive controls. |

### Control preview

The **DEMO** page uses a simulated stationary vehicle. Choose **Activar xDrive** or **Desactivar xDrive** to change the displayed mode. Press **Desactivar al arrancar** to toggle the example checkbox. **Volver al estado real** resets the preview and returns to the diagnostic page. Preview selections stay in memory and leave the vehicle and monitoring preferences unchanged.

## Installation

1. Install the [CIC Plugin Framework](https://github.com/josemalm32/cic-plugin-framework) with background HMI subscriptions (0.8.12). Enable `REMOTE_HMI` on the CIC.
2. Download the [SH4 plugin ZIP](https://github.com/josemalm32/cic-xdrive/releases/download/v0.5.0/xdrive-diagnosis-0.5.0.zip) and extract it **inside the plugins folder** on a FAT32 USB drive.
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

CFW stores the automatic monitoring preference in `monitor.cfg` under the plugin data directory. Updating the plugin keeps this setting.

## Reading the diagnostics

The worker identifies the DSC and transfer case before choosing a decoder. The controller identifier determines which reading appears on screen.

| Protocol | Controller identifiers | Reading |
| --- | --- | --- |
| KWP | VGSG90 `0950` · VGSG70 `0D60` | Clutch state and fault from `STATUS_KUPPLUNG` |
| UDS | DSC `0F1860` · `0F1BD0` · `0F2510` · `0F2850` | LMV function activation flag |

For example, the VGSG response byte `0x02` appears as **Lista / Sin error**. The low nibble describes readiness and the high nibble describes the clutch fault. The DSC fault count comes from a separate request.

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

Set `QNX_HOST` and `QNX_TARGET` for a custom SDK location. The default installation is `C:/QNX630`. The build checks the ELF architecture and writes `out/xdrive-diagnosis-0.5.0.zip`.

| Source | Responsibility |
| --- | --- |
| [module.c](module.c) | Native iDrive rows, HMI events, monitoring timer, preferences and preview |
| [scan.h](scan.h) | Controller identification, clutch decoding and fault retrieval |
| [plugin.ini](plugin.ini) | CFW menu registration and module startup |
| [test.py](test.py) | Desktop tests for the simulator, diagnostic parser and native screen |
| [NOTICE.md](NOTICE.md) | Component credits and licensing |
